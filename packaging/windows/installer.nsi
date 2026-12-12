; markdow per-user installer (spec MKD-46, ADR-0005 §8): no administrator rights, installs to
; %LOCALAPPDATA%\Programs\markdow, adds a Start menu shortcut, an "Open with" entry for .md files and an
; uninstaller listed in Settings > Apps. Built on Linux by scripts/package-windows.sh.
Unicode true
Target amd64-unicode  ; markdow is x86-64 only; a 64-bit installer also runs in 64-bit-only Wine prefixes
!ifndef VERSION
  !error "pass -DVERSION=x.y.z"
!endif
!ifndef SRCDIR
  !error "pass -DSRCDIR=dir with markdow.exe"
!endif
!ifndef OUTFILE
  !error "pass -DOUTFILE=path"
!endif

!include "MUI2.nsh"
!include "FileFunc.nsh"
!include "LogicLib.nsh"

Name "markdow ${VERSION}"
OutFile "${OUTFILE}"
InstallDir "$LOCALAPPDATA\Programs\markdow"
InstallDirRegKey HKCU "Software\markdow" "InstallDir"
RequestExecutionLevel user
SetCompressor /SOLID lzma
ManifestDPIAware true
BrandingText "markdow ${VERSION}"
VIProductVersion "${VERSION}.0"
VIAddVersionKey /LANG=0 "ProductName" "markdow"
VIAddVersionKey /LANG=0 "ProductVersion" "${VERSION}"
VIAddVersionKey /LANG=0 "FileVersion" "${VERSION}"
VIAddVersionKey /LANG=0 "FileDescription" "markdow ${VERSION} 安装程序"
VIAddVersionKey /LANG=0 "LegalCopyright" "markdow"

!define UNINST_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\markdow"
!define MUI_ICON "${SRCDIR}\markdow.ico"
!define MUI_UNICON "${SRCDIR}\markdow.ico"
!define MUI_FINISHPAGE_RUN "$INSTDIR\markdow.exe"
!define MUI_FINISHPAGE_SHOWREADME "$INSTDIR\内测说明.txt"

!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "SimpChinese"

; markdow.exe holds this mutex while it runs (spec MKD-46 P9). Replacing or deleting a running program would
; leave the old binary behind; refuse instead. Silent runs exit with code 3 and change nothing.
!macro REFUSE_WHILE_RUNNING UN
Function ${UN}RefuseWhileRunning
  retry:
  System::Call 'kernel32::OpenMutexW(i 0x00100000, i 0, w "markdow.app.running") p .r0'
  ${If} $0 != 0
    System::Call 'kernel32::CloseHandle(p r0)'
    ${If} ${Silent}
      SetErrorLevel 3
      Quit
    ${EndIf}
    MessageBox MB_RETRYCANCEL|MB_ICONEXCLAMATION "markdow 正在运行。请先保存并关闭所有 markdow 窗口，然后点“重试”。" IDRETRY retry
    Quit
  ${EndIf}
FunctionEnd
!macroend
!insertmacro REFUSE_WHILE_RUNNING ""
!insertmacro REFUSE_WHILE_RUNNING "un."

Function .onInit
  Call RefuseWhileRunning
FunctionEnd

Function un.onInit
  Call un.RefuseWhileRunning
FunctionEnd

