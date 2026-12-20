@echo off
setlocal EnableExtensions
set "SDK="
cd /d "%~dp0.."
where cl.exe >nul 2>nul || (echo Open x64 Native Tools Command Prompt for VS 2022. & exit /b 2)
where rc.exe >nul 2>nul || (echo Windows SDK is required. & exit /b 2)
where flutter.bat >nul 2>nul || (echo Add Flutter 3.50.3 bin to PATH. & exit /b 2)
for /f "delims=" %%F in ('where flutter.bat') do if not defined SDK set "SDK=%%~dpF.."
set "ENGINE=%SDK%\bin\cache\artifacts\engine"
set "WIN=%ENGINE%\windows-x64-release"
call flutter --version || exit /b 1
if "%STAYON_OFFLINE%"=="1" (
 call flutter pub get --offline --enforce-lockfile || exit /b 1
) else (
 call flutter precache --windows || exit /b 1
 call flutter pub get --enforce-lockfile || exit /b 1
)
call flutter build bundle --release --target-platform windows-x64 --no-pub || exit /b 1
if not exist "%WIN%\gen_snapshot.exe" (echo Missing release gen_snapshot in %WIN%. & exit /b 1)
if not exist build\app\data mkdir build\app\data
if not exist dist mkdir dist
set "DILL="
powershell.exe -NoProfile -Command "$d=Get-ChildItem .dart_tool\flutter_build -Recurse -Filter app.dill | Sort-Object LastWriteTime -Descending | Select-Object -First 1; if(!$d){exit 1}; Copy-Item -LiteralPath $d.FullName build\main.dill -Force" || exit /b 1
set "DILL=build\main.dill"
if not exist "%DILL%" (echo No app.dill found. & exit /b 1)
"%WIN%\gen_snapshot.exe" --deterministic --snapshot_kind=app-aot-elf --elf=build\app\data\app.so --strip "%DILL%" || exit /b 1
xcopy build\flutter_assets build\app\data\flutter_assets\ /E /I /Y >nul || exit /b 1
copy /Y "%WIN%\flutter_windows.dll" build\app\ || exit /b 1
copy /Y "%WIN%\LICENSE.windows_flutter.md" build\app\ || exit /b 1
copy /Y "%SDK%\bin\cache\pkg\sky_engine\LICENSE" build\app\LICENSE.flutter.txt || exit /b 1
copy /Y "..\LICENSE" build\app\LICENSE.StayOn.txt || exit /b 1
copy /Y "%ENGINE%\windows-x64\icudtl.dat" build\app\data\ || exit /b 1
call tools\native.cmd || exit /b 1
cl %FLAGS% /I"%WIN%" native\ui.cpp build\icon.res /Fobuild\ui.obj /Febuild\app\StayOn.exe /link /SUBSYSTEM:WINDOWS "%WIN%\flutter_windows.dll.lib" ole32.lib user32.lib shell32.lib || exit /b 1
echo Portable app ready: build\app\StayOn.exe
if /I "%1"=="portable" exit /b 0
set "PATH=%PATH%;%ProgramFiles(x86)%\NSIS;%ProgramFiles%\NSIS"
where makensis.exe >nul 2>nul || (echo NSIS 3 required for installer. & exit /b 2)
makensis.exe /INPUTCHARSET UTF8 tools\setup.nsi || exit /b 1
echo Installer ready in dist.
