@echo off
rc /nologo /fo build\icon.res native\icon.rc || exit /b 1
set "FLAGS=/nologo /std:c++17 /EHsc /MT /O1 /Gy /utf-8 /DUNICODE /D_UNICODE /D_WIN32_WINNT=0x0A00 /D_CRT_SECURE_NO_WARNINGS"
cl %FLAGS% native\guard.cpp build\icon.res /Fobuild\guard.obj /Febuild\app\Guard.exe /link /SUBSYSTEM:WINDOWS /OPT:REF /OPT:ICF wlanapi.lib shell32.lib comdlg32.lib advapi32.lib user32.lib ole32.lib oleaut32.lib taskschd.lib uuid.lib || exit /b 1
cl %FLAGS% native\recovery.cpp build\icon.res /Fobuild\recovery.obj /Febuild\app\Recovery.exe /link /SUBSYSTEM:WINDOWS /OPT:REF /OPT:ICF user32.lib || exit /b 1
exit /b 0
