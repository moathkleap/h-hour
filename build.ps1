<#
Builds H-Hour on Windows. Needs Python 3.10+; the compiler (zig) and raylib are fetched
into -Toolchain on first use, so nothing is installed system-wide.

  .\build.ps1                 build the game and the tests
  .\build.ps1 -Target tests   build only the tests
  .\build.ps1 -Target server  build the match server, for Windows and for Linux
#>
param(
    [ValidateSet('all', 'tests', 'game', 'server')][string]$Target = 'all',
    [string]$Toolchain = "$HOME\.gc-toolchain",
    [string]$Python = 'python'
)
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$zig = "$Toolchain\venv\Lib\site-packages\ziglang\zig.exe"
$raylib = "$Toolchain\raylib\raylib-5.5_win64_mingw-w64"

New-Item -ItemType Directory -Force "$Toolchain\obj" | Out-Null
if (-not (Test-Path $zig)) {
    & $Python -m venv "$Toolchain\venv"
    & "$Toolchain\venv\Scripts\python.exe" -m pip install -q --disable-pip-version-check ziglang==0.17.1
    if ($LASTEXITCODE) { throw 'could not install the compiler' }
}
if ($Target -in 'all', 'game' -and -not (Test-Path $raylib)) {
    New-Item -ItemType Directory -Force "$Toolchain\raylib" | Out-Null
    $zip = "$Toolchain\raylib\raylib.zip"
    if (-not (Test-Path $zip)) {
        Invoke-WebRequest -UseBasicParsing -OutFile $zip `
            'https://github.com/raysan5/raylib/releases/download/5.5/raylib-5.5_win64_mingw-w64.zip'
    }
    if ((Get-FileHash $zip -Algorithm SHA256).Hash -ne 'FE8FEDA1B92FC02826E2D19C631D648FD0563B93B144893FE18140E9FE4FB6FD') {
        throw "raylib.zip is not the expected file. Delete $zip and try again."
    }
    Expand-Archive -Force $zip "$Toolchain\raylib"
}

# Short cache paths keep the compiler clear of the Windows path length limit.
$env:ZIG_GLOBAL_CACHE_DIR = "$Toolchain\cache"
$env:ZIG_LOCAL_CACHE_DIR = "$Toolchain\cache"
$flags = @('-std=c++20', '-O2', '-g0', '-Wall', '-Wextra',
    '-fno-exceptions', '-fno-rtti', "-I$root\core\include", "-I$root", '-isystem', "$raylib\include")

$windows = 'x86_64-windows-gnu'
$linux = 'x86_64-linux-musl'   # runs on any distribution
$sets = @{ core = Get-ChildItem "$root\core\src\*.cpp"; net = Get-ChildItem "$root\net\*.cpp"; server = Get-ChildItem "$root\server\*.cpp"; tests = Get-ChildItem "$root\tests\*.cpp"; client = Get-ChildItem "$root\client\*.cpp" }
$newestHeader = (Get-ChildItem "$root\core\include\gc\*.h", "$root\net\*.h", "$root\client\*.h" -ErrorAction SilentlyContinue |
    Measure-Object LastWriteTime -Maximum).Maximum
$objects = @{}
$pending = @()
$parts = switch ($Target) { 'tests' { 'core', 'net', 'tests' } 'game' { 'core', 'net', 'client' } 'server' { 'core', 'net', 'server', 'linux-core', 'linux-net', 'linux-server' } default { 'core', 'net', 'server', 'tests', 'client' } }
foreach ($set in $parts) {
    $objects[$set] = @()
    $goal = if ($set -like 'linux-*') { $linux } else { $windows }
    foreach ($file in $sets[$set -replace '^linux-']) {
        $obj = "$Toolchain\obj\$set-$($file.BaseName).o"
        $objects[$set] += $obj
        $built = if (Test-Path $obj) { (Get-Item $obj).LastWriteTime } else { [datetime]::MinValue }
        if ($file.LastWriteTime -gt $built -or $newestHeader -gt $built) { $pending += , @($file.FullName, $obj, $goal) }
    }
}
# Four compilers at a time: enough to be quick without exhausting an 8 GB machine.
$running = @()
$failed = $false
foreach ($job in $pending) {
    while (@($running | Where-Object { -not $_.HasExited }).Count -ge 4) { Start-Sleep -Milliseconds 50 }
    $argList = @('c++', '-target', $job[2]) + $flags + @('-c', $job[0], '-o', $job[1])
    $p = Start-Process $zig -ArgumentList ($argList | ForEach-Object { "`"$_`"" }) -NoNewWindow -PassThru
    $null = $p.Handle   # keeps ExitCode readable after the process ends
    $running += $p
}
foreach ($p in $running) { $p.WaitForExit(); if ($p.ExitCode) { $failed = $true } }
if ($failed) { throw 'compilation failed' }

New-Item -ItemType Directory -Force "$root\bin" | Out-Null
function Link($name, $objs, $extra, $goal = $windows) {
    $file = if ($goal -eq $windows) { "$name.exe" } else { $name }
    & $zig c++ -target $goal -O2 -s @objs @extra -o "$root\bin\$file"
    if ($LASTEXITCODE) { throw "linking $name failed" }
    Remove-Item "$root\bin\$name.pdb" -ErrorAction SilentlyContinue
    "built bin\$file"
}
if ($Target -in 'all', 'tests') { Link 'gc_tests' ($objects.core + $objects.net + $objects.tests) @('-lws2_32') }
if ($Target -in 'all', 'server') { Link 'H-Hour-server' ($objects.core + $objects.net + $objects.server) @('-lws2_32') }
if ($Target -eq 'server') { Link 'H-Hour-server-linux' ($objects.'linux-core' + $objects.'linux-net' + $objects.'linux-server') @('-static') $linux }
if ($Target -in 'all', 'game') {
    Link 'H-Hour' ($objects.core + $objects.net + $objects.client) @("$raylib\lib\libraylib.a", '-lws2_32', '-lopengl32', '-lgdi32', '-lwinmm', '-luser32', '-lshell32', '-Wl,--subsystem,windows')
}
