; SPDX-License-Identifier: GPL-2.0-or-later
Unicode true
!include "MUI2.nsh"
!include "x64.nsh"
!include "Sections.nsh"
!include "WordFunc.nsh"
!include "FileFunc.nsh"
!include "${GENERATED}\version.nsh"
; REL-28: x86_64, or x86 for the 32-bit package, which installs to the 32-bit
; folders and registry view, so both can be installed side by side.
!include "${GENERATED}\architecture.nsh"
!include "${GENERATED}\space.nsh"
!if "${CONVOLVER_ARCHITECTURE}" == "x86"
  !define CONVOLVER_DISPLAY_NAME "Convolver (32-bit)"
  !define CONVOLVER_HOSTS "32-bit"
  !define CONVOLVER_OTHER_HOSTS "64-bit"
!else
  !define CONVOLVER_DISPLAY_NAME "Convolver"
  !define CONVOLVER_HOSTS "64-bit"
  !define CONVOLVER_OTHER_HOSTS "32-bit"
!endif
Name "${CONVOLVER_DISPLAY_NAME} ${CONVOLVER_VERSION}"
OutFile "${OUTPUT}"
InstallDir "${CONVOLVER_PROGRAM_FILES}\Convolver"
; No InstallDirRegKey: NSIS reads it in the 32-bit registry view before
; .onInit can choose one, so the x64 installer would offer the 32-bit
; package's folder. An upgrade removes the previous version wherever it is.
RequestExecutionLevel admin
Var PreviousInstallDir
; REL-55: the version the registry records, which a stopped upgrade keeps.
Var PreviousVersion
; REL-30: a Convolver.vst3 for this architecture in the account's own VST3
; folder, which hosts scan before Common Files, so they would load it instead.
Var UserCopy
Var UserCopyVersion
; What to do or what was done with it: move, newer, shared (it also holds the
; other architecture's binary), unknown (no comparable version), linked (it or
; a folder above it is a link), lacking (REL-56: it has no binary for this
; architecture's hosts, which still look there first), moved, failed.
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
    MessageBox MB_ICONSTOP "This build requires x64 Windows." /SD IDOK
    SetErrorLevel 1
    Abort
  ${EndIf}
  !endif
  SetRegView ${CONVOLVER_REGISTRY_VIEW}
  ReadRegStr $PreviousInstallDir HKLM "Software\Convolver" "InstallDir"
  ReadRegStr $PreviousVersion HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\Convolver" "DisplayVersion"
  ReadRegDWORD $0 HKLM "SOFTWARE\Microsoft\VisualStudio\14.0\VC\Runtimes\${CONVOLVER_VC_RUNTIME}" "Installed"
  ${If} $0 != 1
    MessageBox MB_ICONSTOP "Install the Microsoft Visual C++ v14 ${CONVOLVER_VC_RUNTIME} Redistributable first. See the installation guide." /SD IDOK
    SetErrorLevel 1
    Abort
  ${EndIf}
  ; REL-31: the reader of a copied bundle's moduleinfo.json, as hosts read it
  ; with the VST3 SDK's own parser (moduleinfo_reader.cpp in the VST3
  ; plug-in's folder). Status 0 and the version, 1 for another product's
  ; file, 2 (or an error, if the reader could not run) when the file cannot
  ; be read.
  InitPluginsDir
  File "/oname=$PLUGINSDIR\moduleinfo-reader.exe" "${GENERATED}\moduleinfo-reader.exe"
  ; REL-55: the check for files in use (install_probe.cpp in the VST3
  ; plug-in's folder).
  File "/oname=$PLUGINSDIR\install-probe.exe" "${GENERATED}\install-probe.exe"
  Call CheckCommonCopy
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
  ; REL-55: the previous version's uninstaller deletes file by file and
  ; stops at the first that Windows will not let go, and the installation
  ; replaces the bundle whole (install-files.nsh), so a file a host or
  ; another program has open would leave neither version whole. Before
  ; either starts, every one of those files must be free to delete: the
  ; bundle's, with its folders (a program working in one holds it), and
  ; what the previous version installed in its folder. Its uninstaller need
  ; only be free to move (REL-54, below). Otherwise stop, with the previous
  ; version as it was.
  ; Names in the previous folder are given from inside it, so the command
  ; stays short whatever the folder's name.
  StrCpy $0 ""
  ; REL-65: a previous folder that is there but that Windows will not list or
  ; enter looks empty from here, its uninstaller included, so the check ends
  ; as it does for a file it cannot open.
  StrCpy $1 ""
  ${If} $PreviousInstallDir != ""
    ${If} ${FileExists} "$PreviousInstallDir\*.*"
      !include "${GENERATED}\previous-files.nsh"
      StrCpy $0 '$0 --movable "Uninstall.exe"'
      ClearErrors
      SetOutPath "$PreviousInstallDir"
      ${If} ${Errors}
        StrCpy $1 2
      ${EndIf}
    ${Else}
      ; Its attributes, which ${FileExists} could not read were the folder
      ; above it closed too. Not a file, nor a link whose target is gone.
      System::Call 'kernel32::GetFileAttributesW(w "$PreviousInstallDir") i .r1'
      ${If} $1 != -1
        IntOp $1 $1 & 0x410 ; FILE_ATTRIBUTE_DIRECTORY, _REPARSE_POINT
      ${EndIf}
      ${If} $1 = 16
        StrCpy $1 2
      ${Else}
        StrCpy $1 ""
      ${EndIf}
    ${EndIf}
  ${EndIf}
  ${If} $1 == ""
    nsExec::ExecToStack '"$PLUGINSDIR\install-probe.exe" --whole "${CONVOLVER_COMMON_BUNDLE}" $0'
    Pop $1
    Pop $2
  ${EndIf}
  ; Out of the folder the previous uninstaller removes.
  SetOutPath "$PLUGINSDIR"
  ${If} $1 != 0
    ${If} $PreviousVersion != ""
      StrCpy $3 " Convolver $PreviousVersion is still installed and works."
    ${Else}
      StrCpy $3 ""
    ${EndIf}
    ${If} $1 == 1
      MessageBox MB_ICONSTOP "Convolver ${CONVOLVER_VERSION} was not installed, and nothing was changed.$3 A program is using this file or folder, in a place the installation has to change:$\r$\n$2$\r$\nClose your plug-in hosts and any program using it, or restart Windows, and run this setup again." /SD IDOK
    ${Else}
      MessageBox MB_ICONSTOP "Convolver ${CONVOLVER_VERSION} was not installed, and nothing was changed.$3 The installer could not finish checking whether a program is using the files it has to replace (the check ended with $1): it could not open one of the files or folders, or could not run the check at all. Make sure your account can open the Convolver folders and ${CONVOLVER_COMMON_BUNDLE}, and run this setup again." /SD IDOK
    ${EndIf}
    SetErrorLevel 1
    Abort
  ${EndIf}
  ; REL-55: the previous version is removed before the new files are
  ; written, so a drive without room for them would leave neither. Ask for
  ; the room the new files take, on each drive, as if nothing were freed. A
  ; drive whose free space cannot be read is not held against the upgrade.
  ${GetRoot} "$INSTDIR" $R1
  ${GetRoot} "${CONVOLVER_COMMON_BUNDLE}" $R2
  ${If} $R1 == $R2
    IntOp $R3 ${CONVOLVER_INSTALL_MB} + ${CONVOLVER_BUNDLE_MB}
    StrCpy $R2 ""
  ${Else}
    StrCpy $R3 ${CONVOLVER_INSTALL_MB}
  ${EndIf}
  StrCpy $R4 ${CONVOLVER_BUNDLE_MB}
  ${Do}
    ClearErrors
    ${DriveSpace} "$R1\" "/D=F /S=M" $R5
    ${IfNot} ${Errors}
    ${AndIf} $R5 < $R3
      ${If} $PreviousVersion != ""
        StrCpy $3 " Convolver $PreviousVersion is still installed and works."
      ${Else}
        StrCpy $3 ""
      ${EndIf}
      MessageBox MB_ICONSTOP "Convolver ${CONVOLVER_VERSION} was not installed, and nothing was changed.$3 The installation needs $R3 MB free on $R1, and $R5 MB is free there. Make room on that drive, and run this setup again." /SD IDOK
      SetErrorLevel 1
      Abort
    ${EndIf}
    ${If} $R2 == ""
      ${Break}
    ${EndIf}
    StrCpy $R1 $R2
    StrCpy $R3 $R4
    StrCpy $R2 ""
  ${Loop}
  StrCmp $PreviousInstallDir "" install
  IfFileExists "$PreviousInstallDir\Uninstall.exe" 0 install
  ExecWait '"$PreviousInstallDir\Uninstall.exe" /S _?=$PreviousInstallDir' $0
  ${If} $0 != 0
    SetErrorLevel 1
    Abort "Previous version could not be uninstalled. Close all plug-in hosts and retry."
  ${EndIf}
  ; REL-54: Windows can hold the uninstaller's file for a moment after it
  ; has exited (a virus scan, or x64 emulation on Arm), so try for 10 s.
  ; A file held as a program can still be renamed: move it aside, for
  ; Windows to delete at the next restart, so that the new uninstaller can
  ; take its name. Whether that worked is checked where the new one is
  ; written, before any other file is installed.
  StrCpy $1 0
  retry_uninstaller:
  ClearErrors
  Delete "$PreviousInstallDir\Uninstall.exe"
  ${If} ${Errors}
    IntOp $1 $1 + 1
    ${If} $1 < 20
      Sleep 500
      Goto retry_uninstaller
    ${EndIf}
    DetailPrint "The previous uninstaller is still in use: $PreviousInstallDir\Uninstall.exe"
    Delete "$PreviousInstallDir\Uninstall-previous.exe"
    ClearErrors
    Rename "$PreviousInstallDir\Uninstall.exe" "$PreviousInstallDir\Uninstall-previous.exe"
    ${IfNot} ${Errors}
      Delete /REBOOTOK "$PreviousInstallDir\Uninstall-previous.exe"
    ${EndIf}
  ${EndIf}
  RMDir /REBOOTOK "$PreviousInstallDir"
  install:
  ; REL-54: the uninstaller first, so that one which cannot be written (the
  ; previous one still held in this folder and not renamed) stops the
  ; installation before it installs files that uninstaller would not know.
  SetOutPath "$INSTDIR"
  ClearErrors
  WriteUninstaller "$INSTDIR\Uninstall.exe"
  ${If} ${Errors}
    SetErrorLevel 1
    Abort "Windows is still using $INSTDIR\Uninstall.exe, the previous version's uninstaller, so the new one cannot be written. The previous version is already removed. Restart Windows and run this setup again."
  ${EndIf}
  !include "${GENERATED}\install-files.nsh"
  SetOutPath "$INSTDIR"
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
  ; REL-36: look again, in case a link appeared since the installer started.
  Call UserCopyLinked
  ${If} $R1 == 1
    StrCpy $UserCopyState "linked"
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
    ${Case} "linked"
      ; Read it now, after the installation: through a link to Common Files
      ; it is the copy just installed, and nothing needs saying.
      nsExec::ExecToStack '"$PLUGINSDIR\moduleinfo-reader.exe" "$UserCopy\Contents\Resources\moduleinfo.json" ${CONVOLVER_PROCESSOR_CID}'
      Pop $1
      Pop $2
      ${If} $1 == 0
      ${AndIf} $2 == "${CONVOLVER_VERSION}"
        DetailPrint "Left $UserCopy: it is reached through a link and is ${CONVOLVER_VERSION}."
      ${Else}
        MessageBox MB_ICONEXCLAMATION "Hosts may keep using the Convolver in your account's VST3 folder, not ${CONVOLVER_VERSION}. It, or a folder above it, is a link, so it was left in place. Delete it, or what the link leads to, to use ${CONVOLVER_VERSION}:$\r$\n$UserCopy" /SD IDOK
      ${EndIf}
    ${Case} "lacking"
      MessageBox MB_ICONEXCLAMATION "Your account's VST3 folder holds a Convolver.vst3 with no plug-in for ${CONVOLVER_HOSTS} hosts. Hosts look there before the folder for all accounts, so a ${CONVOLVER_HOSTS} host may not find Convolver ${CONVOLVER_VERSION}, or may report it as damaged. It was left in place, as it may serve your ${CONVOLVER_OTHER_HOSTS} hosts. Delete it to use ${CONVOLVER_VERSION} in ${CONVOLVER_HOSTS} hosts; for ${CONVOLVER_OTHER_HOSTS} hosts, install the ${CONVOLVER_OTHER_HOSTS} package:$\r$\n$UserCopy" /SD IDOK
    ${Case2} "move" "failed"
      MessageBox MB_ICONEXCLAMATION "Hosts will keep using Convolver $UserCopyVersion in your account's VST3 folder, not ${CONVOLVER_VERSION}. Close your hosts and delete it to use ${CONVOLVER_VERSION}:$\r$\n$UserCopy" /SD IDOK
  ${EndSelect}
SectionEnd

; REL-34: the installation replaces a Convolver.vst3 already in the
; all-users VST3 folder whole (install-files.nsh), as an upgrade must, so
; that none of an older copy's files stay inside it. It does so only when
; the bundle's moduleinfo.json names Convolver's processor class and the
; bundle holds no binary for the other architecture's hosts, which this
; installer would not put back, or when it is what an interrupted upgrade
; of this architecture's installation left. Any other bundle there, such as
; another product's of the same name, stays as it is, and the installer
; stops before changing anything. Every published Windows package has had
; that file.
Function CheckCommonCopy
  StrCpy $0 "${CONVOLVER_COMMON_BUNDLE}"
  ${IfNot} ${FileExists} "$0\*.*"
    Return
  ${EndIf}
  nsExec::ExecToStack '"$PLUGINSDIR\moduleinfo-reader.exe" "$0\Contents\Resources\moduleinfo.json" ${CONVOLVER_PROCESSOR_CID}'
  Pop $1
  Pop $2
  ${If} $1 == 1
    StrCpy $3 "Its moduleinfo.json names another product."
  ${ElseIf} $1 == "error"
  ${OrIf} $1 == "timeout"
    StrCpy $3 "The installer could not run its check of the bundle's moduleinfo.json."
  ${ElseIf} $1 != 0
    StrCpy $3 "Its moduleinfo.json, which names the plug-in, cannot be read, so it may not be Convolver."
    ; What an interrupted upgrade or uninstallation leaves: the previous
    ; version's uninstaller, still registered, deleted moduleinfo.json and
    ; then stopped at a file a host held open. Its own installation is
    ; still recorded, so the bundle is what is left of it. A file that is
    ; there but unreadable never counts.
    ${IfNot} ${FileExists} "$0\Contents\Resources\moduleinfo.json"
      StrCpy $3 "Its moduleinfo.json, which names the plug-in, is missing, so it may not be Convolver."
      ${If} $PreviousInstallDir != ""
        ${If} ${FileExists} "$PreviousInstallDir\Uninstall.exe"
          ${IfNot} ${FileExists} "$0\Contents\${CONVOLVER_OTHER_PLUGIN_FOLDER}\*.*"
            Return
          ${EndIf}
        ${EndIf}
      ${EndIf}
    ${EndIf}
  ${ElseIf} ${FileExists} "$0\Contents\${CONVOLVER_OTHER_PLUGIN_FOLDER}\*.*"
    StrCpy $3 "It also holds the plug-in for the other kind of Windows host (32-bit or 64-bit), which this installer would not put back."
  ${Else}
    Return
  ${EndIf}
  MessageBox MB_ICONSTOP "Convolver ${CONVOLVER_VERSION} was not installed, and nothing was changed. The VST3 folder for all accounts already holds a Convolver.vst3 that the installer would have to replace whole:$\r$\n$0$\r$\n$3 Move it out of that folder, then run the installer again." /SD IDOK
  SetErrorLevel 1
  Abort
FunctionEnd

; Find the copy before the Components page, and describe it there. REL-31:
; its moduleinfo.json is read with the reader .onInit unpacked. A copy whose
; file names another product's class stays without a word; one whose file
; cannot be read stays with a warning. It moves only when its file names
; Convolver's processor class with a version no newer, and it holds no
; binary for the other architecture's hosts.
Function DescribeUserCopy
  StrCpy $UserCopy ""
  StrCpy $UserCopyVersion ""
  StrCpy $UserCopyState ""
  StrCpy $0 "${CONVOLVER_USER_VST3}\Convolver.vst3"
  Call UserCopyLinked
  ${If} $R1 == 1
  ${AndIf} ${FileExists} "$0\*.*"
    StrCpy $UserCopy $0
    StrCpy $UserCopyState "linked"
  ${ElseIf} ${FileExists} "$0\Contents\${CONVOLVER_PLUGIN_FOLDER}\*.*"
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
  ${ElseIf} ${FileExists} "$0\*.*"
    ; REL-56: a bundle without this architecture's binary, such as the
    ; other package's copied by hand. Another product's stays unmentioned;
    ; one whose file cannot be read gets the warning above, as it may not
    ; be Convolver's other package at all.
    nsExec::ExecToStack '"$PLUGINSDIR\moduleinfo-reader.exe" "$0\Contents\Resources\moduleinfo.json" ${CONVOLVER_PROCESSOR_CID}'
    Pop $1
    Pop $2
    ${If} $1 == 0
      StrCpy $UserCopy $0
      StrCpy $UserCopyState "lacking"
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

; REL-36: $R1 is 1 when the per-user copy, its VST3 folder or either folder
; above that is a junction or symbolic link. Such a path may lead to the
; all-users folder, so moving "the per-user copy" would move the copy just
; installed, or into another account's files. The macOS tidy script makes the
; same check (scripts/release/installers.py).
Function UserCopyLinked
  StrCpy $R0 "${CONVOLVER_USER_VST3}\Convolver.vst3"
  StrCpy $R2 4
  ${Do}
    ; FILE_ATTRIBUTE_REPARSE_POINT; -1 when the path does not exist.
    System::Call 'kernel32::GetFileAttributesW(w R0) i .R1'
    ${If} $R1 != -1
      IntOp $R1 $R1 & 0x400
      ${If} $R1 != 0
        StrCpy $R1 1
        Return
      ${EndIf}
    ${EndIf}
    ${GetParent} $R0 $R0
    IntOp $R2 $R2 - 1
  ${LoopUntil} $R2 == 0
  StrCpy $R1 0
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
  ; REL-54: an earlier upgrade's held uninstaller, moved aside.
  Delete "$INSTDIR\Uninstall-previous.exe"
  RMDir "$INSTDIR"
  DeleteRegKey HKLM "Software\Convolver"
  DeleteRegKey HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\Convolver"
SectionEnd
