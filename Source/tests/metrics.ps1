param([int] $Samples=30,[int] $Interval=2,[int] $Warmup=0)
if ($Warmup) { Start-Sleep -Seconds $Warmup }
for ($i=0; $i -lt $Samples; $i++) {
    $pair = @(Get-Process Guard,Recovery -ErrorAction SilentlyContinue | Where-Object {
        $_.Path -and (Split-Path $_.Path) -eq (Resolve-Path "$PSScriptRoot\..\build\app").Path
    })
    if ($pair.Count -eq 2) {
        $perf = @(Get-CimInstance Win32_PerfRawData_PerfProc_Process -Filter "Name like 'Guard%' or Name like 'Recovery%'" |
            Where-Object { $_.IDProcess -in $pair.Id })
        if ($perf.Count -eq 2) {
            [pscustomobject]@{
                Timestamp = (Get-Date).ToString('s')
                WorkingSetPrivate = ($perf | Measure-Object WorkingSetPrivate -Sum).Sum
                PrivateBytes = ($pair | Measure-Object PrivateMemorySize64 -Sum).Sum
                CpuSeconds = ($pair | Measure-Object CPU -Sum).Sum
                Handles = ($pair | Measure-Object Handles -Sum).Sum
                Threads = ($pair.Threads | Measure-Object).Count
                UI = @(Get-Process StayOn -ErrorAction SilentlyContinue).Count
            }
        }
    }
    if ($i+1 -lt $Samples) { Start-Sleep -Seconds $Interval }
}
