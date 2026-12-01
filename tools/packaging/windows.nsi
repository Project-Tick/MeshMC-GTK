Unicode true
!include "MUI2.nsh"

Name "MeshMC"
OutFile "MeshMC-Setup.exe"
InstallDir "$LOCALAPPDATA\Programs\MeshMC"
InstallDirRegKey HKCU "Software\MeshMC" "InstallDir"
RequestExecutionLevel user
SetCompressor /SOLID lzma

!define MUI_ICON "payload\MeshMC.ico"
!define MUI_UNICON "payload\MeshMC.ico"
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"
!insertmacro MUI_LANGUAGE "Turkish"

Section "MeshMC"
  SetOutPath "$INSTDIR\app"
  File /r "payload\*"
  CreateShortcut "$SMPROGRAMS\MeshMC.lnk" "$INSTDIR\app\bin\meshmc.exe" "" "$INSTDIR\app\MeshMC.ico"
  WriteUninstaller "$INSTDIR\uninstall.exe"
  WriteRegStr HKCU "Software\MeshMC" "InstallDir" "$INSTDIR"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\MeshMC" "DisplayName" "MeshMC"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\MeshMC" "DisplayVersion" "@VERSION@"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\MeshMC" "Publisher" "Project Tick"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\MeshMC" "UninstallString" '"$INSTDIR\uninstall.exe"'
SectionEnd

Section "Uninstall"
  Delete "$SMPROGRAMS\MeshMC.lnk"
  RMDir /r "$INSTDIR\app"
  Delete "$INSTDIR\uninstall.exe"
  RMDir "$INSTDIR"
  DeleteRegKey HKCU "Software\MeshMC"
  DeleteRegKey HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\MeshMC"
SectionEnd
