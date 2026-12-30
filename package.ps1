<#
Builds the game and packs it for players: dist\H-Hour-windows.zip holds one folder with the
program, its data, a short guide and the sources and licences.

  .\package.ps1             build, then pack
  .\package.ps1 -NoBuild    pack the program that is already in bin\
#>
param([switch]$NoBuild, [string]$Toolchain = "$HOME\.gc-toolchain")
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
if (-not $NoBuild) { & "$root\build.ps1" -Target game -Toolchain $Toolchain }

$stage = Join-Path ([IO.Path]::GetTempPath()) ("h-hour-" + [guid]::NewGuid().ToString('N'))
$game = New-Item -ItemType Directory "$stage\H-Hour"
Copy-Item "$root\bin\H-Hour.exe", "$root\tools\package\README.txt" $game
Copy-Item -Recurse "$root\data" "$game\data"
(Get-Content -Raw "$root\tools\package\SOURCES.txt") + (Get-Content -Raw "$Toolchain\raylib\raylib-5.5_win64_mingw-w64\LICENSE") |
    Set-Content -Encoding ASCII "$game\LICENSES.txt"

New-Item -ItemType Directory -Force "$root\dist" | Out-Null
$zip = "$root\dist\H-Hour-windows.zip"
Remove-Item -Force $zip -ErrorAction SilentlyContinue
# Compress-Archive of Windows PowerShell writes backslashes into the names, which only Windows understands.
Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
$pack = [IO.Compression.ZipFile]::Open($zip, 'Create')
foreach ($file in Get-ChildItem -Recurse -File $game | Sort-Object FullName) {
    $null = [IO.Compression.ZipFileExtensions]::CreateEntryFromFile($pack, $file.FullName, $file.FullName.Substring($game.FullName.Length - $game.Name.Length).Replace('\', '/'), 'Optimal')
}
$pack.Dispose()
Remove-Item -Recurse -Force -LiteralPath $stage
"packed $zip"
"SHA256 $((Get-FileHash $zip -Algorithm SHA256).Hash)"
