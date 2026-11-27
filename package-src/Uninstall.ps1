<#
Removes the Ventoy boot screen reader and restores Ventoy's startup file and
display setting.

Normal use:   Uninstall.cmd
Folder mode, for testing:   Uninstall.ps1 -BootRoot DIR -DataRoot DIR -Yes
#>
param(
    [string]$BootRoot,
    [string]$DataRoot,
    [switch]$Yes
)
. (Join-Path $PSScriptRoot 'Common.ps1')

$added = New-Object Collections.ArrayList
try {
    if ($BootRoot -or $DataRoot) {
        if (-not ($BootRoot -and $DataRoot)) { Stop-Setup 'Give both -BootRoot and -DataRoot.' }
        $target = @{ Boot = $BootRoot; Data = $DataRoot; Name = "folders $BootRoot and $DataRoot" }
    } else {
        if ($Yes) { Stop-Setup '-Yes is only allowed in folder mode.' }
        $target = Select-VentoyDrive $added
    }
    Assert-VentoyBoot $target.Boot

    $bootDir = Join-Path $target.Boot 'EFI\BOOT'
    $current = Join-Path $bootDir 'BOOTX64.EFI'
    $original = Join-Path $bootDir 'BOOTORIG.EFI'
    $installedDriver = Join-Path $bootDir 'AUDIODXE.EFI'
    $jsonDir = Join-Path $target.Data 'ventoy'
    $json = Join-Path $jsonDir 'ventoy.json'
    $state = Join-Path $jsonDir 'screen-reader-state.json'
    $saved = Join-Path $jsonDir 'screen-reader-original-json.bak'

    $installed = Test-IsReader $current
    if (-not $installed -and -not (Test-Path -LiteralPath $state) -and -not (Test-Path -LiteralPath $installedDriver)) {
        Stop-Setup 'The screen reader is not installed on this drive. Nothing has been changed.'
    }
    if ($installed -and (-not (Test-Path -LiteralPath $original) -or (Test-IsReader $original))) {
        Stop-Setup "Ventoy's original startup file is missing. Use Ventoy's official updater (choose Update, which keeps your disk images). Nothing has been changed."
    }

    # Decide what to do with ventoy.json before writing anything.
    $action = 'keep'
    $newJson = $null
    $record = $null
    if (Test-Path -LiteralPath $state) { $record = [IO.File]::ReadAllText($state) | ConvertFrom-Json }
    if ($record -and $record.changed -and (Test-Path -LiteralPath $json)) {
        if ((Get-Sha $json) -eq $record.installedJsonSha256) {
            # Unchanged since installation: put the old file back exactly.
            if (-not $record.hadJson) { $action = 'delete' }
            elseif (Test-Path -LiteralPath $saved) { $action = 'restore' }
        }
        if ($action -eq 'keep') {
            # Edited since installation: only undo the display setting.
            $settings = Read-VentoyJson $json
            $property = Get-Property $settings $record.section
            if ($property -and (Get-Property $property.Value 'display_mode')) {
                if ($null -ne $record.previousMode) {
                    $property.Value.display_mode = $record.previousMode
                } else {
                    $property.Value.PSObject.Properties.Remove('display_mode')
                    if (-not $record.hadSection -and -not @($property.Value.PSObject.Properties).Count) {
                        $settings.PSObject.Properties.Remove($record.section)
                    }
                }
                $newJson = ConvertTo-VentoyJson $settings
                $action = 'edit'
            }
        }
    }

    Write-Output "Ready to remove the screen reader from $($target.Name)."
    if (-not $Yes) {
        if ((Read-Host 'Type YES in capital letters to continue') -cne 'YES') {
            Stop-Setup 'Cancelled. Nothing has been changed.'
        }
    }

    # The startup file is restored first, so the drive always boots.
    if ($installed) { Copy-Checked $original $current }
    else { Write-Output 'The startup file is not the screen reader (Ventoy may have been updated); leaving it alone.' }
    foreach ($leftover in $original, $installedDriver) {
        if (Test-Path -LiteralPath $leftover) { Remove-Item -LiteralPath $leftover }
    }
    switch ($action) {
        'restore' { Copy-Checked $saved $json }
        'delete' { Remove-Item -LiteralPath $json }
        'edit' { Write-Utf8 $json $newJson }
    }
    foreach ($leftover in $state, $saved) {
        if (Test-Path -LiteralPath $leftover) { Remove-Item -LiteralPath $leftover }
    }
    Write-Output 'Done. The screen reader has been removed.'
    Write-Output 'Safely eject the drive before unplugging it.'
} catch {
    Write-Output "Stopped: $($_.Exception.Message)"
    $failed = $true
} finally {
    Close-AddedLetters $added
}
if ($failed) { exit 1 } else { exit 0 }
