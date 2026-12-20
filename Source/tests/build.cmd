@echo off
setlocal
if not exist build\tests mkdir build\tests
cl /nologo /O1 /MT /DSTAYON_LONG_TEST tests\sample.cpp /Fobuild\tests\long.obj /Febuild\tests\LongSample.exe /link /SUBSYSTEM:WINDOWS || exit /b 1
set "OPT=/nologo /utf-8 /EHsc /std:c++17 /O1 /MT /DUNICODE /D_UNICODE /D_CRT_SECURE_NO_WARNINGS"
for %%I in (retry network radio) do (
 cl %OPT% tests\%%I.cpp /Fobuild\tests\%%I.obj /Febuild\tests\%%I.exe || exit /b 1
 build\tests\%%I.exe || exit /b 1
 echo %%I passed
)
cl %OPT% tests\sample.cpp /Fobuild\tests\sample.obj /Febuild\tests\GuardSample.exe /link /SUBSYSTEM:WINDOWS || exit /b 1
cl %OPT% tests\exit_code.cpp /Fobuild\tests\exit_code.obj /Febuild\tests\Guard.exe /link /SUBSYSTEM:WINDOWS || exit /b 1

cl %OPT% tests\probe.cpp /Fobuild\tests\probe.obj /Febuild\tests\probe.exe /link /SUBSYSTEM:CONSOLE wlanapi.lib shell32.lib comdlg32.lib advapi32.lib user32.lib ole32.lib oleaut32.lib taskschd.lib uuid.lib || exit /b 1
