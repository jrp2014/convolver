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

; REL-30: read moduleinfo.json as JSON, in parts as FileRead gives them, so
; neither its spacing nor its line breaks matter. Its top-level "Version" is
; the module's; the classes have versions of their own, which may come first,
; so only a "Version" key directly inside the outer object counts. The VST3
; SDK reads the file as JSON5, so // and /* */ comments are skipped.
Var JsonDepth   ; objects and arrays open around the current character
Var JsonString  ; 1 inside a string
Var JsonEscape  ; 1 after a backslash inside a string
Var JsonToken   ; the string read so far
Var JsonExpect  ; 0 nothing, 1 the colon after a top-level "Version" key,
                ; 2 its value, 3 done (version read, or it is not readable)
Var JsonComment ; 0 none, 1 after a slash, 2 in a // comment,
                ; 3 in a /* comment, 4 after a star in a /* comment
Var UserCopyHasCid ; 1 once a string equals Convolver's processor class ID

Function ModuleInfoStart
  StrCpy $JsonDepth 0
  StrCpy $JsonString 0
  StrCpy $JsonEscape 0
  StrCpy $JsonToken ""
  StrCpy $JsonExpect 0
  StrCpy $JsonComment 0
  StrCpy $UserCopyHasCid 0
  StrCpy $UserCopyVersion ""
FunctionEnd

; $2 is the next part of the file.
Function ModuleInfoRead
  StrLen $5 $2
  StrCpy $6 0
  ${Do}
    ${If} $6 >= $5
      ${ExitDo}
    ${EndIf}
    StrCpy $8 $2 1 $6
    IntOp $6 $6 + 1
    ${If} $JsonComment == 2
      ${If} $8 == "$\n"
      ${OrIf} $8 == "$\r"
        StrCpy $JsonComment 0
      ${EndIf}
      ${Continue}
    ${ElseIf} $JsonComment == 3
      ${If} $8 == "*"
        StrCpy $JsonComment 4
      ${EndIf}
      ${Continue}
    ${ElseIf} $JsonComment == 4
      ${If} $8 == "/"
        StrCpy $JsonComment 0
      ${ElseIf} $8 != "*"
        StrCpy $JsonComment 3
      ${EndIf}
      ${Continue}
    ${ElseIf} $JsonComment == 1
      StrCpy $JsonComment 0
      ${If} $8 == "/"
        StrCpy $JsonComment 2
        ${Continue}
      ${ElseIf} $8 == "*"
        StrCpy $JsonComment 3
        ${Continue}
      ${EndIf}
      ; A lone slash is not JSON: it ends a key-value pair like any other
      ; character, and the current one is read as usual.
      ${If} $JsonExpect == 2
        StrCpy $JsonExpect 3
      ${ElseIf} $JsonExpect == 1
        StrCpy $JsonExpect 0
      ${EndIf}
    ${EndIf}
    ${If} $JsonString == 0
    ${AndIf} $8 == "/"
      StrCpy $JsonComment 1
      ${Continue}
    ${EndIf}
    ${If} $JsonString == 1
      ${If} $JsonEscape == 1
        ; Keep the escape, so an escaped key never reads as Version.
        StrCpy $JsonEscape 0
        StrCpy $JsonToken "$JsonToken\$8"
      ${ElseIf} $8 == "\"
        StrCpy $JsonEscape 1
      ${ElseIf} $8 == '"'
        StrCpy $JsonString 0
        Call ModuleInfoString
      ${Else}
        StrCpy $JsonToken "$JsonToken$8"
      ${EndIf}
    ${ElseIf} $8 == '"'
      ${If} $JsonExpect == 1
        StrCpy $JsonExpect 0
      ${EndIf}
      StrCpy $JsonString 1
      StrCpy $JsonToken ""
    ${ElseIf} $8 == ":"
      ${If} $JsonExpect == 1
        StrCpy $JsonExpect 2
      ${EndIf}
    ${ElseIf} $8 != " "
    ${AndIf} $8 != "$\t"
    ${AndIf} $8 != "$\r"
    ${AndIf} $8 != "$\n"
      ${If} $JsonExpect == 2
        ; The module's version is not a string.
        StrCpy $JsonExpect 3
      ${ElseIf} $JsonExpect == 1
        StrCpy $JsonExpect 0
      ${EndIf}
      ${If} $8 == "{"
      ${OrIf} $8 == "["
        IntOp $JsonDepth $JsonDepth + 1
      ${ElseIf} $8 == "}"
      ${OrIf} $8 == "]"
        IntOp $JsonDepth $JsonDepth - 1
      ${EndIf}
    ${EndIf}
  ${Loop}
FunctionEnd

; A string has just ended in $JsonToken.
Function ModuleInfoString
  ${If} $JsonToken == "${CONVOLVER_PROCESSOR_CID}"
    StrCpy $UserCopyHasCid 1
  ${EndIf}
  ${If} $JsonExpect == 2
    StrCpy $JsonExpect 3
    ; Digits in each part, parts separated by single dots: 0.22.68, not
    ; 1..2, .1 or 1.
    StrLen $R0 $JsonToken
    StrCpy $R1 0
    StrCpy $R3 1
    ${Do}
      ${If} $R1 >= $R0
        ${ExitDo}
      ${EndIf}
      StrCpy $R2 $JsonToken 1 $R1
      IntOp $R1 $R1 + 1
      ${If} $R2 == "."
        ${If} $R3 == 1
          Return
        ${EndIf}
        StrCpy $R3 1
      ${Else}
        ; A digit is the only character that IntOp gives back unchanged.
        IntOp $R4 $R2 + 0
        ${If} $R4 != $R2
          Return
        ${EndIf}
        StrCpy $R3 0
      ${EndIf}
    ${Loop}
    ${If} $R3 == 0
      StrCpy $UserCopyVersion $JsonToken
    ${EndIf}
  ${ElseIf} $JsonExpect == 0
  ${AndIf} $JsonDepth == 1
  ${AndIf} $JsonToken S== "Version"
    StrCpy $JsonExpect 1
  ${EndIf}
FunctionEnd


; Find the copy before the Components page, and describe it there. Only a
; bundle whose moduleinfo.json names Convolver's processor class counts, as
; host_doctor.py reads it. It moves only when its version is known and no
; newer, and it holds no binary for the other architecture's hosts.
Function DescribeUserCopy
  StrCpy $UserCopy ""
  StrCpy $UserCopyVersion ""
  StrCpy $UserCopyState ""
  StrCpy $0 "${CONVOLVER_USER_VST3}\Convolver.vst3"
  ${If} ${FileExists} "$0\Contents\${CONVOLVER_PLUGIN_FOLDER}\*.*"
    Call ModuleInfoStart
    ClearErrors
    FileOpen $1 "$0\Contents\Resources\moduleinfo.json" r
    ${IfNot} ${Errors}
      ${Do}
        ClearErrors
        FileRead $1 $2
        ${If} ${Errors}
          ${ExitDo}
        ${EndIf}
        Call ModuleInfoRead
      ${Loop}
      FileClose $1
    ${EndIf}
    ${If} $UserCopyHasCid == 1
      StrCpy $UserCopy $0
      StrCpy $UserCopyState "move"
      ${If} $UserCopyVersion == ""
        StrCpy $UserCopyState "unknown"
      ${Else}
        ${VersionCompare} $UserCopyVersion "${CONVOLVER_VERSION}" $3
        ${If} $3 == 1
          StrCpy $UserCopyState "newer"
        ${EndIf}
      ${EndIf}
      ${If} $UserCopyState == "move"
      ${AndIf} ${FileExists} "$0\Contents\${CONVOLVER_OTHER_PLUGIN_FOLDER}\*.*"
        StrCpy $UserCopyState "shared"
      ${EndIf}
    ${Else}
      StrCpy $UserCopyVersion ""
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
