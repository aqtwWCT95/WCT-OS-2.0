# Build the built-in WCT Linux GUI demo as a static Linux ELF64 (ET_EXEC)
# Uses MinGW gcc/ld to produce a fixed-address PE image, then pe2elf.py converts it to ELF64.
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$proj = $root
$src = Join-Path $proj 'linux\lxgui'
$out = Join-Path $proj 'linux\esp\compat\bin'
$tmp = Join-Path $proj 'build_lxgui'
New-Item -ItemType Directory -Force -Path $out, $tmp | Out-Null

$mingw = $env:WCT_MINGW
if (-not $mingw -and (Test-Path 'C:\mingw64\bin\gcc.exe')) { $mingw = 'C:\mingw64\bin' }
if (-not $mingw) { $mingw = '' }
function Find-Tool([string]$n) {
    $p = if ($mingw) { Join-Path $mingw ($n + '.exe') } else { '' }
    if ($p -and (Test-Path -LiteralPath $p)) { return $p }
    $c = Get-Command $n -ErrorAction SilentlyContinue
    if ($c) { return $c.Source }
    throw "$n not found"
}
$gcc = Find-Tool 'gcc'
$ld  = Find-Tool 'ld'
$py = $env:WCT_PYTHON
if (-not $py -and (Test-Path 'C:\Users\Administrator\.dsh\dsh-runtimes\dsh-primary-runtime\dependencies\python\python.exe')) {
    $py = 'C:\Users\Administrator\.dsh\dsh-runtimes\dsh-primary-runtime\dependencies\python\python.exe'
}
if (-not $py) { $py = (Get-Command python -ErrorAction SilentlyContinue).Source }
if (-not $py) { throw 'Python not found' }

$cflags = @('-ffreestanding','-fno-builtin','-fno-stack-protector','-mno-red-zone','-mno-sse','-mno-mmx','-mno-80387','-mno-stack-arg-probe','-O2','-Wall','-Wextra','-Wno-unused-parameter','-fno-asynchronous-unwind-tables','-fno-unwind-tables','-fno-ident','-g0')
& $gcc @cflags -c (Join-Path $src 'start.S') -o (Join-Path $tmp 'start.o'); if ($LASTEXITCODE) { exit 1 }
& $gcc @cflags -I (Join-Path $proj 'kernel') -c (Join-Path $src 'lxgui.c') -o (Join-Path $tmp 'lxgui.o'); if ($LASTEXITCODE) { exit 1 }
$pe = Join-Path $tmp 'lxgui.pe'
& $ld -m i386pep -T (Join-Path $src 'lxgui.ld') --image-base 0x400000 --section-alignment 0x1000 --file-alignment 0x200 -s -o $pe (Join-Path $tmp 'start.o') (Join-Path $tmp 'lxgui.o'); if ($LASTEXITCODE) { exit 1 }
$elf = Join-Path $out 'lxgui'
& $py (Join-Path $proj 'tools\pe2elf.py') $pe $elf; if ($LASTEXITCODE) { exit 1 }
Write-Host "lxgui built: $elf ($((Get-Item $elf).Length) bytes)"