Section "markdow" SecMain
  SetShellVarContext current
  SetOutPath "$INSTDIR"
  File "${SRCDIR}\markdow.exe"
  File "${SRCDIR}\内测说明.txt"
  WriteUninstaller "$INSTDIR\uninstall.exe"
  CreateShortcut "$SMPROGRAMS\markdow.lnk" "$INSTDIR\markdow.exe"

  WriteRegStr HKCU "Software\markdow" "InstallDir" "$INSTDIR"
  ; "Open with" for Markdown files (spec P3), without taking over the default program.
  WriteRegStr HKCU "Software\Classes\markdow.md" "" "Markdown 文档"
  WriteRegStr HKCU "Software\Classes\markdow.md\DefaultIcon" "" '"$INSTDIR\markdow.exe",0'
  WriteRegStr HKCU "Software\Classes\markdow.md\shell\open\command" "" '"$INSTDIR\markdow.exe" "%1"'
  WriteRegStr HKCU "Software\Classes\Applications\markdow.exe\shell\open\command" "" '"$INSTDIR\markdow.exe" "%1"'
  WriteRegStr HKCU "Software\Classes\Applications\markdow.exe\SupportedTypes" ".md" ""
  WriteRegStr HKCU "Software\Classes\Applications\markdow.exe\SupportedTypes" ".markdown" ""
  WriteRegStr HKCU "Software\Classes\.md\OpenWithProgids" "markdow.md" ""
  WriteRegStr HKCU "Software\Classes\.markdown\OpenWithProgids" "markdow.md" ""
  System::Call 'shell32::SHChangeNotify(i 0x08000000, i 0, p 0, p 0)'  ; SHCNE_ASSOCCHANGED

  WriteRegStr HKCU "${UNINST_KEY}" "DisplayName" "markdow"
  WriteRegStr HKCU "${UNINST_KEY}" "DisplayVersion" "${VERSION}"
  WriteRegStr HKCU "${UNINST_KEY}" "Publisher" "markdow"
  WriteRegStr HKCU "${UNINST_KEY}" "DisplayIcon" "$INSTDIR\markdow.exe"
  WriteRegStr HKCU "${UNINST_KEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKCU "${UNINST_KEY}" "UninstallString" '"$INSTDIR\uninstall.exe"'
  WriteRegStr HKCU "${UNINST_KEY}" "QuietUninstallString" '"$INSTDIR\uninstall.exe" /S'
  WriteRegDWORD HKCU "${UNINST_KEY}" "NoModify" 1
  WriteRegDWORD HKCU "${UNINST_KEY}" "NoRepair" 1
  ${GetSize} "$INSTDIR" "/S=0K" $0 $1 $2
  WriteRegDWORD HKCU "${UNINST_KEY}" "EstimatedSize" $0
SectionEnd

Section "Uninstall"
  SetShellVarContext current
  Delete "$INSTDIR\markdow.exe"
  Delete "$INSTDIR\内测说明.txt"
  ; The silent uninstaller runs from a copy in %TEMP%; the original uninstall.exe may still be held by its
  ; launcher for a moment, so retry before giving up on the folder.
  StrCpy $1 0
  retry_delete:
  Delete "$INSTDIR\uninstall.exe"
  ${If} ${FileExists} "$INSTDIR\uninstall.exe"
  ${AndIf} $1 < 40
    IntOp $1 $1 + 1
    Sleep 250
    Goto retry_delete
  ${EndIf}
  RMDir "$INSTDIR"
  Delete "$SMPROGRAMS\markdow.lnk"
  DeleteRegKey HKCU "Software\Classes\Applications\markdow.exe"
  DeleteRegKey HKCU "Software\Classes\markdow.md"
  ; Only our own value: other programs' .md associations stay (spec P4).
  DeleteRegValue HKCU "Software\Classes\.md\OpenWithProgids" "markdow.md"
  DeleteRegValue HKCU "Software\Classes\.markdown\OpenWithProgids" "markdow.md"
  DeleteRegKey /ifempty HKCU "Software\Classes\.md\OpenWithProgids"
  DeleteRegKey /ifempty HKCU "Software\Classes\.md"
  DeleteRegKey /ifempty HKCU "Software\Classes\.markdown\OpenWithProgids"
  DeleteRegKey /ifempty HKCU "Software\Classes\.markdown"
  DeleteRegKey HKCU "Software\markdow"
  DeleteRegKey HKCU "${UNINST_KEY}"
  System::Call 'shell32::SHChangeNotify(i 0x08000000, i 0, p 0, p 0)'
SectionEnd
