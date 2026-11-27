<#
Installs or updates the Ventoy boot screen reader on an existing Ventoy drive.
It does not partition or format anything.

Normal use:   Install.cmd   (then follow the questions)
Folder mode, for testing:   Install.ps1 -BootRoot DIR -DataRoot DIR -Yes
#>
param(
    [string]$BootRoot,
    [string]$DataRoot,
    [string]$BackupDir = (Join-Path $HOME 'VentoyScreenReader-backups'),
    [switch]$Yes
)
. (Join-Path $PSScriptRoot 'Common.ps1')

$added = New-Object Collections.ArrayList
try {
    # 1. Check the package itself.
    $files = Join-Path $PSScriptRoot 'files'
    foreach ($line in Get-Content -LiteralPath (Join-Path $PSScriptRoot 'SHA256SUMS')) {
        $hash, $name = $line -split '\s+', 2
        if ((Get-Sha (Join-Path $PSScriptRoot $name)) -ne $hash) {
            Stop-Setup "The package file $name is damaged or changed. Nothing has been changed."
        }
    }
    $reader = Join-Path $files 'BOOTX64.EFI'
    $driver = Join-Path $files 'AUDIODXE.EFI'

    # 2. Find the drive.
    if ($BootRoot -or $DataRoot) {
        if (-not ($BootRoot -and $DataRoot)) { Stop-Setup 'Give both -BootRoot and -DataRoot.' }
        $target = @{ Boot = $BootRoot; Data = $DataRoot; Name = "folders $BootRoot and $DataRoot" }
    } else {
        if ($Yes) { Stop-Setup '-Yes is only allowed in folder mode.' }
        $target = Select-VentoyDrive $added
    }
    Assert-VentoyBoot $target.Boot
    if (-not (Test-Path -LiteralPath $target.Data -PathType Container)) { Stop-Setup 'The large partition cannot be opened.' }

    $bootDir = Join-Path $target.Boot 'EFI\BOOT'
    $current = Join-Path $bootDir 'BOOTX64.EFI'
    $original = Join-Path $bootDir 'BOOTORIG.EFI'
    $installedDriver = Join-Path $bootDir 'AUDIODXE.EFI'

    # 3. Work out what is there now.
    if (Test-IsReader $current) {
        if (-not (Test-Path -LiteralPath $original) -or (Test-IsReader $original)) {
            Stop-Setup "The reader is installed but Ventoy's original startup file is missing. Reinstall Ventoy with its official updater (choose Update, which keeps your disk images), then run this again."
        }
        $mode = 'update the screen reader'
        $ventoyLoader = $original
    } else {
        # A new install, or Ventoy was updated and replaced the reader.
        $mode = 'install the screen reader'
        $ventoyLoader = $current
    }

    # 4. Work out the new ventoy.json before writing anything.
    $jsonDir = Join-Path $target.Data 'ventoy'
    $json = Join-Path $jsonDir 'ventoy.json'
    $hadJson = Test-Path -LiteralPath $json
    if ($hadJson) { $settings = Read-VentoyJson $json } else { $settings = New-Object psobject }
    $section = 'theme'
    if (Get-Property $settings 'theme_uefi') { $section = 'theme_uefi' }
    $sectionProperty = Get-Property $settings $section
    $hadSection = [bool]$sectionProperty
    $previousMode = $null
    if ($hadSection) {
        if ($sectionProperty.Value -isnot [Management.Automation.PSCustomObject]) {
            Stop-Setup "The '$section' setting in ventoy.json is not an object. Nothing has been changed."
        }
        $modeProperty = Get-Property $sectionProperty.Value 'display_mode'
        if ($modeProperty) { $previousMode = $modeProperty.Value }
        $themeFile = Get-Property $sectionProperty.Value 'file'
        if ($themeFile -and $themeFile.Value -is [string]) {
            $themePath = Join-Path $target.Data ($themeFile.Value.TrimStart('/').Replace('/', '\'))
            if (-not (Test-Path -LiteralPath $themePath)) {
                Stop-Setup "ventoy.json names a theme file that does not exist: $($themeFile.Value). Ventoy would then ignore text mode, and the menu would be silent. Fix that setting first. Nothing has been changed."
            }
        }
    } else {
        $settings | Add-Member -NotePropertyName $section -NotePropertyValue (New-Object psobject)
    }
    $jsonNeedsChange = $previousMode -cne 'CLI'
    if ($jsonNeedsChange) {
        (Get-Property $settings $section).Value |
            Add-Member -NotePropertyName 'display_mode' -NotePropertyValue 'CLI' -Force
        $newJson = ConvertTo-VentoyJson $settings
        $null = $newJson | ConvertFrom-Json   # must still be valid
    }

    # 5. Check free space on the boot partition (it is small).
    function Get-Size($path) { if (Test-Path -LiteralPath $path) { (Get-Item -LiteralPath $path).Length } else { 0 } }
    $extra = (Get-Size $reader) + (Get-Size $driver) + (Get-Size $ventoyLoader) `
        - (Get-Size $current) - (Get-Size $installedDriver) - (Get-Size $original)
    $drive = New-Object IO.DriveInfo([IO.Path]::GetPathRoot([IO.Path]::GetFullPath($target.Boot)))
    if ($drive.AvailableFreeSpace -lt $extra + 65536) {
        Stop-Setup 'There is not enough free space on the boot partition. Nothing has been changed.'
    }

    Write-Output "Ready to $mode on $($target.Name)."
    Write-Output 'Secure Boot must be off to start this drive with the screen reader.'
    if (-not $Yes) {
        if ((Read-Host 'Type YES in capital letters to continue') -cne 'YES') {
            Stop-Setup 'Cancelled. Nothing has been changed.'
        }
    }

    # 6. Back up to this computer.
    $backup = Join-Path $BackupDir (Get-Date -Format 'yyyyMMdd-HHmmss-fff')
    New-Item -ItemType Directory -Force $backup | Out-Null
    Copy-Checked $ventoyLoader (Join-Path $backup 'Ventoy-BOOTX64.EFI')
    if ($hadJson) { Copy-Checked $json (Join-Path $backup 'ventoy.json') }
    Write-Output "Backup saved in $backup"

    # 7. Write. The startup file is replaced last.
    $before = Join-Path $backup 'startup-before.EFI'
    Copy-Checked $current $before
    try {
        if ($ventoyLoader -eq $current) { Copy-Checked $current $original }
        Copy-Checked $driver $installedDriver

        New-Item -ItemType Directory -Force $jsonDir | Out-Null
        $state = Join-Path $jsonDir 'screen-reader-state.json'
        $saved = Join-Path $jsonDir 'screen-reader-original-json.bak'
        $record = $null
        if (Test-Path -LiteralPath $state) { $record = [IO.File]::ReadAllText($state) | ConvertFrom-Json }
        if ($jsonNeedsChange) {
            if ($hadJson) { Copy-Checked $json $saved }
            elseif (Test-Path -LiteralPath $saved) { Remove-Item -LiteralPath $saved }
            Write-Utf8 $json $newJson
            $record = [pscustomobject]@{
                changed = $true; hadJson = $hadJson; section = $section
                hadSection = $hadSection; previousMode = $previousMode
                installedJsonSha256 = (Get-Sha $json)
            }
        } elseif (-not $record) {
            $record = [pscustomobject]@{ changed = $false }
        }
        Write-Utf8 $state (($record | ConvertTo-Json) + "`n")

        Copy-Checked $reader $current
    } catch {
        Write-Output 'Something went wrong. Putting the previous startup file back.'
        Copy-Checked $before $current
        throw
    }
    Write-Output 'Done. The screen reader is installed.'
    Write-Output 'Safely eject the drive before unplugging it.'
    Write-Output 'After updating Ventoy, run Install again.'
} catch {
    Write-Output "Stopped: $($_.Exception.Message)"
    $global:LASTEXITCODE = 1
    $failed = $true
} finally {
    Close-AddedLetters $added
}
if ($failed) { exit 1 } else { exit 0 }
