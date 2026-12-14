; Installeur NookUI (NSIS) — sans droits administrateur, dans %LOCALAPPDATA%\Programs\NookUI
Unicode true
!include "MUI2.nsh"
!ifndef VERSION
  !define VERSION "v69"
!endif
!ifndef SRC
  !define SRC "NookUI"
!endif
Name "NookUI"
OutFile "NookUI-Setup.exe"
InstallDir "$LOCALAPPDATA\Programs\NookUI"
RequestExecutionLevel user
SetCompressor /SOLID lzma
!define MUI_ICON "${SRC}\assets\app.ico"
!define MUI_UNICON "${SRC}\assets\app.ico"
!define MUI_FINISHPAGE_RUN "$INSTDIR\NookUI.exe"
!define UNINST_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\NookUI"

!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"
!insertmacro MUI_LANGUAGE "French"

Section "NookUI"
  ; Ferme NookUI s'il tourne (mise à jour)
  nsExec::Exec 'taskkill /IM NookUI.exe /F'
  Sleep 800
  SetOutPath "$INSTDIR"
  File /r "${SRC}\*.*"
  WriteUninstaller "$INSTDIR\Uninstall.exe"
  CreateShortcut "$SMPROGRAMS\NookUI.lnk" "$INSTDIR\NookUI.exe"
  CreateShortcut "$DESKTOP\NookUI.lnk" "$INSTDIR\NookUI.exe"
  ; Démarrage avec Windows
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Run" "NookUI" '"$INSTDIR\NookUI.exe"'
  ; Ajouter / supprimer des programmes
  WriteRegStr HKCU "${UNINST_KEY}" "DisplayName" "NookUI"
  WriteRegStr HKCU "${UNINST_KEY}" "DisplayVersion" "${VERSION}"
  WriteRegStr HKCU "${UNINST_KEY}" "Publisher" "vicaud"
  WriteRegStr HKCU "${UNINST_KEY}" "DisplayIcon" "$INSTDIR\NookUI.exe"
  WriteRegStr HKCU "${UNINST_KEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKCU "${UNINST_KEY}" "URLInfoAbout" "https://github.com/vicaud/NookUI"
  WriteRegStr HKCU "${UNINST_KEY}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
  WriteRegDWORD HKCU "${UNINST_KEY}" "NoModify" 1
  WriteRegDWORD HKCU "${UNINST_KEY}" "NoRepair" 1
SectionEnd

Section "Uninstall"
  nsExec::Exec 'taskkill /IM NookUI.exe /F'
  Sleep 800
  Delete "$SMPROGRAMS\NookUI.lnk"
  Delete "$DESKTOP\NookUI.lnk"
  DeleteRegValue HKCU "Software\Microsoft\Windows\CurrentVersion\Run" "NookUI"
  DeleteRegKey HKCU "${UNINST_KEY}"
  RMDir /r "$INSTDIR"
SectionEnd
