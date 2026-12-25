# Run only on a clean test account. Never replace an existing installation.
$ErrorActionPreference='Stop'
$src=(Resolve-Path "$PSScriptRoot\..").Path
$inst="$env:LOCALAPPDATA\Programs\StayOn"
$lnk=Join-Path ([Environment]::GetFolderPath('Desktop')) 'StayOn.lnk'
$menu=Join-Path ([Environment]::GetFolderPath('Programs')) 'StayOn.lnk'
$key='HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\StayOn'
$task='StayOn-'+[Security.Principal.WindowsIdentity]::GetCurrent().User.Value
if (Get-Process Guard,Recovery,StayOn -ErrorAction SilentlyContinue) {throw 'StayOn in use'}
foreach ($path in @($inst,$lnk,$menu,$key,"$env:LOCALAPPDATA\StayOnData\settings.txt")) {
    if (Test-Path -LiteralPath $path) {throw 'Existing installation or configuration'}
}
$scheduler=New-Object -ComObject Schedule.Service
$scheduler.Connect()
if ($scheduler.GetFolder('\').GetTasks(1) | Where-Object Name -eq $task) {throw 'Existing task'}
function Invoke-StayOnTest([string]$exe,[string[]]$params) {
    $p=Start-Process -FilePath $exe -ArgumentList $params -WindowStyle Hidden -PassThru
    if (!$p.WaitForExit(60000)) {throw 'timeout'}
    "$(Split-Path $exe -Leaf) returned $($p.ExitCode)"
    if ($p.ExitCode) {throw 'nonzero exit'}
}
Invoke-StayOnTest "$src\build\app\StayOn.exe" '--smoke-test'
Invoke-StayOnTest "$src\dist\StayOn-0.1.6-Setup-x64.exe" '/S'
try {
    if (!(Test-Path $lnk) -or !(Test-Path $menu) -or (Get-ItemProperty $key).DisplayVersion -ne '0.1.6') {throw 'registration'}
    $count=0
    foreach ($file in Get-ChildItem "$src\build\app" -File -Recurse -Force) {
        $target=$inst+$file.FullName.Substring("$src\build\app".Length)
        if ((Get-FileHash -LiteralPath $file.FullName).Hash -ne (Get-FileHash -LiteralPath $target).Hash) {throw "Mismatch $($file.Name)"}
        $count++
    }
    "$count files verified; desktop, start menu and version OK"
    Invoke-StayOnTest "$inst\StayOn.exe" '--smoke-test'
} finally {
    Invoke-StayOnTest "$inst\Uninstall.exe" '/S'
    for ($i=0; $i -lt 40 -and (Test-Path $inst); $i++) {Start-Sleep -Milliseconds 500}
    foreach ($path in @($inst,$lnk,$menu,$key)) {
        if (Test-Path -LiteralPath $path) {throw "Uninstall residue $path"}
    }
    'Uninstall verified'
}
