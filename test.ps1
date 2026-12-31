<#
Runs the automatic tests. Independent parts run side by side.

  .\test.ps1            core rules, then the interface scripts
  .\test.ps1 -Core      core rules only
  .\test.ps1 -Ui        interface scripts only (the game runs in a hidden window)
#>
param([switch]$Core, [switch]$Ui, [string]$Shots = "$env:TEMP\gc-shots", [string]$Size = '1600x900', [int]$Parallel = 5)
$root = $PSScriptRoot
if (-not $Core -and -not $Ui) { $Core = $Ui = $true }
New-Item -ItemType Directory -Force $Shots | Out-Null
$script:bad = 0

# Starts every job, at most $Parallel at a time, and returns them with their exit codes.
function Invoke-Parts($jobs, $exe) {
    $open = @()
    foreach ($j in $jobs) {
        while (@($open | Where-Object { -not $_.process.HasExited }).Count -ge $Parallel) { Start-Sleep -Milliseconds 40 }
        $log = "$Shots\$($j.name).log"
        $p = Start-Process $exe -ArgumentList $j.arguments -NoNewWindow -PassThru -RedirectStandardOutput $log -RedirectStandardError "$log.err"
        $null = $p.Handle   # keeps ExitCode readable after the process ends
        $open += @{ name = $j.name; process = $p; log = $log }
    }
    foreach ($o in $open) {
        if (-not $o.process.WaitForExit(180000)) { $o.process.Kill(); $o.process.WaitForExit(); 'TIMED OUT' | Add-Content $o.log }
        $text = @(Get-Content -Encoding UTF8 $o.log)
        $o.ok = $o.process.ExitCode -eq 0
        if (-not $o.ok) { $script:bad++; "FAILED $($o.name)"; $text | Select-String 'FAIL|SCRIPT|TIMED' | ForEach-Object { "    $_" } }
        $o.checks = @($text | Select-String '^ok').Count
    }
    $script:done = $open
}

if ($Core) {
    $names = [regex]::Matches((Get-Content -Raw "$root\tests\tests.cpp"), '\bT\(([a-z0-9]+_[a-z0-9_]+)\)') | ForEach-Object { $_.Groups[1].Value }
    if (-not $names) { throw 'no core tests found' }
    Invoke-Parts ($names | ForEach-Object { @{ name = $_; arguments = $_ } }) "$root\bin\gc_tests.exe"
    "core: $($names.Count) tests, $(@($done | Where-Object { -not $_.ok }).Count) failed"
}
if ($Ui) {
    $scripts = Get-ChildItem "$root\tests\ui\*.txt"
    if (-not $scripts) { throw 'no interface scripts found' }
    $jobs = foreach ($s in $scripts) {
        $copy = "$Shots\$($s.BaseName).script"
        (Get-Content -Raw $s.FullName).Replace('OUT/', "$Shots\".Replace('\', '/')) | Set-Content -Encoding ASCII $copy
        Remove-Item "$copy.saves\*.gcsave", "$copy.saves\settings.txt", "$copy.saves\campaign.txt", "$copy.saves\online.txt" -ErrorAction SilentlyContinue   # each run starts without saved battles
        @{ name = $s.BaseName; arguments = "--size $Size --script `"$copy`" $((Select-String '^# arguments: (.+)' $s.FullName).Matches.ForEach({ $_.Groups[1].Value }))"; timed = [bool](Select-String -Quiet '^expect ms' $s.FullName) }
    }
    # every running game needs up to 900 MB, so a PC that is short of memory runs fewer of them at once
    # Restricted Windows sessions can deny CIM queries. Keep the serial fallback.
    try { $memory = Get-CimInstance Win32_OperatingSystem -ErrorAction Stop }
    catch { $memory = $null }
    $free = if ($memory) { $memory.FreeVirtualMemory / 1KB } else { 900 }
    $Parallel = [math]::Max(1, [math]::Min($Parallel, [math]::Floor($free / 900)))
    Invoke-Parts @($jobs | Where-Object { -not $_.timed }) "$root\bin\H-Hour.exe"
    $all = $done
    # Games side by side share one graphics card, so a script that checks the drawing speed runs on its own.
    $Parallel = 1
    Invoke-Parts @($jobs | Where-Object { $_.timed }) "$root\bin\H-Hour.exe"
    $done = $all + $done
    "interface: $($scripts.Count) scripts, $(($done | ForEach-Object { $_.checks } | Measure-Object -Sum).Sum) checks passed, $(@($done | Where-Object { -not $_.ok }).Count) scripts failed. Screenshots: $Shots"
}
exit $(if ($script:bad) { 1 } else { 0 })
