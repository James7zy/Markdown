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

Name "markdow ${VERSION}"
OutFile "${OUTFILE}"
InstallDir "$LOCALAPPDATA\Programs\markdow"
InstallDirRegKey HKCU "Software\markdow" "InstallDir"
RequestExecutionLevel user
SetCompressor /SOLID lzma
ManifestDPIAware true
BrandingText "markdow ${VERSION}"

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
  Delete "$INSTDIR\uninstall.exe"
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
