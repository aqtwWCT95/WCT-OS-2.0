# Build script for WCT-OS LTS 1.0 Multicolor + WCT-LCS (standalone copy)
#
#   .\build.ps1              build native.efi + initrd.img + disk image
#   .\build.ps1 -NativeOnly  only rebuild native\build\native.efi
#
# Everything is written inside this folder (wctos-multicolor-lcs\); the
# original H:\wctos tree is never modified.
param(
    [switch]$NativeOnly,
    [string]$Gcc = "C:\mingw64\bin\gcc.exe",
    [string]$Python = ""
)

$ErrorActionPreference = "Stop"
$here = $PSScriptRoot
Set-Location $here

if (-not $Python) {
    $candidates = @(
        "C:\Users\Administrator\.dsh\dsh-runtimes\dsh-primary-runtime\dependencies\python\python.exe",
        "python", "py"
    )
    foreach ($c in $candidates) {
        $cmd = Get-Command $c -ErrorAction SilentlyContinue
        if ($cmd) { $Python = $cmd.Source; break }
    }
}
if (-not $Python) { throw "python not found; pass -Python <path>" }
Write-Host "[build] gcc    = $Gcc"
Write-Host "[build] python = $Python"

# 1) native shell (freestanding C, UEFI application)
New-Item -ItemType Directory -Force -Path "$here\native\build" | Out-Null
& $Gcc -ffreestanding -fno-stack-protector -fno-builtin -mno-red-zone -O2 -Inative -c native\main.c -o native\build\main.o
if ($LASTEXITCODE -ne 0) { throw "native compile failed" }
& $Gcc '-nostdlib' '-Wl,--subsystem,10' '-Wl,-e,efi_main' '-Wl,--image-base,0x10000000' '-Wl,--enable-reloc-section' '-Wl,--gc-sections' '-o' 'native/build/native.efi' 'native/build/main.o' '-lgcc'
if ($LASTEXITCODE -ne 0) { throw "native link failed" }
$efi = Get-Item "native\build\native.efi"
Write-Host "[build] native.efi $($efi.Length) bytes"
if ($NativeOnly) { return }

# 2) stage the ESP tree: new native shell + WCT-LCS overlay + repo
Copy-Item "native\build\native.efi" "linux\esp\EFI\BOOT\BOOTX64.EFI" -Force
& $Python "lcs\install_lcs.py"
if ($LASTEXITCODE -ne 0) { throw "install_lcs.py failed" }

# 3) rebuild the initramfs from linux\rootfs (now including the WCT-LCS scripts)
Push-Location "linux"
& $Python "make_initramfs.py"
if ($LASTEXITCODE -ne 0) { Pop-Location; throw "make_initramfs.py failed" }
Pop-Location
Copy-Item "linux\initrd.img" "linux\esp\wct\initrd.img" -Force

# 4) build the bootable GPT + FAT32 image
New-Item -ItemType Directory -Force -Path "$here\dist" | Out-Null
& $Python "linux\make_wct_image.py" "$here\linux\esp" "$here\dist\WCT-OS-LTS-1.0-Multicolor-LCS.img" 320
if ($LASTEXITCODE -ne 0) { throw "make_wct_image.py failed" }
Write-Host "[build] done: dist\WCT-OS-LTS-1.0-Multicolor-LCS.img"