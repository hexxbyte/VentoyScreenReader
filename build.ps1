<#
Downloads the speech engine, audio driver and license files, and makes the
release zip in release\. It runs tests only with -Test.

LLVM and Python are not downloaded; they must already be installed. LLVM is
looked for in the LLVM_DIR folder if that is set, then on PATH, then in its
usual install folder. Python 3.8 or newer must be on PATH.

Downloads are kept in downloads\ and checked against the SHA-256 values below.

-Test also needs QEMU, found like LLVM (QEMU_DIR, PATH, usual folder) and not
downloaded. It downloads Ventoy and Alpine Linux, then runs the tests in
virtual machines. The zip only goes to release\ if every test passes.
#>

[CmdletBinding()]  # so that a mistyped option is an error, not ignored
param([switch]$Test)

$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
$Root = $PSScriptRoot
$Downloads = Join-Path $Root 'downloads'
$Tar = Join-Path $env:SystemRoot 'System32\tar.exe'
$Curl = Join-Path $env:SystemRoot 'System32\curl.exe'
. (Join-Path $Root 'find_tools.ps1')

$PicoCommit = '21089d223e177ba3cb7e385db8613a093dff74b5'
$Sources = @{
    Pico = @{
        File = "picotts-$PicoCommit.zip"
        Url = "https://github.com/ihuguet/picotts/archive/$PicoCommit.zip"
        Sha = '0D59518A5AC05554D09528EBB4E492031F27588348D36BE8802E1158B2A020B1'
        Size = '27 MB'
    }
    OpenCore = @{
        File = 'OpenCore-1.0.8-RELEASE.zip'
        Url = 'https://github.com/acidanthera/OpenCorePkg/releases/download/1.0.8/OpenCore-1.0.8-RELEASE.zip'
        Sha = '2011E8B7216ECB2645D97EA710DF965947EDD406846E92050B9BC4190BE6D27B'
        Size = '11 MB'
    }
    OpenCoreLicense = @{
        File = 'OpenCorePkg-1.0.8-LICENSE.txt'
        Url = 'https://raw.githubusercontent.com/acidanthera/OpenCorePkg/1.0.8/LICENSE.txt'
        Sha = '4CA709AAC88E7B297E794F464D6557203B23A4E92E792B579BB968FEF2BCE4C4'
        Size = '2 KB'
    }
    Edk2License = @{
        File = 'edk2-stable202508-License.txt'
        Url = 'https://raw.githubusercontent.com/tianocore/edk2/edk2-stable202508/License.txt'
        Sha = '50CE20C9CFDB0E19EE34FE0A51FC0AFE961F743697B068359AB2F862B494DF80'
        Size = '3 KB'
    }
    # The last two are only used by -Test.
    Ventoy = @{
        File = 'ventoy-1.1.18-windows.zip'
        Url = 'https://github.com/ventoy/Ventoy/releases/download/v1.1.18/ventoy-1.1.18-windows.zip'
        Sha = '082C478E8C432E1AC653899FCF50E3A4077A2851BC6112B5DDD30545962164A9'
        Size = '16 MB'
    }
    Alpine = @{
        File = 'alpine-virt-3.24.4-x86_64.iso'
        Url = 'https://dl-cdn.alpinelinux.org/alpine/v3.24/releases/x86_64/alpine-virt-3.24.4-x86_64.iso'
        Sha = '157D353F8E54252CAD2D9812A0D56BB7FA2231FC154A110E1D180D7480EF8B4F'
        Size = '67 MB'
    }
}

