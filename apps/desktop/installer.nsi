; Installs the app on Windows, for whoever runs it and without an administrator. Made by
; scripts/windows.sh, which says where everything is; see specs/0042-windows.md.
Target amd64-unicode
SetCompressor /SOLID lzma
RequestExecutionLevel user
ManifestDPIAware true

!include MUI2.nsh
!include LogicLib.nsh
!include WinVer.nsh

!define KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\Mandua"

Name "Mandu'a"
OutFile "${OUTPUT}"
InstallDir "$LOCALAPPDATA\Programs\Mandua"
VIProductVersion "${VERSION}.0"
VIAddVersionKey ProductName "Mandu'a"
VIAddVersionKey FileDescription "Mandu'a"
VIAddVersionKey FileVersion "${VERSION}"
VIAddVersionKey ProductVersion "${VERSION}"
VIAddVersionKey LegalCopyright "MIT"

!define MUI_ICON "${ICON}"
!define MUI_UNICON "${ICON}"
!define MUI_WELCOMEFINISHPAGE_BITMAP "${SIDE}"
!define MUI_UNWELCOMEFINISHPAGE_BITMAP "${SIDE}"
!define MUI_ABORTWARNING
!define MUI_FINISHPAGE_RUN "$INSTDIR\mandua-gui.exe"

!define MUI_WELCOMEPAGE_TEXT "$(WELCOME)"
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!define MUI_UNCONFIRMPAGE_TEXT_TOP "$(REMOVING)"
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES

!insertmacro MUI_LANGUAGE "English"
!insertmacro MUI_LANGUAGE "SpanishInternational"

LangString WELCOME ${LANG_ENGLISH} "Your notes and tasks, in ordinary files on this computer.$\r$\n$\r$\nMandu'a is installed only for you, and needs no administrator."
LangString WELCOME ${LANG_SPANISHINTERNATIONAL} "Tus notas y tareas, en archivos comunes de esta computadora.$\r$\n$\r$\nMandu'a se instala solo para ti y no necesita un administrador."
LangString REMOVING ${LANG_ENGLISH} "Mandu'a will be removed from this computer. Your notes and settings stay where they are."
LangString REMOVING ${LANG_SPANISHINTERNATIONAL} "Mandu'a se quitará de esta computadora. Tus notas y tu configuración se quedan donde están."
LangString OPEN ${LANG_ENGLISH} "Mandu'a is open. Close it to go on."
LangString OPEN ${LANG_SPANISHINTERNATIONAL} "Mandu'a está abierto. Ciérralo para continuar."
LangString TOO_OLD ${LANG_ENGLISH} "Mandu'a needs Windows 10 or later."
LangString TOO_OLD ${LANG_SPANISHINTERNATIONAL} "Mandu'a necesita Windows 10 o posterior."

; Windows does not let anybody write to a program that is running.
!macro WAIT_UNTIL_CLOSED PREFIX
Function ${PREFIX}WaitUntilClosed
  again:
  IfFileExists "$INSTDIR\mandua-gui.exe" 0 closed
  ClearErrors
  FileOpen $0 "$INSTDIR\mandua-gui.exe" a
  IfErrors 0 free
  MessageBox MB_RETRYCANCEL|MB_ICONEXCLAMATION "$(OPEN)" /SD IDCANCEL IDRETRY again
  SetErrorLevel 2
  Quit
  free:
  FileClose $0
  closed:
FunctionEnd
!macroend
!insertmacro WAIT_UNTIL_CLOSED ""
!insertmacro WAIT_UNTIL_CLOSED "un."

Function .onInit
  ${IfNot} ${AtLeastWin10}
    MessageBox MB_ICONSTOP "$(TOO_OLD)" /SD IDOK
    Abort
  ${EndIf}
FunctionEnd

Section
  Call WaitUntilClosed
  SetOutPath "$INSTDIR"
  ; What an older version had and this one has not. Only where there is one.
  IfFileExists "$INSTDIR\mandua-gui.exe" 0 new
  RMDir /r "$INSTDIR\fonts"
  RMDir /r "$INSTDIR\licences"
  new:
  File /r "${PROGRAM}\*.*"
  WriteUninstaller "$INSTDIR\uninstall.exe"
  CreateShortcut "$SMPROGRAMS\Mandu'a.lnk" "$INSTDIR\mandua-gui.exe"
  WriteRegStr HKCU "${KEY}" DisplayName "Mandu'a"
  WriteRegStr HKCU "${KEY}" DisplayVersion "${VERSION}"
  WriteRegStr HKCU "${KEY}" DisplayIcon "$INSTDIR\mandua-gui.exe"
  WriteRegStr HKCU "${KEY}" Publisher "Mandu'a"
  WriteRegStr HKCU "${KEY}" URLInfoAbout "https://github.com/apojomovsky/mandua"
  WriteRegStr HKCU "${KEY}" InstallLocation "$INSTDIR"
  WriteRegStr HKCU "${KEY}" UninstallString '"$INSTDIR\uninstall.exe"'
  WriteRegStr HKCU "${KEY}" QuietUninstallString '"$INSTDIR\uninstall.exe" /S'
  WriteRegDWORD HKCU "${KEY}" NoModify 1
  WriteRegDWORD HKCU "${KEY}" NoRepair 1
  SectionGetSize 0 $0
  WriteRegDWORD HKCU "${KEY}" EstimatedSize $0
SectionEnd

; Only what was installed: the folder may have something else, and notes are never there.
Section un.
  Call un.WaitUntilClosed
  Delete "$INSTDIR\mandua-gui.exe"
  Delete "$INSTDIR\merman_ffi.dll"
  RMDir /r "$INSTDIR\fonts"
  RMDir /r "$INSTDIR\licences"
  Delete "$INSTDIR\uninstall.exe"
  RMDir "$INSTDIR"
  Delete "$SMPROGRAMS\Mandu'a.lnk"
  DeleteRegKey HKCU "${KEY}"
SectionEnd
