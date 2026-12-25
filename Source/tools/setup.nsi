Unicode true
!include "MUI2.nsh"
!include "x64.nsh"
Name "StayOn 0.1.6"
OutFile "..\dist\StayOn-0.1.6-Setup-x64.exe"
InstallDir "$LOCALAPPDATA\Programs\StayOn"
RequestExecutionLevel user
SetCompressor /SOLID lzma
!define MUI_ICON "..\assets\guard.ico"
!define MUI_UNICON "..\assets\guard.ico"
!define MUI_FINISHPAGE_RUN "$INSTDIR\StayOn.exe"
!define MUI_FINISHPAGE_RUN_TEXT "打开 StayOn 并设置 Wi-Fi"
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "SimpChinese"
!define REG "Software\Microsoft\Windows\CurrentVersion\Uninstall\StayOn"
Function .onInit
  ${IfNot} ${RunningX64}
    MessageBox MB_OK|MB_ICONSTOP "需要 Windows 10 或 11 的 64 位系统。"
    Abort
  ${EndIf}
  FindWindow $0 "StayOn.Agent.v1"
  FindWindow $1 "StayOn.Settings.v1"
  StrCmp $0 0 0 running
  StrCmp $1 0 done
 running:
  MessageBox MB_OK|MB_ICONINFORMATION "请先关闭设置窗口，在托盘右键选择退出守护，再安装。"
  Abort
 done:
FunctionEnd
Section
 SetOutPath "$INSTDIR"
 File /r "..\build\app\*"
 WriteUninstaller "$INSTDIR\Uninstall.exe"
 CreateShortcut "$DESKTOP\StayOn.lnk" "$INSTDIR\StayOn.exe"
 CreateShortcut "$SMPROGRAMS\StayOn.lnk" "$INSTDIR\StayOn.exe"
 WriteRegStr HKCU "${REG}" "DisplayName" "StayOn"
 WriteRegStr HKCU "${REG}" "DisplayVersion" "0.1.6"
 WriteRegStr HKCU "${REG}" "DisplayIcon" "$INSTDIR\StayOn.exe"
 WriteRegStr HKCU "${REG}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
SectionEnd
Section "Uninstall"
 ExecWait '"$INSTDIR\Guard.exe" remove' $0
 StrCmp $0 0 cleanup
 MessageBox MB_OK|MB_ICONSTOP "未能确认删除登录任务。请检查任务计划程序权限后重新卸载。" /SD IDOK
 SetErrorLevel 3
 Abort
 cleanup:
 Delete "$DESKTOP\StayOn.lnk"
 Delete "$SMPROGRAMS\StayOn.lnk"
 DeleteRegKey HKCU "${REG}"
 Delete "$INSTDIR\StayOn.exe"
 Delete "$INSTDIR\Guard.exe"
 Delete "$INSTDIR\Recovery.exe"
 Delete "$INSTDIR\flutter_windows.dll"
 Delete "$INSTDIR\LICENSE.windows_flutter.md"
 Delete "$INSTDIR\LICENSE.flutter.txt"
 Delete "$INSTDIR\LICENSE.StayOn.txt"
 Delete "$INSTDIR\Uninstall.exe"
 Delete "$INSTDIR\data\app.so"
 Delete "$INSTDIR\data\icudtl.dat"
 RMDir /r "$INSTDIR\data\flutter_assets"
 RMDir "$INSTDIR\data"
 RMDir "$INSTDIR"
SectionEnd