function Test-Sha([string]$Path, [string]$Sha) {
    return (Test-Path -LiteralPath $Path) -and
        ((Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash -eq $Sha)
}

# Returns the path of a checked download, fetching it if needed.
function Get-Download($Source) {
    $path = Join-Path $Downloads $Source.File
    if (Test-Sha $path $Source.Sha) { return $path }
    New-Item -ItemType Directory -Force $Downloads | Out-Null
    $partial = "$path.partial"
    # A download that arrives wrong gets one more try. It is never accepted.
    foreach ($attempt in 1, 2) {
        Write-Host "Downloading $($Source.File), about $($Source.Size)"
        & $Curl --fail --location --retry 3 --silent --show-error --output $partial $Source.Url
        if ($LASTEXITCODE) { throw "Download failed: $($Source.Url)" }
        if (Test-Sha $partial $Source.Sha) {
            Move-Item -LiteralPath $partial -Destination $path -Force
            return $path
        }
        $length = (Get-Item -LiteralPath $partial).Length
        $got = (Get-FileHash -LiteralPath $partial -Algorithm SHA256).Hash
        Write-Host "The download does not match its expected SHA-256, so it was deleted. Received $length bytes with SHA-256 $got"
        Remove-Item -LiteralPath $partial
    }
    throw "$($Source.File) did not match twice. The file at $($Source.Url) may be damaged or changed."
}

# Extracts into a new folder, which only gets its final name if all went well.
function Expand-To([string]$Archive, [string]$Destination, [string[]]$Options) {
    $partial = "$Destination.partial"
    if (Test-Path -LiteralPath $partial) { Remove-Item -LiteralPath $partial -Recurse -Force }
    New-Item -ItemType Directory -Force $partial | Out-Null
    & $Tar -xf $Archive -C $partial @Options
    if ($LASTEXITCODE) { throw "Could not extract $Archive" }
    Move-Item -LiteralPath $partial -Destination $Destination
}

function Test-Python([string]$Path) {
    try { & $Path -c 'import sys; raise SystemExit(sys.version_info < (3, 8))' | Out-Null }
    catch { return $false }
    return $LASTEXITCODE -eq 0
}

function Find-Python {
    foreach ($command in Get-Command python.exe -CommandType Application -ErrorAction SilentlyContinue) {
        # The Microsoft Store placeholder is not a real Python.
        if ($command.Source -notmatch '\\WindowsApps\\' -and (Test-Python $command.Source)) {
            return $command.Source
        }
    }
    throw 'Could not find Python 3.8 or newer on PATH. Install it, or add its folder to PATH.'
}

function Get-Pico {
    $target = Join-Path $Root 'pico-src'
    if (-not (Test-Path -LiteralPath $target)) {
        Expand-To (Get-Download $Sources.Pico) $target @('--strip-components=1')
    }
    # Also checks a pico-src folder that was already there.
    $needed = 'pico\lang\en-US_ta.bin', 'pico\lang\en-US_lh0_sg.bin',
        'pico\lib\picoapi.h', 'pico\lib\NOTICE', 'pico_resources\NOTICE'
    foreach ($name in $needed) {
        if (-not (Test-Path -LiteralPath (Join-Path $target $name))) {
            throw "pico-src is incomplete ($name is missing). Move or delete that folder, then build again."
        }
    }
}

function Get-OpenCore {
    $folder = Join-Path $Root 'opencore-release'
    New-Item -ItemType Directory -Force $folder | Out-Null
    $extracted = Join-Path $folder 'extracted'
    $driver = Join-Path $extracted 'X64\EFI\OC\Drivers\AudioDxe.efi'
    if (-not (Test-Path -LiteralPath $driver)) {
        $zip = Get-Download $Sources.OpenCore
        if (Test-Path -LiteralPath $extracted) { Remove-Item -LiteralPath $extracted -Recurse -Force }
        Expand-To $zip $extracted @()
    }
    if (-not (Test-Sha $driver 'BDA19DA04AC380CDE3E1A2C0E09A3EDEF21FDE876CB2018F1214C0A0EFC53418')) {
        throw "AudioDxe.efi is not the expected file. Delete $extracted, then build again."
    }
    Copy-Item -LiteralPath (Get-Download $Sources.OpenCoreLicense) (Join-Path $folder 'LICENSE.txt') -Force
    Copy-Item -LiteralPath (Get-Download $Sources.Edk2License) (Join-Path $folder 'EDK2-License.txt') -Force
}

function Get-Ventoy {
    $extracted = Join-Path $Root 'ventoy-release\extracted'
    $needed = Join-Path $extracted 'ventoy-1.1.18\ventoy\ventoy.disk.img.xz'
    if (Test-Path -LiteralPath $needed) { return }
    if (Test-Path -LiteralPath $extracted) {
        throw "$extracted is incomplete. Move or delete that folder, then build again."
    }
    $zip = Get-Download $Sources.Ventoy
    New-Item -ItemType Directory -Force (Split-Path $extracted) | Out-Null
    Expand-To $zip $extracted @()
}

function Get-Alpine {
    $folder = Join-Path $Root 'alpine-release'
    $iso = Join-Path $folder $Sources.Alpine.File
    if (Test-Sha $iso $Sources.Alpine.Sha) { return }
    $download = Get-Download $Sources.Alpine
    New-Item -ItemType Directory -Force $folder | Out-Null
    Copy-Item -LiteralPath $download $iso -Force
}

# Runs every test, even after a failure, and returns the names that failed.
function Invoke-Tests([string]$Python) {
    # QEMU writes harmless warnings to stderr; only exit codes decide.
    $ErrorActionPreference = 'Continue'
    $tests = @(
        'pico-test\test_pico.py',  # first: later tests compare against it
        'reader\test_installer.py',
        'reader\test_release.py',
        'reader\test_controls_vm.py',
        'reader\test_textmode.py',
        'reader\test_boot.py',
        'reader\test_long.py',
        'reader\test_reader.py',
        'reader\compare.py',  # checks the run that test_reader.py just made
        'reader\test_menus.py')
    $failed = @()
    $readerRan = $false
    foreach ($name in $tests) {
        Write-Host ''
        Write-Host "##### $name"
        if ($name -eq 'reader\compare.py' -and -not $readerRan) {
            Write-Host 'Skipped, because test_reader.py failed.'
            $failed += $name
            continue
        }
        # Out-Host keeps the test's output out of this function's result.
        & $Python (Join-Path $Root $name) | Out-Host
        if ($LASTEXITCODE -ne 0) { $failed += $name }
        elseif ($name -eq 'reader\test_reader.py') { $readerRan = $true }
    }
    Write-Host ''
    Write-Host "##### $($tests.Count - $failed.Count) of $($tests.Count) test scripts passed"
    return $failed
}

try {
    foreach ($program in $Tar, $Curl) {
        if (-not (Test-Path -LiteralPath $program)) { throw "$program is missing. Windows 10 or 11 is needed." }
    }
    # Check for the tools first, so nothing is downloaded if one is missing.
    $python = Find-Python
    $clang = Find-Llvm clang
    $null = Find-Llvm lld-link
    Write-Host "Python: $python"
    Write-Host "Clang:  $clang"
    if ($Test) {
        $qemu = Find-Qemu
        $null = Find-QemuFirmware
        $null = Find-Llvm llvm-readobj
        $null = Find-Llvm llvm-nm
        Write-Host "QEMU:   $qemu"
    }
    Get-Pico
    Get-OpenCore
    if ($Test) {
        Get-Ventoy
        Get-Alpine
    }

    & $python (Join-Path $Root 'reader\build_package.py')
    if ($LASTEXITCODE) { throw 'The build failed. See the messages above.' }

    $built = @(Get-ChildItem -LiteralPath (Join-Path $Root 'dist') -Filter '*.zip')
    if ($built.Count -ne 1) { throw 'Expected exactly one zip file in dist.' }
    if ($Test) {
        $failed = @(Invoke-Tests $python)
        if ($failed.Count) {
            throw "Tests failed: $($failed -join ', '). The release folder was not changed; the untested or failing zip is in dist."
        }
    }
    $release = Join-Path $Root 'release'
    New-Item -ItemType Directory -Force $release | Out-Null
    $zip = Join-Path $release $built[0].Name
    Copy-Item -LiteralPath $built[0].FullName $zip -Force
    $sha = (Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash.ToLower()
    [IO.File]::WriteAllText("$zip.sha256", "$sha  $($built[0].Name)`n")
    Write-Host ''
    Write-Host "Release: $zip"
    Write-Host "SHA-256: $sha"
    if ($Test) { Write-Host 'All test scripts passed.' }
    else { Write-Host 'No tests were run. Use -Test to run them.' }
} catch {
    Write-Host "Stopped: $($_.Exception.Message)"
    exit 1
}
exit 0
