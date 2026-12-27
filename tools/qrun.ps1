param(
  [string[]]$Cmds = @(),
  [string]$Shot = "",
  [int]$BootWait = 15,
  [int]$CmdWait = 2,
  [switch]$KeepLog
)
$proj = Split-Path -Parent $PSScriptRoot
$t = Join-Path $proj "test"
$py = "C:\Users\Administrator\.dsh\dsh-runtimes\dsh-primary-runtime\dependencies\python\python.exe"
$q = "C:\QEMU\QEMU\qemu-system-x86_64.exe"
Get-Process qemu-system-x86_64 -ErrorAction SilentlyContinue | Stop-Process -Force
Start-Sleep -Milliseconds 600
if (-not $KeepLog) { Remove-Item (Join-Path $t "qemu.log") -ErrorAction SilentlyContinue }
$qargs = @(
  "-name","WCT-OS-Test","-machine","q35","-m","1536","-smp","2",
  "-drive","if=pflash,format=raw,readonly=on,file=C:\QEMU\QEMU\share\edk2-x86_64-code.fd",
  "-drive","if=pflash,format=raw,file=$t\OVMF_VARS.fd",
  "-drive","file=$proj\dist\WCT-OS-LTS-1.0-Multicolor-LCS.img,format=raw,if=ide",
  "-device","VGA","-display","none",
  "-monitor","tcp:127.0.0.1:45454,server,nowait",
  "-boot","order=d","-no-reboot","-d","int,cpu_reset","-D","$t\qemu.log"
)
Start-Process -FilePath $q -ArgumentList $qargs -WorkingDirectory $t -WindowStyle Hidden | Out-Null
Start-Sleep -Seconds $BootWait
foreach ($c in $Cmds) {
  if (-not (Get-Process qemu-system-x86_64 -ErrorAction SilentlyContinue)) { break }
  & $py (Join-Path $proj "tools\qmon.py") type $c | Out-Null
  & $py (Join-Path $proj "tools\qmon.py") keys ret | Out-Null
  Start-Sleep -Seconds $CmdWait
}
$alive = [bool](Get-Process qemu-system-x86_64 -ErrorAction SilentlyContinue)
"qemu alive: $alive"
if ($alive -and $Shot) { & $py (Join-Path $proj "tools\qmon.py") shot (Join-Path $t $Shot) }
if (-not $alive) {
  $l = Get-Content (Join-Path $t "qemu.log")
  $idx = ($l | Select-String -Pattern '^\s+\d+: v=' | Select-Object -Last 1).LineNumber
  if ($idx) { ($l[($idx - 1)..($idx + 8)]) -join "`n" }
}