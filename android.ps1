<#
Builds the game for Android phones and tablets: dist\H-Hour-android.apk

  .\android.ps1                    for phones (64-bit ARM)
  .\android.ps1 -Test              for tests: only for the emulator (x86_64), and open to the debugger

Needs, besides what build.ps1 fetches:
  Android Studio with the Android SDK (it brings Java and the packaging tools)
  the Android NDK r30, unpacked into <Toolchain>\android\ndk\android-ndk-r30
  the source of raylib 5.5 in <Toolchain>\raylib\raylib-5.5-src
It also runs with PowerShell on Linux, where .github/workflows/game.yml names these places.
The file is signed with the test key of this computer, which is made if there is none. An app signed with another key
cannot replace an installed one: it has to be removed first.
#>
param([switch]$Test, [string]$Toolchain = "$HOME/.gc-toolchain", [string]$Sdk = "$env:LOCALAPPDATA/Android/Sdk", [string]$Java = "$env:ProgramFiles/Android/Android Studio/jbr",
    [string]$Ndk = "$Toolchain/android/ndk/android-ndk-r30", [string]$Raylib = "$Toolchain/raylib/raylib-5.5-src/src", [string]$Python = "$Toolchain/venv/Scripts/python.exe",
    [string]$Key = "$HOME/.android/debug.keystore", [string]$Out = '')
$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$exe, $bat, $host_ = if ($env:OS -eq 'Windows_NT') { '.exe', '.bat', 'windows-x86_64' } else { '', '', 'linux-x86_64' }
$tools = (Get-ChildItem "$Sdk/build-tools" -Directory -ErrorAction SilentlyContinue | Where-Object { Test-Path "$($_.FullName)/aapt2$exe" } | Sort-Object { [version]$_.Name } | Select-Object -Last 1).FullName
$jar = (Get-ChildItem "$Sdk/platforms/*/android.jar" -ErrorAction SilentlyContinue | Select-Object -Last 1).FullName
foreach ($need in $ndk, $raylib, $python, "$Java/bin/javac$exe", $tools, $jar) { if (-not $need -or -not (Test-Path $need)) { throw "missing: $need (see the top of android.ps1)" } }
$bin = "$ndk/toolchains/llvm/prebuilt/$host_/bin"
$glue = "$ndk/sources/android/native_app_glue"
$work = "$Toolchain/android/build"
New-Item -ItemType Directory -Force "$work/obj", "$root/dist" | Out-Null
function Run($what, $exe, $list) { & $exe @list; if ($LASTEXITCODE) { throw "$what failed" } }

# raylib, changed for the phone (see the file)
$patch = "$root/android/raylib.patch.py"
$own = "$work/raylib"
Run 'changing raylib' $python @($patch, $raylib, $own)

$c = @('-O2', '-g0', '-fPIC', '-fsigned-char', '-ffunction-sections', '-fdata-sections', "-I$glue", '-isystem', $own)
$cflags = $c + @('-std=gnu99', '-w', '-DPLATFORM_ANDROID', '-DGRAPHICS_API_OPENGL_ES3')
$cxxflags = $c + @('-std=c++20', '-Wall', '-Wextra', '-fno-exceptions', '-fno-rtti', "-I$root/core/include", "-I$root")
$sources = @(Get-ChildItem "$root/core/src/*.cpp", "$root/net/*.cpp", "$root/client/*.cpp") + @('rcore', 'rshapes', 'rtextures', 'rtext', 'rmodels', 'raudio', 'utils' | ForEach-Object { Get-Item "$own/$_.c" }) + (Get-Item "$glue/android_native_app_glue.c")
$newest = (Get-ChildItem "$root/core/include/gc/*.h", "$root/net/*.h", "$root/client/*.h", "$own/raylib.h", "$own/rlgl.h" | Measure-Object LastWriteTime -Maximum).Maximum
$changed = (Get-ChildItem "$own/raylib.h", "$own/rlgl.h", "$own/platforms/rcore_android.c" | Measure-Object LastWriteTime -Maximum).Maximum
$machines = if ($Test) { @{ 'x86_64' = 'x86_64-linux-android26' } } else { @{ 'arm64-v8a' = 'aarch64-linux-android26' } }

