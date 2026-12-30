# Build WCT OS 2.0: kernel ELF -> GRUB standalone BOOTX64.EFI -> USB image (default 128 MiB)
#
#   .\build-usb.ps1
#   .\build-usb.ps1 -SizeMB 128 -Output dist\WCT-OS-2.0-USB.img
#
# Requires: MinGW-w64 gcc/ld/objcopy (x86_64), Python 3, GRUB x86_64-efi tools.
# Set WCT_MINGW / WCT_PYTHON / WCT_GRUB_DIR to override auto-detected paths.
# WCT_GRUB_DIR must contain grub-mkstandalone.exe and x86_64-efi\.
param(
    [int]$SizeMB = 128,
    [string]$Output = "dist\WCT-OS-2.0-USB.img"
)
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
Set-Location $root
New-Item -ItemType Directory -Force -Path (Join-Path $root 'dist'), (Join-Path $root 'boot_k\esp\EFI\BOOT') | Out-Null

# 1) compile native Multiboot2 kernel
& (Join-Path $root 'build-kernel.ps1')
if ($LASTEXITCODE -ne 0) { throw 'kernel build failed' }

# 2) locate GRUB standalone tool
$grubDir = $env:WCT_GRUB_DIR
$grubExe = ''
if ($grubDir -and (Test-Path (Join-Path $grubDir 'grub-mkstandalone.exe'))) {
    $grubExe = Join-Path $grubDir 'grub-mkstandalone.exe'
} else {
    $cmd = Get-Command grub-mkstandalone -ErrorAction SilentlyContinue
    if ($cmd) { $grubExe = $cmd.Source }
    if (-not $grubExe -and (Test-Path 'C:\grub\grub-mkstandalone.exe')) { $grubExe = 'C:\grub\grub-mkstandalone.exe'; $grubDir = 'C:\grub' }
}
if (-not $grubExe) { throw 'grub-mkstandalone not found. Set WCT_GRUB_DIR to the GRUB directory.' }
if (-not $grubDir) { $grubDir = Split-Path -Parent $grubExe }
$grubModDir = Join-Path $grubDir 'x86_64-efi'
if (-not (Test-Path $grubModDir)) { throw "GRUB module directory missing: $grubModDir" }

# 3) locate Python
$py = $env:WCT_PYTHON
if (-not $py) {
    foreach ($c in @('C:\Users\Administrator\.dsh\dsh-runtimes\dsh-primary-runtime\dependencies\python\python.exe', 'python', 'python3')) {
        if (Test-Path -LiteralPath $c) { $py = $c; break }
        $cmd = Get-Command $c -ErrorAction SilentlyContinue
        if ($cmd) { $py = $cmd.Source; break }
    }
}
if (-not $py) { throw 'Python not found. Set WCT_PYTHON.' }

# 4) package GRUB standalone with embedded multi-resolution kernels + busybox + Linux GUI demo + font
$busybox = Join-Path $root 'linux\esp\compat\bin\busybox'
if (-not (Test-Path $busybox)) { throw "busybox module missing: $busybox" }
& powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $root 'linux\build-lxgui.ps1')
if ($LASTEXITCODE -ne 0) { throw 'lxgui build failed' }
$lxgui = Join-Path $root 'linux\esp\compat\bin\lxgui'
if (-not (Test-Path $lxgui)) { throw "lxgui module missing: $lxgui" }
$videoDir = Join-Path $root 'build_kernel\video'
& $py (Join-Path $root 'tools\mkvideo.py') (Join-Path $root 'dist\WCT-OS-kernel.elf') $videoDir
if ($LASTEXITCODE -ne 0) { throw 'mkvideo.py failed' }
$outEfi = Join-Path $root 'boot_k\esp\EFI\BOOT\BOOTX64.EFI'
$grubArgs = @('-O','x86_64-efi','-d',$grubModDir,'-o',$outEfi,
    '--modules=part_gpt part_msdos fat normal multiboot2 search search_fs_file configfile all_video gfxterm font',
    'boot/grub/grub.cfg=boot_k/grub.cfg',
    ('boot/busybox=' + $busybox),
    ('boot/lxgui=' + $lxgui),
    'boot/grub/fonts/unicode.pf2=boot_k/grub_font.pf2')
foreach ($m in @('720','768','900','1080','1440','1024')) {
    $grubArgs += ('boot/WCT-' + $m + '.elf=' + (Join-Path $videoDir ('WCT-OS-kernel-' + $m + '.elf')))
}
& $grubExe @grubArgs
if ($LASTEXITCODE -ne 0) { throw 'grub-mkstandalone failed' }
# reset saved boot resolution to default 720p (index 0) in the fresh image
Set-Content -LiteralPath (Join-Path $root 'boot_k\esp\WCTRES.CFG') -Value "set wct_default=0`n" -NoNewline -Encoding ascii
# 5) build GPT + FAT32 ESP + WCTSTORE image
$outPath = if ([System.IO.Path]::IsPathRooted($Output)) { $Output } else { Join-Path $root $Output }
New-Item -ItemType Directory -Force -Path (Split-Path -Parent $outPath) | Out-Null
& $py (Join-Path $root 'linux\make_wct_image.py') (Join-Path $root 'boot_k\esp') $outPath $SizeMB
if ($LASTEXITCODE -ne 0) { throw 'make_wct_image.py failed' }
Write-Host "USB image built: $outPath"
