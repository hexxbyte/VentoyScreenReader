# Boots the logger plus the fake menu in QEMU, using only folders under build\.
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot '..\find_tools.ps1')
$clang = Find-Llvm clang
$linker = Find-Llvm lld-link
& "$PSScriptRoot\build.ps1"

$out = Join-Path $PSScriptRoot 'build'
$boot = Join-Path $out 'esp\EFI\BOOT'
New-Item -ItemType Directory -Force $boot | Out-Null

& $clang --target=x86_64-unknown-windows -ffreestanding -fno-stack-protector `
    -fshort-wchar -mno-red-zone -mno-stack-arg-probe -fno-builtin -O2 `
    -Wall -Wextra -c "$PSScriptRoot\test_menu.c" -o "$out\test_menu.obj"
if ($LASTEXITCODE) { throw 'compile failed' }
& $linker /subsystem:efi_application /entry:efi_main /nodefaultlib `
    "/out:$boot\BOOTORIG.EFI" "$out\test_menu.obj"
if ($LASTEXITCODE) { throw 'link failed' }
Copy-Item "$out\logger.efi" "$boot\BOOTX64.EFI" -Force

$log = Join-Path $out 'menu.log'
Remove-Item $log -ErrorAction SilentlyContinue

$qemu = Find-Qemu
$firmware = Find-QemuFirmware
# Relative paths below avoid quoting problems with spaces in folder names.
$qemuArgs = @(
    '-machine', 'q35', '-m', '256', '-display', 'none', '-nic', 'none',
    '-drive', "`"if=pflash,format=raw,readonly=on,file=$firmware`"",
    '-drive', 'format=raw,file=fat:rw:esp',
    '-debugcon', 'file:menu.log'
)
$p = Start-Process $qemu -ArgumentList $qemuArgs `
    -WorkingDirectory $out -PassThru -WindowStyle Hidden `
    -RedirectStandardError "$out\qemu-error.log"
try {
    $deadline = (Get-Date).AddSeconds(60)
    while ((Get-Date) -lt $deadline -and -not $p.HasExited) {
        if ((Test-Path $log) -and
            (Select-String -Path $log -Pattern 'next loader returned|^ERROR' -Quiet)) { break }
        Start-Sleep -Milliseconds 500
    }
} finally {
    if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force }
}

Get-Content "$out\qemu-error.log"
# The firmware may write its own messages to this port, so show only ours.
if (Test-Path $log) {
    Select-String -Path $log -Pattern 'LOGGER|HIGHLIGHT|ERROR:' | ForEach-Object Line
} else { 'No log file was created.' }