$running = @()
$objects = @{}
foreach ($abi in $machines.Keys) {
    $objects[$abi] = @()
    foreach ($file in $sources) {
        $obj = "$work/obj/$abi-$($file.Directory.Name)-$($file.BaseName).o"
        $objects[$abi] += $obj
        $built = if (Test-Path $obj) { (Get-Item $obj).LastWriteTime } else { [datetime]::MinValue }
        if ($file.LastWriteTime -le $built -and $(if ($file.Extension -eq '.c') { $changed } else { $newest }) -le $built) { continue }
        while (@($running | Where-Object { -not $_.HasExited }).Count -ge 4) { Start-Sleep -Milliseconds 50 }
        $isC = $file.Extension -eq '.c'
        $list = @("--target=$($machines[$abi])") + $(if ($isC) { $cflags } else { $cxxflags }) + @('-c', $file.FullName, '-o', $obj)
        $p = Start-Process $(if ($isC) { "$bin/clang$exe" } else { "$bin/clang++$exe" }) -ArgumentList ($list | ForEach-Object { "`"$_`"" }) -NoNewWindow -PassThru
        $null = $p.Handle   # keeps ExitCode readable after the process ends
        $running += $p
    }
}
$failed = $false
foreach ($p in $running) { $p.WaitForExit(); if ($p.ExitCode) { $failed = $true } }
if ($failed) { throw 'compilation failed' }

# The files of the app: the libraries and the data, with a list from which the game unpacks it.
$stage = "$work/" + [guid]::NewGuid().ToString('N')
New-Item -ItemType Directory -Force "$stage/assets", "$stage/classes" | Out-Null
foreach ($abi in $machines.Keys) {
    New-Item -ItemType Directory -Force "$stage/lib/$abi" | Out-Null
    Run "linking for $abi" "$bin/clang++$exe" (@("--target=$($machines[$abi])", '-shared', '-static-libstdc++', '-s', '-Wl,--gc-sections', '-Wl,-z,max-page-size=16384', '-Wl,--no-undefined', '-u', 'ANativeActivity_onCreate') +
        $objects[$abi] + @('-landroid', '-llog', '-lEGL', '-lGLESv3', '-ldl', '-lm', '-o', "$stage/lib/$abi/libh-hour.so"))
}
Copy-Item -Recurse "$root/data" "$stage/assets/data"
$files = Get-ChildItem -Recurse -File "$stage/assets/data" | Sort-Object FullName
$mark = ($files | ForEach-Object { (Get-FileHash $_.FullName -Algorithm SHA256).Hash }) -join ''
$mark = [BitConverter]::ToString([Security.Cryptography.SHA256]::Create().ComputeHash([Text.Encoding]::ASCII.GetBytes($mark))) -replace '-'
$names = $files | ForEach-Object { $_.FullName.Substring("$stage/assets/".Length).Replace('\', '/') }
[IO.File]::WriteAllText("$stage/assets/files.txt", (@($mark) + $names -join "`n") + "`n")

$env:JAVA_HOME = $Java
Run 'compiling Java' "$Java/bin/javac$exe" @('-nowarn', '-Xlint:none', '--release', '11', '-classpath', $jar, '-d', "$stage/classes", "$root/android/java/io/github/moathkleap/hhour/GameActivity.java")
Run 'converting Java' "$tools/d8$bat" (@('--release', '--min-api', '26', '--lib', $jar, '--output', $stage) + (Get-ChildItem -Recurse "$stage/classes/*.class").FullName)
Run 'compiling resources' "$tools/aapt2$exe" @('compile', '--dir', "$root/android/res", '-o', "$stage/res.zip")
$link = @('link', '-I', $jar, '--manifest', "$root/android/AndroidManifest.xml", '-o', "$stage/plain.apk", "$stage/res.zip")
if ($Test) { $link += '--debug-mode' }
Run 'packing' "$tools/aapt2$exe" $link
Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
$apk = [IO.Compression.ZipFile]::Open("$stage/plain.apk", 'Update')
$null = [IO.Compression.ZipFileExtensions]::CreateEntryFromFile($apk, "$stage/classes.dex", 'classes.dex')
foreach ($abi in $machines.Keys) { $null = [IO.Compression.ZipFileExtensions]::CreateEntryFromFile($apk, "$stage/lib/$abi/libh-hour.so", "lib/$abi/libh-hour.so") }
foreach ($name in @('files.txt') + $names) { $null = [IO.Compression.ZipFileExtensions]::CreateEntryFromFile($apk, "$stage/assets/$name", "assets/$name") }  # aapt2 would keep Windows' backslashes in the names
$apk.Dispose()
Run 'aligning' "$tools/zipalign$exe" @('-f', '-P', '16', '4', "$stage/plain.apk", "$stage/aligned.apk")
if (-not $Out) { $Out = "$root/dist/H-Hour-android$(if ($Test) { '-test' }).apk" }
if (-not (Test-Path $Key)) {
    New-Item -ItemType Directory -Force (Split-Path $Key) | Out-Null
    Run 'making a test key' "$Java/bin/keytool$exe" @('-genkeypair', '-keystore', $Key, '-storepass', 'android', '-keypass', 'android', '-alias', 'androiddebugkey', '-dname', 'CN=Android Debug,O=Android,C=US', '-keyalg', 'RSA', '-keysize', '2048', '-validity', '10000')
}
Run 'signing' "$tools/apksigner$bat" @('sign', '--ks', $Key, '--ks-pass', 'pass:android', '--ks-key-alias', 'androiddebugkey', '--out', $Out, "$stage/aligned.apk")
Remove-Item "$Out.idsig" -ErrorAction SilentlyContinue
Remove-Item -Recurse -Force -LiteralPath $stage
"built $Out ($([math]::Round((Get-Item $Out).Length / 1MB, 1)) MB)"
