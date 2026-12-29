#Requires -Version 5.1
# Launch WCT OS 2.0 in QEMU with UEFI (OVMF), e1000 NIC and xHCI USB keyboard/mouse.
$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $MyInvocation.MyCommand.Path
Set-Location $Root

$qemu = (Get-Command qemu-system-x86_64 -ErrorAction SilentlyContinue).Source
if (-not $qemu -and (Test-Path "C:\QEMU\QEMU\qemu-system-x86_64.exe")) {
    $qemu = "C:\QEMU\QEMU\qemu-system-x86_64.exe"
}
if (-not $qemu) { throw "qemu-system-x86_64 not found." }

$image = Join-Path $Root "dist\WCT-OS-2.0-USB.img"
if (-not (Test-Path -LiteralPath $image)) {
    $legacy = Join-Path $Root "dist\WCT-OS-LTS-1.0.img"
    if (Test-Path -LiteralPath $legacy) { $image = $legacy }
    else { throw "WCT-OS image not found. Run build-usb.ps1 first." }
}

$share = Join-Path (Split-Path $qemu) "share"
$code = Join-Path $share "edk2-x86_64-code.fd"
$vars = Join-Path $share "edk2-i386-vars.fd"
if (-not (Test-Path -LiteralPath $code) -or -not (Test-Path -LiteralPath $vars)) {
    throw "OVMF firmware not found next to QEMU."
}

New-Item -ItemType Directory -Force -Path build | Out-Null
Copy-Item -LiteralPath $vars -Destination build\OVMF_VARS.fd -Force

Write-Host "WCT OS 2.0  //  UEFI boot via OVMF (q35, e1000, xHCI USB input)"
Write-Host "Image: $image"
Write-Host "Boot menu: 1280x720 default (720p/768p/900p/1080p/1440p/1024x768)"
Write-Host ""

$extra = @()
if ($env:WCT_DISPLAY) { $extra += @("-display", $env:WCT_DISPLAY) } else { $extra += @("-display", "gtk") }
if ($env:WCT_SERIAL) { $extra += @("-serial", $env:WCT_SERIAL) } else { $extra += @("-serial", "none") }

& $qemu `
    -name "WCT OS 2.0" `
    -machine q35 `
    -m 512 `
    -smp 2 `
    -drive "if=pflash,format=raw,readonly=on,file=$code" `
    -drive "if=pflash,format=raw,file=$Root\build\OVMF_VARS.fd" `
    -drive "file=$image,format=raw,if=ide" `
    -device qemu-xhci `
    -device usb-kbd `
    -device usb-mouse `
    -nic "user,model=e1000" `
    -vga std `
    @extra `
    -boot "order=c" `
    -no-reboot
