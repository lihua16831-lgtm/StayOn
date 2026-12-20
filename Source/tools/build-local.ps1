param([switch]$Portable, [switch]$Offline)
$ErrorActionPreference = 'Stop'
$base = (Resolve-Path "$PSScriptRoot\..\..").Path
$drive = 90..70 | ForEach-Object { [char]$_ } | Where-Object {
    !(Get-PSDrive -Name "$_" -ErrorAction SilentlyContinue)
} | Select-Object -First 1
if (!$drive) { throw 'No free drive for ASCII build path' }
$letter = "$drive" + ':'
$original = $env:PATH
$oldOffline = $env:STAYON_OFFLINE
$vs = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (!$vs) {throw 'Missing MSVC x64'}
subst.exe $letter $base
if ($LASTEXITCODE) {throw 'subst failed'}
Push-Location "$letter\Source"
try {
    $env:PATH = "$letter\flutter\bin;$letter\nsis-3.13;$original"
    if ($Offline) {$env:STAYON_OFFLINE='1'}
    $mode = if ($Portable) {'portable'} else {'full'}
    cmd.exe /d /c "call ""$vs\VC\Auxiliary\Build\vcvars64.bat"" && call tools\build-windows.cmd $mode"
    if ($LASTEXITCODE) {throw "Build failed ($LASTEXITCODE)"}
} finally {
    Pop-Location
    subst.exe $letter /D
    # Restore package paths for editors after the temporary drive is removed.
    if (Test-Path "$base\flutter\bin\flutter.bat") {
        Push-Location "$base\Source"
        try {
            & "$base\flutter\bin\flutter.bat" pub get --offline --enforce-lockfile
        } finally { Pop-Location }
    }
    $env:PATH = $original
    $env:STAYON_OFFLINE = $oldOffline
}
