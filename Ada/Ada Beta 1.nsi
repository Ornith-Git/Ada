!define APP_NAME "Ada Beta 1"
!define APP_EXE "Ada Beta 1.exe"
!define INSTALL_DIR "$LOCALAPPDATA\Programs\${APP_NAME}"

Name "${APP_NAME}"
Caption "Ada Setup Beta 1"
OutFile "Ada Setup Beta 1.exe"
InstallDir "${INSTALL_DIR}"
InstallDirRegKey HKCU "Software\AdaBeta1" "InstallDir"
RequestExecutionLevel user
SetCompressor /SOLID lzma
Icon "ada.ico"
UninstallIcon "ada.ico"

!include "MUI2.nsh"
!define MUI_ICON "ada.ico"
!define MUI_UNICON "ada.ico"
!define MUI_ABORTWARNING

LicenseData "LICENSE"
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_LICENSE "LICENSE"
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH

!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES

!insertmacro MUI_LANGUAGE "Russian"

Section "Установка" SecMain
  SetOutPath "$INSTDIR"
  File "${APP_EXE}"
  File "ada.ico"
  File "LICENSE"
  File "NOTICE"

  WriteRegStr HKCU "Software\AdaBeta1" "InstallDir" "$INSTDIR"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\AdaBeta1" "DisplayName" "${APP_NAME}"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\AdaBeta1" "UninstallString" '"$INSTDIR\uninstall.exe"'
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\AdaBeta1" "DisplayIcon" '"$INSTDIR\${APP_EXE}"'
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\AdaBeta1" "DisplayVersion" "Beta 1"
  WriteRegDWORD HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\AdaBeta1" "EstimatedSize" 1024
  WriteUninstaller "$INSTDIR\uninstall.exe"

  CreateDirectory "$SMPROGRAMS\${APP_NAME}"
  CreateShortcut "$SMPROGRAMS\${APP_NAME}\${APP_NAME}.lnk" "$INSTDIR\${APP_EXE}" "" "$INSTDIR\ada.ico"
  CreateShortcut "$DESKTOP\${APP_NAME}.lnk" "$INSTDIR\${APP_EXE}" "" "$INSTDIR\ada.ico"

  WriteRegStr HKCU "Software\Classes\.ada" "" "AdaSourceFile"
  WriteRegStr HKCU "Software\Classes\AdaSourceFile" "" "Ada Source File"
  WriteRegStr HKCU "Software\Classes\AdaSourceFile\DefaultIcon" "" '"$INSTDIR\ada.ico",0'
  WriteRegStr HKCU "Software\Classes\AdaSourceFile\shell\open\command" "" '"$INSTDIR\${APP_EXE}" "%1"'
  System::Call 'shell32::SHChangeNotify(i 0x08000000, i 0, i 0, i 0)'
SectionEnd

Section "Uninstall"
  Delete "$INSTDIR\${APP_EXE}"
  Delete "$INSTDIR\ada.ico"
  Delete "$INSTDIR\LICENSE"
  Delete "$INSTDIR\NOTICE"
  Delete "$INSTDIR\uninstall.exe"
  RMDir "$INSTDIR"
  Delete "$SMPROGRAMS\${APP_NAME}\${APP_NAME}.lnk"
  RMDir "$SMPROGRAMS\${APP_NAME}"
  Delete "$DESKTOP\${APP_NAME}.lnk"
  DeleteRegKey HKCU "Software\Classes\.ada"
  DeleteRegKey HKCU "Software\Classes\AdaSourceFile"
  DeleteRegKey HKCU "Software\AdaBeta1"
  DeleteRegKey HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\AdaBeta1"
  System::Call 'shell32::SHChangeNotify(i 0x08000000, i 0, i 0, i 0)'
SectionEnd
