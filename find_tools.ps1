# Finds LLVM and QEMU, so neither one has to be on PATH. Same order as
# find_tools.py: LLVM_DIR or QEMU_DIR, then PATH, then the usual folders.

function Find-Tool([string]$Program, [string]$Variable, [string]$Usual) {
    $name = "$Program.exe"
    $chosen = [Environment]::GetEnvironmentVariable($Variable)
    if ($chosen) {
        $chosen = $chosen.Trim().Trim('"')
        foreach ($folder in $chosen, (Join-Path $chosen 'bin')) {
            $path = Join-Path $folder $name
            if (Test-Path -LiteralPath $path -PathType Leaf) { return (Get-Item -LiteralPath $path).FullName }
        }
        throw "$Variable is set to `"$chosen`", but $name is not there."
    }
    $found = Get-Command $name -CommandType Application -ErrorAction SilentlyContinue |
        Select-Object -First 1
    if ($found) { return $found.Source }
    $roots = @($env:ProgramFiles, $env:ProgramW6432, ${env:ProgramFiles(x86)})
    if ($env:LOCALAPPDATA) { $roots += Join-Path $env:LOCALAPPDATA 'Programs' }
    foreach ($root in $roots) {
        if (-not $root) { continue }
        $path = Join-Path (Join-Path $root $Usual) $name
        if (Test-Path -LiteralPath $path -PathType Leaf) { return $path }
    }
    throw "Could not find $name. Install it, or set $Variable to the folder that contains it."
}

function Find-Llvm([string]$Program) { return Find-Tool $Program 'LLVM_DIR' 'LLVM\bin' }

function Find-Qemu { return Find-Tool 'qemu-system-x86_64' 'QEMU_DIR' 'qemu' }

function Find-QemuFirmware {
    $folder = Split-Path (Find-Qemu)
    foreach ($relative in 'share', '..\share\qemu') {
        $path = Join-Path (Join-Path $folder $relative) 'edk2-x86_64-code.fd'
        if (Test-Path -LiteralPath $path) { return (Get-Item -LiteralPath $path).FullName }
    }
    throw "QEMU was found in `"$folder`", but its UEFI firmware file edk2-x86_64-code.fd was not. Set QEMU_DIR to a full QEMU install folder."
}
