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
VIAddVersionKey CompanyName "Alexis Pojomovsky"
VIAddVersionKey LegalCopyright "Copyright (c) 2026 Alexis Pojomovsky. MIT licence."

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

LangString WELCOME ${LANG_ENGLISH} "This wizard will install Mandu'a, an app for your notes and tasks.$\r$\n$\r$\nIt will be installed for your user account only, so administrator rights are not needed.$\r$\n$\r$\nClick Install to begin."
LangString WELCOME ${LANG_SPANISHINTERNATIONAL} "Este asistente instalará Mandu'a, una aplicación para tomar notas y organizar tus tareas.$\r$\n$\r$\nSe instalará solo para tu usuario, por lo que no se necesitan permisos de administrador.$\r$\n$\r$\nHaz clic en Instalar para comenzar."
LangString REMOVING ${LANG_ENGLISH} "Mandu'a will be uninstalled from this computer. Your notes and settings will be kept."
LangString REMOVING ${LANG_SPANISHINTERNATIONAL} "Se desinstalará Mandu'a de esta computadora. Tus notas y tu configuración se conservarán."
LangString OPEN ${LANG_ENGLISH} "Mandu'a is running, maybe with its window closed. Choose Quit in its menu, or in that of its icon beside the clock, and click Retry to continue."
LangString OPEN ${LANG_SPANISHINTERNATIONAL} "Mandu'a está en ejecución, quizás con la ventana cerrada. Elige Salir en su menú, o en el de su ícono junto al reloj, y haz clic en Reintentar para continuar."
LangString TOO_OLD ${LANG_ENGLISH} "Mandu'a requires Windows 10 or later."
LangString TOO_OLD ${LANG_SPANISHINTERNATIONAL} "Mandu'a requiere Windows 10 o una versión posterior."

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
  RMDir /r "$INSTDIR\server"
  RMDir /r "$INSTDIR\licences"
  new:
  File /r "${PROGRAM}\*.*"
  WriteUninstaller "$INSTDIR\uninstall.exe"
  CreateShortcut "$SMPROGRAMS\Mandu'a.lnk" "$INSTDIR\mandua-gui.exe"
  WriteRegStr HKCU "${KEY}" DisplayName "Mandu'a"
  WriteRegStr HKCU "${KEY}" DisplayVersion "${VERSION}"
  WriteRegStr HKCU "${KEY}" DisplayIcon "$INSTDIR\mandua-gui.exe"
  WriteRegStr HKCU "${KEY}" Publisher "Alexis Pojomovsky"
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
  Delete "$INSTDIR\mandua-answer.exe"
  Delete "$INSTDIR\merman_ffi.dll"
  RMDir /r "$INSTDIR\server"
  Delete "$INSTDIR\mandua_reach.dll"
  Delete "$INSTDIR\mandua.png"
  RMDir /r "$INSTDIR\fonts"
  RMDir /r "$INSTDIR\licences"
  Delete "$INSTDIR\uninstall.exe"
  RMDir "$INSTDIR"
  Delete "$SMPROGRAMS\Mandu'a.lnk"
  DeleteRegKey HKCU "${KEY}"
  DeleteRegKey HKCU "Software\Classes\AppUserModelId\apojomovsky.Mandua"
  DeleteRegValue HKCU "Software\Microsoft\Windows\CurrentVersion\Run" "Mandua"
  DeleteRegValue HKCU "Software\Microsoft\Windows\CurrentVersion\Explorer\StartupApproved\Run" "Mandua"
SectionEnd
