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
Var UserCopyNewer
Var UserCopyShared
Var UserCopyMoved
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

; REL-30: move an older copy in the account's own VST3 folder to the Recycle
; Bin, where the account can restore it. A newer copy stays (see Report).
Section "Move the older copy in your account to the Recycle Bin" SecTidy
  ${If} $UserCopy == ""
  ${OrIf} $UserCopyNewer == 1
  ${OrIf} $UserCopyShared == 1
    Return
  ${EndIf}
  ; SHFileOperationW with FO_DELETE and FOF_ALLOWUNDO | FOF_NOCONFIRMATION |
  ; FOF_SILENT | FOF_NOERRORUI | FOF_NOCONFIRMMKDIR | FOF_WANTNUKEWARNING,
  ; which asks before deleting for good when the Recycle Bin cannot take
  ; it (turned off, or a full or missing bin). The zero-filled buffer
  ; gives the double terminator pFrom needs; the 32-bit installer's structure
  ; is packed, as shellapi.h declares it for 32-bit Windows.
  System::Call '*(&w${NSIS_MAX_STRLEN} "$UserCopy")p.R2'
  System::Call '*(p $HWNDPARENT, i 3, p R2, p 0, &i2 0x4654, i 0, p 0, p 0)p.R3'
  System::Call 'shell32::SHFileOperationW(p R3)i.R4'
  System::Free $R3
  System::Free $R2
  ${If} ${FileExists} "$UserCopy\*.*"
    DetailPrint "Could not move $UserCopy to the Recycle Bin (error $R4)."
  ${Else}
    StrCpy $UserCopyMoved 1
    DetailPrint "Moved $UserCopy ($UserCopyVersion) to the Recycle Bin."
  ${EndIf}
SectionEnd

; REL-30: speak up only when hosts will still load the per-user copy. A
; moved copy was described on the Components page and in the details list.
Section "-Report"
  ${If} $UserCopy == ""
  ${OrIf} $UserCopyMoved == 1
    Return
  ${EndIf}
  ${If} $UserCopyShared == 1
    MessageBox MB_ICONEXCLAMATION "Hosts will keep using Convolver $UserCopyVersion in your account's VST3 folder, not ${CONVOLVER_VERSION}. It also holds the plug-in for the other kind of Windows host (32-bit or 64-bit), so it was left in place. Replace it with the bundles you need to use ${CONVOLVER_VERSION}:$\r$\n$UserCopy" /SD IDOK
  ${ElseIf} $UserCopyNewer == 1
    MessageBox MB_ICONEXCLAMATION "Hosts will keep using the newer Convolver $UserCopyVersion in your account's VST3 folder, not ${CONVOLVER_VERSION}. Delete it to use ${CONVOLVER_VERSION}:$\r$\n$UserCopy" /SD IDOK
  ${Else}
    MessageBox MB_ICONEXCLAMATION "Hosts will keep using Convolver $UserCopyVersion in your account's VST3 folder, not ${CONVOLVER_VERSION}. Close your hosts and delete it to use ${CONVOLVER_VERSION}:$\r$\n$UserCopy" /SD IDOK
  ${EndIf}
SectionEnd

!if ${NSIS_PTR_SIZE} != 4
  !error "SecTidy's SHFILEOPSTRUCTW layout is for a 32-bit installer"
!endif

; Find the copy before the Components page, and describe it there. Only a
; bundle whose moduleinfo.json names Convolver's processor class counts, as
; host_doctor.py reads it; one that also holds the other architecture's
; binary serves other hosts too, so it stays.
Function DescribeUserCopy
  StrCpy $UserCopy ""
  StrCpy $UserCopyVersion ""
  StrCpy $UserCopyNewer 0
  StrCpy $UserCopyShared 0
  StrCpy $UserCopyMoved 0
  StrCpy $0 "${CONVOLVER_USER_VST3}\Convolver.vst3"
  ${IfNot} ${FileExists} "$0\Contents\${CONVOLVER_PLUGIN_FOLDER}\*.*"
    Goto describe
  ${EndIf}
  StrCpy $4 0
  ClearErrors
  FileOpen $1 "$0\Contents\Resources\moduleinfo.json" r
  ${IfNot} ${Errors}
    ${Do}
      ClearErrors
      FileRead $1 $2
      ${If} ${Errors}
        ${ExitDo}
      ${EndIf}
      ; The first "Version" is the module's; the classes' follow it.
      ${If} $UserCopyVersion == ""
        ${WordFind2X} $2 '"Version": "' '"' "E+1" $3
        ${IfNot} ${Errors}
          StrCpy $UserCopyVersion $3
        ${EndIf}
      ${EndIf}
      ClearErrors
      ${WordFind} $2 "${CONVOLVER_PROCESSOR_CID}" "E*" $3
      ${IfNot} ${Errors}
        StrCpy $4 1
      ${EndIf}
    ${Loop}
    FileClose $1
  ${EndIf}
  ${If} $4 != 1
    StrCpy $UserCopyVersion ""
    Goto describe
  ${EndIf}
  StrCpy $UserCopy $0
  ${If} $UserCopyVersion != ""
    ${VersionCompare} $UserCopyVersion "${CONVOLVER_VERSION}" $3
    ${If} $3 == 1
      StrCpy $UserCopyNewer 1
    ${EndIf}
  ${Else}
    StrCpy $UserCopyVersion "of unknown version"
  ${EndIf}
  ${If} ${FileExists} "$0\Contents\${CONVOLVER_OTHER_PLUGIN_FOLDER}\*.*"
    StrCpy $UserCopyShared 1
  ${EndIf}
  describe:
  ${If} $UserCopy == ""
  ${OrIf} $UserCopyNewer == 1
  ${OrIf} $UserCopyShared == 1
    SectionSetText ${SecTidy} ""
    !insertmacro UnselectSection ${SecTidy}
  ${Else}
    SectionSetText ${SecTidy} "Move Convolver $UserCopyVersion in your account to the Recycle Bin"
  ${EndIf}
FunctionEnd

Function SkipComponents
  ${If} $UserCopy == ""
  ${OrIf} $UserCopyNewer == 1
  ${OrIf} $UserCopyShared == 1
    Abort
  ${EndIf}
FunctionEnd

!insertmacro MUI_FUNCTION_DESCRIPTION_BEGIN
  !insertmacro MUI_DESCRIPTION_TEXT ${SecMain} "The VST3 plug-in for all accounts in Common Files, and the tools, examples and guides in the folder you choose next."
  !insertmacro MUI_DESCRIPTION_TEXT ${SecTidy} "Hosts look in your account's VST3 folder first, so they would keep using the older copy there. It goes to the Recycle Bin, where you can restore it."
!insertmacro MUI_FUNCTION_DESCRIPTION_END

Section "Uninstall"
  SetRegView ${CONVOLVER_REGISTRY_VIEW}
  !include "${GENERATED}\uninstall-files.nsh"
  Delete "$INSTDIR\Uninstall.exe"
  RMDir "$INSTDIR"
  DeleteRegKey HKLM "Software\Convolver"
  DeleteRegKey HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\Convolver"
SectionEnd
