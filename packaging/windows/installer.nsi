; SPDX-License-Identifier: GPL-2.0-or-later
Unicode true
!include "MUI2.nsh"
!include "x64.nsh"
!include "Sections.nsh"
!include "WordFunc.nsh"
!include "${GENERATED}\version.nsh"
; REL-28: x86_64, or x86 for the 32-bit package, which installs to the 32-bit
; folders and registry view, so both can be installed side by side.
!include "${GENERATED}\architecture.nsh"
!if "${CONVOLVER_ARCHITECTURE}" == "x86"
  !define CONVOLVER_DISPLAY_NAME "Convolver (32-bit)"
!else
  !define CONVOLVER_DISPLAY_NAME "Convolver"
!endif
Name "${CONVOLVER_DISPLAY_NAME} ${CONVOLVER_VERSION}"
OutFile "${OUTPUT}"
InstallDir "${CONVOLVER_PROGRAM_FILES}\Convolver"
; No InstallDirRegKey: NSIS reads it in the 32-bit registry view before
; .onInit can choose one, so the x64 installer would offer the 32-bit
; package's folder. An upgrade removes the previous version wherever it is.
RequestExecutionLevel admin
Var PreviousInstallDir
; REL-30: a Convolver.vst3 for this architecture in the account's own VST3
; folder, which hosts scan before Common Files, so they would load it instead.
Var UserCopy
Var UserCopyVersion
; What to do or what was done with it: move, newer, shared (it also holds the
; other architecture's binary), unknown (no comparable version), moved, failed.
Var UserCopyState
Var UserCopyTarget
!define MUI_ABORTWARNING
!define MUI_COMPONENTSPAGE_SMALLDESC
!insertmacro MUI_PAGE_WELCOME
; Components lists only the choice to move a per-user copy, so it shows only
; when there is one to move.
!define MUI_PAGE_CUSTOMFUNCTION_PRE SkipComponents
!insertmacro MUI_PAGE_COMPONENTS
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"

; Release builds sign the embedded uninstaller while NSIS creates it.
!ifdef SIGNING
!uninstfinalize 'signtool sign /sha1 "$%CONVOLVER_WINDOWS_CERT_SHA1%" /fd SHA256 /tr "$%CONVOLVER_TIMESTAMP_URL%" /td SHA256 "%1"'
!endif

Function .onInit
  !if "${CONVOLVER_ARCHITECTURE}" != "x86"
  ${IfNot} ${RunningX64}
    MessageBox MB_ICONSTOP "This build requires x64 Windows."
    SetErrorLevel 1
    Abort
  ${EndIf}
  !endif
  SetRegView ${CONVOLVER_REGISTRY_VIEW}
  ReadRegStr $PreviousInstallDir HKLM "Software\Convolver" "InstallDir"
  ReadRegDWORD $0 HKLM "SOFTWARE\Microsoft\VisualStudio\14.0\VC\Runtimes\${CONVOLVER_VC_RUNTIME}" "Installed"
  ${If} $0 != 1
    MessageBox MB_ICONSTOP "Install the Microsoft Visual C++ v14 ${CONVOLVER_VC_RUNTIME} Redistributable first. See the installation guide."
    SetErrorLevel 1
    Abort
  ${EndIf}
  Call DescribeUserCopy
FunctionEnd

Section "Convolver" SecMain
  SectionIn RO
  ; REL-28: never share a folder with the other architecture's installation,
  ; whose uninstaller would remove these files.
  SetRegView ${CONVOLVER_OTHER_REGISTRY_VIEW}
  ReadRegStr $0 HKLM "Software\Convolver" "InstallDir"
  SetRegView ${CONVOLVER_REGISTRY_VIEW}
  ${If} $0 != ""
  ${AndIf} $0 == $INSTDIR
    SetErrorLevel 1
    Abort "The other Convolver installation (32-bit or x64) uses this folder. Choose another."
  ${EndIf}
  StrCmp $PreviousInstallDir "" install
  IfFileExists "$PreviousInstallDir\Uninstall.exe" 0 install
  ExecWait '"$PreviousInstallDir\Uninstall.exe" /S _?=$PreviousInstallDir' $0
  ${If} $0 != 0
    SetErrorLevel 1
    Abort "Previous version could not be uninstalled. Close all plug-in hosts and retry."
  ${EndIf}
  ClearErrors
  Delete "$PreviousInstallDir\Uninstall.exe"
  ${If} ${Errors}
    SetErrorLevel 1
    Abort "Cannot remove the previous uninstaller. Close hosts and retry."
  ${EndIf}
  RMDir "$PreviousInstallDir"
  install:
  !include "${GENERATED}\install-files.nsh"
  SetOutPath "$INSTDIR"
  WriteUninstaller "$INSTDIR\Uninstall.exe"
  WriteRegStr HKLM "Software\Convolver" "InstallDir" "$INSTDIR"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\Convolver" "DisplayName" "${CONVOLVER_DISPLAY_NAME}"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\Convolver" "DisplayVersion" "${CONVOLVER_VERSION}"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\Convolver" "UninstallString" '"$INSTDIR\Uninstall.exe"'
SectionEnd

; REL-30: move an older copy in the account's own VST3 folder out of the
; hosts' way, beside the Convolver log, where the account can take it back or
; delete it. A rename keeps every file, which a Recycle Bin that is turned off
; or full would not; any other copy stays (see Report).
Section "Move the older copy in your account out of the hosts' way" SecTidy
  ${If} $UserCopyState != "move"
    Return
  ${EndIf}
  CreateDirectory "${CONVOLVER_USER_OLD_COPIES}"
  StrCpy $UserCopyTarget "${CONVOLVER_USER_OLD_COPIES}\Convolver $UserCopyVersion.vst3"
  StrCpy $R2 2
  ${DoWhile} ${FileExists} "$UserCopyTarget"
    StrCpy $UserCopyTarget "${CONVOLVER_USER_OLD_COPIES}\Convolver $UserCopyVersion $R2.vst3"
    IntOp $R2 $R2 + 1
  ${Loop}
  ClearErrors
  Rename "$UserCopy" "$UserCopyTarget"
  ${If} ${Errors}
  ${OrIfNot} ${FileExists} "$UserCopyTarget\Contents\${CONVOLVER_PLUGIN_FOLDER}\*.*"
    StrCpy $UserCopyState "failed"
    DetailPrint "Could not move $UserCopy."
  ${Else}
    StrCpy $UserCopyState "moved"
    DetailPrint "Moved $UserCopy ($UserCopyVersion) to $UserCopyTarget."
  ${EndIf}
SectionEnd

; REL-30: speak up only when hosts will still load the per-user copy. A
; moved copy was described on the Components page and in the details list.
Section "-Report"
  ${Select} $UserCopyState
    ${Case} "shared"
      MessageBox MB_ICONEXCLAMATION "Hosts will keep using Convolver $UserCopyVersion in your account's VST3 folder, not ${CONVOLVER_VERSION}. It also holds the plug-in for the other kind of Windows host (32-bit or 64-bit), so it was left in place. Replace it with the bundles you need to use ${CONVOLVER_VERSION}:$\r$\n$UserCopy" /SD IDOK
    ${Case} "newer"
      MessageBox MB_ICONEXCLAMATION "Hosts will keep using the newer Convolver $UserCopyVersion in your account's VST3 folder, not ${CONVOLVER_VERSION}. Delete it to use ${CONVOLVER_VERSION}:$\r$\n$UserCopy" /SD IDOK
    ${Case} "unknown"
      MessageBox MB_ICONEXCLAMATION "Hosts may keep using the Convolver in your account's VST3 folder, not ${CONVOLVER_VERSION}. Its version could not be read, so it was left in place. Delete it to use ${CONVOLVER_VERSION}:$\r$\n$UserCopy" /SD IDOK
    ${Case2} "move" "failed"
      MessageBox MB_ICONEXCLAMATION "Hosts will keep using Convolver $UserCopyVersion in your account's VST3 folder, not ${CONVOLVER_VERSION}. Close your hosts and delete it to use ${CONVOLVER_VERSION}:$\r$\n$UserCopy" /SD IDOK
  ${EndSelect}
SectionEnd

; Find the copy before the Components page, and describe it there. REL-31:
; its moduleinfo.json is read with the VST3 SDK's own parser, as hosts read
; it (moduleinfo_reader.cpp in the VST3 plug-in's folder). A copy whose file names another
; product's class stays without a word; one whose file cannot be read stays
; with a warning. It moves only when its file names Convolver's processor
; class with a version no newer, and it holds no binary for the other
; architecture's hosts.
Function DescribeUserCopy
  StrCpy $UserCopy ""
  StrCpy $UserCopyVersion ""
  StrCpy $UserCopyState ""
  StrCpy $0 "${CONVOLVER_USER_VST3}\Convolver.vst3"
  ${If} ${FileExists} "$0\Contents\${CONVOLVER_PLUGIN_FOLDER}\*.*"
    InitPluginsDir
    File "/oname=$PLUGINSDIR\moduleinfo-reader.exe" "${GENERATED}\moduleinfo-reader.exe"
    ; Status 0 and the version, 1 for another product's file, 2 (or an
    ; error, if the reader could not run) when the file cannot be read.
    nsExec::ExecToStack '"$PLUGINSDIR\moduleinfo-reader.exe" "$0\Contents\Resources\moduleinfo.json" ${CONVOLVER_PROCESSOR_CID}'
    Pop $1
    Pop $2
    ${If} $1 == 0
      StrCpy $UserCopy $0
      StrCpy $UserCopyVersion $2
      StrCpy $UserCopyState "move"
      ${VersionCompare} $UserCopyVersion "${CONVOLVER_VERSION}" $3
      ${If} $3 == 1
        StrCpy $UserCopyState "newer"
      ${ElseIf} ${FileExists} "$0\Contents\${CONVOLVER_OTHER_PLUGIN_FOLDER}\*.*"
        StrCpy $UserCopyState "shared"
      ${EndIf}
    ${ElseIf} $1 != 1
      StrCpy $UserCopy $0
      StrCpy $UserCopyState "unknown"
    ${EndIf}
  ${EndIf}
  ${If} $UserCopyState == "move"
    SectionSetText ${SecTidy} "Move Convolver $UserCopyVersion in your account out of the hosts' way"
  ${Else}
    SectionSetText ${SecTidy} ""
    !insertmacro UnselectSection ${SecTidy}
  ${EndIf}
FunctionEnd

Function SkipComponents
  ${If} $UserCopyState != "move"
    Abort
  ${EndIf}
FunctionEnd

!insertmacro MUI_FUNCTION_DESCRIPTION_BEGIN
  !insertmacro MUI_DESCRIPTION_TEXT ${SecMain} "The VST3 plug-in for all accounts in Common Files, and the tools, examples and guides in the folder you choose next."
  !insertmacro MUI_DESCRIPTION_TEXT ${SecTidy} "Hosts look in your account's VST3 folder first, so they would keep using the older copy there. It moves, whole, to ${CONVOLVER_USER_OLD_COPIES}, where hosts do not look; delete it there once you no longer need it."
!insertmacro MUI_FUNCTION_DESCRIPTION_END

Section "Uninstall"
  SetRegView ${CONVOLVER_REGISTRY_VIEW}
  !include "${GENERATED}\uninstall-files.nsh"
  Delete "$INSTDIR\Uninstall.exe"
  RMDir "$INSTDIR"
  DeleteRegKey HKLM "Software\Convolver"
  DeleteRegKey HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\Convolver"
SectionEnd
