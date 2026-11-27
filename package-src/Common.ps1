# Shared by Install.ps1 and Uninstall.ps1. Output is plain lines of text so that
# a screen reader can follow it.

$ErrorActionPreference = 'Stop'
$Marker = 'VENTOY-SCREEN-READER-STUB'

function Stop-Setup([string]$Message) {
    throw $Message
}

function Test-IsReader([string]$Path) {
    $bytes = [IO.File]::ReadAllBytes($Path)
    $text = [Text.Encoding]::GetEncoding(28591).GetString($bytes)
    return $text.Contains($Marker)
}

function Get-Sha([string]$Path) {
    return (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash
}

# Copies a file and confirms that what arrived is what was sent.
function Copy-Checked([string]$From, [string]$To) {
    Copy-Item -LiteralPath $From -Destination $To -Force
    if ((Get-Sha $From) -ne (Get-Sha $To)) {
        Stop-Setup "The copy to $To does not match the source."
    }
}

function Write-Utf8([string]$Path, [string]$Text) {
    [IO.File]::WriteAllText($Path, $Text, (New-Object Text.UTF8Encoding($false)))
}

function ConvertTo-VentoyJson($Object) {
    $text = $Object | ConvertTo-Json -Depth 50
    # Windows PowerShell writes these four characters as codes; undo that.
    foreach ($pair in @(@('0027', "'"), @('0026', '&'), @('003c', '<'), @('003e', '>'))) {
        $text = [regex]::Replace($text, '(?<!\\)\\u' + $pair[0], $pair[1])
    }
    return $text + "`n"
}

function Read-VentoyJson([string]$Path) {
    $text = [IO.File]::ReadAllText($Path)
    try { $object = $text | ConvertFrom-Json }
    catch { Stop-Setup "$Path is not valid JSON. Fix or move it, then run this again. Nothing has been changed." }
    if ($null -eq $object -or $object -isnot [Management.Automation.PSCustomObject]) {
        Stop-Setup "$Path does not contain a JSON object. Nothing has been changed."
    }
    return $object
}

function Get-Property($Object, [string]$Name) {
    # Ventoy's setting names are case sensitive.
    return $Object.PSObject.Properties | Where-Object { $_.Name -ceq $Name } | Select-Object -First 1
}

# Finds USB drives that have Ventoy's boot partition. Reads only.
function Find-VentoyDrives {
    $found = @()
    foreach ($disk in @(Get-Disk | Where-Object { $_.BusType -eq 'USB' })) {
        $parts = @(Get-Partition -DiskNumber $disk.Number -ErrorAction SilentlyContinue)
        foreach ($part in $parts) {
            $volume = $part | Get-Volume -ErrorAction SilentlyContinue
            if ($volume -and $volume.FileSystemLabel -eq 'VTOYEFI') {
                $data = $parts | Where-Object { $_.PartitionNumber -eq 1 } | Select-Object -First 1
                if ($data -and $part.PartitionNumber -eq 2) {
                    $found += [pscustomobject]@{ Disk = $disk; Boot = $part; Data = $data }
                }
            }
        }
    }
    return $found
}

# Returns the partition's folder, giving it a drive letter for now if needed.
function Open-Partition($Partition, [Collections.ArrayList]$Added) {
    $current = Get-Partition -DiskNumber $Partition.DiskNumber -PartitionNumber $Partition.PartitionNumber
    if (-not [char]::IsLetter([string]$current.DriveLetter, 0)) {
        try { $current | Add-PartitionAccessPath -AssignDriveLetter }
        catch { Stop-Setup "Windows could not give partition $($Partition.PartitionNumber) a drive letter. Run PowerShell as administrator and try again. Do not change the partition table to work around this. Details: $_" }
        $current = Get-Partition -DiskNumber $Partition.DiskNumber -PartitionNumber $Partition.PartitionNumber
        if (-not [char]::IsLetter([string]$current.DriveLetter, 0)) {
            Stop-Setup "Partition $($Partition.PartitionNumber) still has no drive letter."
        }
        [void]$Added.Add($current)
    }
    return "$($current.DriveLetter):\"
}

function Close-AddedLetters([Collections.ArrayList]$Added) {
    foreach ($part in $Added) {
        try { $part | Remove-PartitionAccessPath -AccessPath "$($part.DriveLetter):\" }
        catch { Write-Output "Note: drive letter $($part.DriveLetter) could not be removed. Unplugging the drive will clear it." }
    }
}

# Asks the user to pick a drive, then returns the boot and data folders.
function Select-VentoyDrive([Collections.ArrayList]$Added) {
    $drives = @(Find-VentoyDrives)
    if (-not $drives.Count) {
        Stop-Setup 'No USB drive with a Ventoy boot partition named VTOYEFI was found. Nothing has been changed.'
    }
    Write-Host 'Ventoy USB drives found:'
    for ($i = 0; $i -lt $drives.Count; $i++) {
        $d = $drives[$i].Disk
        $letter = [string]$drives[$i].Data.DriveLetter
        if (-not [char]::IsLetter($letter, 0)) { $letter = 'none' }
        Write-Host ("Number {0}. {1}, {2:N1} gigabytes, disk {3}, large partition drive letter {4}." -f `
            ($i + 1), $d.FriendlyName, ($d.Size / 1e9), $d.Number, $letter)
    }
    $answer = Read-Host 'Type the number of the drive to use, or press Enter to cancel'
    $number = 0
    if (-not [int]::TryParse($answer, [ref]$number) -or $number -lt 1 -or $number -gt $drives.Count) {
        Stop-Setup 'Cancelled. Nothing has been changed.'
    }
    $pick = $drives[$number - 1]
    return @{
        Boot = (Open-Partition $pick.Boot $Added)
        Data = (Open-Partition $pick.Data $Added)
        Name = "$($pick.Disk.FriendlyName), disk $($pick.Disk.Number)"
    }
}

function Assert-VentoyBoot([string]$Root) {
    foreach ($needed in 'EFI\BOOT\BOOTX64.EFI', 'grub\grub.cfg', 'ventoy') {
        if (-not (Test-Path -LiteralPath (Join-Path $Root $needed))) {
            Stop-Setup "This does not look like a Ventoy boot partition: $needed is missing from $Root. Nothing has been changed."
        }
    }
}
