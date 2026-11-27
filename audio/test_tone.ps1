# Boots the tone test in QEMU and records the virtual HD Audio card to a WAV.
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot '..\find_tools.ps1')
$clang = Find-Llvm clang
$linker = Find-Llvm lld-link
$out = Join-Path $PSScriptRoot 'build'
$esp = Join-Path $out 'esp'
New-Item -ItemType Directory -Force "$esp\EFI\BOOT" | Out-Null

& $clang --target=x86_64-unknown-windows -ffreestanding -fno-stack-protector `
    -fshort-wchar -mno-red-zone -mno-stack-arg-probe -fno-builtin -O2 `
    -Wall -Wextra -c "$PSScriptRoot\tone_test.c" -o "$out\tone_test.obj"
if ($LASTEXITCODE) { throw 'compile failed' }
& $linker /subsystem:efi_application /entry:efi_main /nodefaultlib `
    "/out:$esp\EFI\BOOT\BOOTX64.EFI" "$out\tone_test.obj"
if ($LASTEXITCODE) { throw 'link failed' }
Copy-Item "$PSScriptRoot\..\opencore-release\extracted\X64\EFI\OC\Drivers\AudioDxe.efi" $esp -Force

Remove-Item "$out\tone.log", "$out\tone.wav" -ErrorAction SilentlyContinue
$qemu = Find-Qemu
$firmware = Find-QemuFirmware
$qemuArgs = @(
    '-machine', 'q35', '-m', '256', '-display', 'none', '-nic', 'none',
    '-drive', "`"if=pflash,format=raw,readonly=on,file=$firmware`"",
    '-drive', 'format=raw,file=fat:rw:esp',
    '-audiodev', 'wav,id=rec,path=tone.wav',
    '-device', 'ich9-intel-hda', '-device', 'hda-output,audiodev=rec',
    '-debugcon', 'file:tone.log', '-monitor', 'stdio'
)
$info = New-Object Diagnostics.ProcessStartInfo
$info.FileName = $qemu
$info.Arguments = $qemuArgs -join ' '
$info.WorkingDirectory = $out
$info.UseShellExecute = $false
$info.RedirectStandardInput = $true
$info.RedirectStandardOutput = $true
$p = [Diagnostics.Process]::Start($info)
$null = $p.StandardOutput.ReadToEndAsync()
try {
    $deadline = (Get-Date).AddSeconds(60)
    while ((Get-Date) -lt $deadline -and -not $p.HasExited) {
        if ((Test-Path "$out\tone.log") -and
            (Select-String -Path "$out\tone.log" -Pattern 'TONE: done' -Quiet)) { break }
        Start-Sleep -Milliseconds 500
    }
    Start-Sleep -Seconds 1
    # A clean quit lets QEMU finish the WAV header.
    $p.StandardInput.WriteLine('quit')
    $null = $p.WaitForExit(10000)
} finally {
    if (-not $p.HasExited) { $p.Kill() }
}

if (Test-Path "$out\tone.log") {
    Select-String -Path "$out\tone.log" -Pattern '^(TONE|FAIL)' | ForEach-Object Line
} else { 'No log file was created.' }
if (Test-Path "$out\tone.wav") { python -I "$PSScriptRoot\check_wav.py" "$out\tone.wav" }
else { 'No recording was created.' }
