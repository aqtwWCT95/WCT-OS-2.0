$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $MyInvocation.MyCommand.Path
$k = Join-Path $root 'kernel'
$out = Join-Path $root 'build_kernel'
$dist = Join-Path $root 'dist'
New-Item -ItemType Directory -Force -Path $out, $dist | Out-Null

function Resolve-Tool([string]$name, [string]$fallbackDir) {
    $exe = if ($fallbackDir) { Join-Path $fallbackDir ($name + '.exe') } else { '' }
    if ($fallbackDir -and (Test-Path -LiteralPath $exe)) { return $exe }
    $cmd = Get-Command $name -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    throw "$name not found. Set WCT_MINGW to the MinGW bin directory or add it to PATH."
}
$mingw = $env:WCT_MINGW
if (-not $mingw -and (Test-Path 'C:\mingw64\bin\gcc.exe')) { $mingw = 'C:\mingw64\bin' }
if (-not $mingw) { $mingw = '' }

$gcc = Resolve-Tool 'gcc' $mingw
$ld  = Resolve-Tool 'ld'  $mingw
$oc  = Resolve-Tool 'objcopy' $mingw
$pyCandidates = @()
if ($env:WCT_PYTHON) { $pyCandidates += $env:WCT_PYTHON }
$pyCandidates += 'C:\Users\Administrator\.dsh\dsh-runtimes\dsh-primary-runtime\dependencies\python\python.exe'
$pyCandidates += 'python'
$pyCandidates += 'python3'
$py = $null
foreach ($c in $pyCandidates) {
    if (-not $c) { continue }
    if (Test-Path -LiteralPath $c) { $py = $c; break }
    $cmd = Get-Command $c -ErrorAction SilentlyContinue
    if ($cmd) { $py = $cmd.Source; break }
}
if (-not $py) { throw 'Python not found. Set WCT_PYTHON to python.exe or add python to PATH.' }
if (-not $env:WCT_QUIET) {
    Write-Host "[kernel] gcc    = $gcc"
    Write-Host "[kernel] python = $py"
}
$cflags = @('-ffreestanding','-fno-stack-protector','-fno-builtin','-mno-red-zone','-mno-sse','-mno-mmx','-mno-80387','-O2','-Wall','-Wextra','-Wno-unused-parameter','-Wno-unused-function','-fno-asynchronous-unwind-tables','-fno-unwind-tables','-fno-ident','-g0')

function Convert-ToMsys([string]$p) {
    if ($p -match '^([A-Za-z]):\\(.*)$') { return '/' + $matches[1].ToLower() + '/' + ($matches[2] -replace '\\','/') }
    return ($p -replace '\\','/')
}

# --- Embedded MicroPython core (built by kernel/mp/Makefile through Git Bash) ---
$mpyRoot = Join-Path $root 'third_party\micropython'
$mpyBuild = Join-Path $root 'build_mpy'
$mpObjects = @()
if (Test-Path (Join-Path $mpyRoot 'py\mpconfig.h')) {
    $bashCandidates = @()
    if ($env:WCT_BASH) { $bashCandidates += $env:WCT_BASH }
    $bashCandidates += 'C:\Program Files\Git\bin\bash.exe'
    $bashCandidates += 'C:\Program Files\Git\usr\bin\bash.exe'
    $bash = $null
    foreach ($c in $bashCandidates) {
        if ($c -and (Test-Path -LiteralPath $c)) { $bash = $c; break }
    }
    if (-not $bash) {
        $cmd = Get-Command bash -ErrorAction SilentlyContinue
        if ($cmd) { $bash = $cmd.Source }
    }
    if (-not $bash) { throw 'Git Bash not found (needed to build embedded MicroPython). Set WCT_BASH.' }
    if (-not $env:WCT_QUIET) { Write-Host "[kernel] mpy    = building MicroPython core (kernel/mp)" }
    $mingwUnix = Convert-ToMsys $mingw
    $mpDir = Convert-ToMsys (Join-Path $k 'mp')
    $pyUnix = Convert-ToMsys $py
    $makeCmd = "export PATH='${mingwUnix}:/usr/bin:/bin:`$PATH'; cd '$mpDir' && make -j4 PYTHON='$pyUnix'"
    & $bash -lc $makeCmd
    if ($LASTEXITCODE) { throw 'MicroPython core build failed' }
    $mpObjects = @(Get-ChildItem -LiteralPath $mpyBuild -Recurse -Filter '*.o' | ForEach-Object { $_.FullName })
    if ($mpObjects.Count -eq 0) { throw 'MicroPython objects not found in build_mpy' }
    if (-not $env:WCT_QUIET) { Write-Host "[kernel] mpy    = $($mpObjects.Count) objects" }
} else {
    Write-Warning 'third_party/micropython missing; run: python tools/fetch_micropython.py'
    throw 'MicroPython source not found'
}

& $gcc @cflags -c (Join-Path $k 'boot.S') -o (Join-Path $out 'boot.o'); if ($LASTEXITCODE) { exit 1 }
& $gcc @cflags -I $k -I (Join-Path $k 'mp') -I $mpyBuild -I $mpyRoot -c (Join-Path $k 'kernel.c') -o (Join-Path $out 'kernel.o'); if ($LASTEXITCODE) { exit 1 }
$libgcc = (& $gcc -print-libgcc-file-name).Trim()
$ldArgs = @('-m','i386pep','-T',(Join-Path $k 'linker-pe.ld'),'--image-base','0x800000','--section-alignment','0x1000','--file-alignment','0x200','-s','-o',(Join-Path $out 'kernel.pe'),(Join-Path $out 'boot.o'),(Join-Path $out 'kernel.o')) + $mpObjects
if ($libgcc -and (Test-Path -LiteralPath $libgcc)) { $ldArgs += $libgcc }
& $ld @ldArgs; if ($LASTEXITCODE) { exit 1 }
& $py (Join-Path $root 'tools\pe2elf.py') (Join-Path $out 'kernel.pe') (Join-Path $dist 'WCT-OS-kernel.elf'); if ($LASTEXITCODE) { exit 1 }
Write-Host "kernel built: $(Join-Path $dist 'WCT-OS-kernel.elf') ($((Get-Item (Join-Path $dist 'WCT-OS-kernel.elf')).Length) bytes)"