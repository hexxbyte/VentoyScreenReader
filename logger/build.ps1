# Builds build\logger.efi with LLVM. It does not touch any drive but this folder's.
$ErrorActionPreference = 'Stop'
$out = Join-Path $PSScriptRoot 'build'
New-Item -ItemType Directory -Force $out | Out-Null

clang --target=x86_64-unknown-windows -ffreestanding -fno-stack-protector `
    -fshort-wchar -mno-red-zone -mno-stack-arg-probe -fno-builtin -O2 `
    -Wall -Wextra -c "$PSScriptRoot\logger.c" -o "$out\logger.obj"
if ($LASTEXITCODE) { throw 'compile failed' }

lld-link /subsystem:efi_application /entry:efi_main /nodefaultlib `
    "/out:$out\logger.efi" "$out\logger.obj"
if ($LASTEXITCODE) { throw 'link failed' }

Write-Host "Built $out\logger.efi"
