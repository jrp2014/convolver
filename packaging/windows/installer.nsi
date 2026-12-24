; SPDX-License-Identifier: GPL-2.0-or-later
Unicode true
!include "MUI2.nsh"
!include "x64.nsh"
!include "Sections.nsh"
!include "WordFunc.nsh"
!include "FileFunc.nsh"
!include "TextFunc.nsh"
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
; package's folder. An upgrade replaces the previous version wherever it is.
RequestExecutionLevel admin
Var PreviousInstallDir
; REL-55: the version the registry records, which an upgrade that stops
; leaves installed.
Var PreviousVersion
; REL-55: where an upgrade writes the new files before they move into
; place, and where the previous version's files wait until it is complete
; (see SecMain). Each is on the same drive as the files it holds, so every
; move is a rename.
!define CONVOLVER_SETUP "Convolver setup"
!define CONVOLVER_UPGRADE_RECORD "${CONVOLVER_SETUP_COMMON}\upgrading.txt"
Var StageBundle
Var AsideBundle
Var StageInstall
Var AsideInstall
Var AsidePrevious
; The first file an upgrade could not move, and the first that it could not
; move back.
Var Held
Var RestoreHeld
; A folder moved aside, the folder its files go back to, and the list of
; its files (RestoreSetAside).
Var ListAside
Var ListHome
Var ListFile
; REL-30: a Convolver.vst3 for this architecture in the account's own VST3
; folder, which hosts scan before Common Files, so they would load it instead.
Var UserCopy
Var UserCopyVersion
; What to do or what was done with it: move, newer, shared (it also holds the
; other architecture's binary), unknown (no comparable version), linked (it or
; a folder above it is a link), moved, failed.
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
  ReadRegStr $PreviousVersion HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\Convolver" "DisplayVersion"
  ReadRegDWORD $0 HKLM "SOFTWARE\Microsoft\VisualStudio\14.0\VC\Runtimes\${CONVOLVER_VC_RUNTIME}" "Installed"
  ${If} $0 != 1
    MessageBox MB_ICONSTOP "Install the Microsoft Visual C++ v14 ${CONVOLVER_VC_RUNTIME} Redistributable first. See the installation guide."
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
  Call CheckCommonCopy
  Call DescribeUserCopy
FunctionEnd

; REL-55: the steps of an upgrade (SecMain). Each reports the first file it
; could not move in $Held (or $RestoreHeld), and leaves it empty otherwise.

; Moves $R0 to $R1, creating the folder above $R1; never replaces anything
; at $R1. Windows can hold a file for a moment after a program closes it (a
; virus scan, or x64 emulation on Arm, REL-54), so a refused rename is
; tried for 10 s.
Function MoveAside
  ${If} ${FileExists} "$R1"
    StrCpy $Held $R1
    Return
  ${EndIf}
  ${GetParent} "$R1" $R2
  CreateDirectory "$R2"
  StrCpy $R2 0
  ${Do}
    ClearErrors
    Rename "$R0" "$R1"
    ${IfNot} ${Errors}
      Return
    ${EndIf}
    IntOp $R2 $R2 + 1
    ${If} $R2 >= 20
      StrCpy $Held $R0
      Return
    ${EndIf}
    Sleep 500
  ${Loop}
FunctionEnd

; check-files.nsh: each staged file is there.
!macro CheckStaged PATH
  ${If} $Held == ""
    ${IfNot} ${FileExists} "${PATH}"
      StrCpy $Held "${PATH}"
    ${EndIf}
  ${EndIf}
!macroend

; place-files.nsh, for each of the install folder's files (relative path):
; whatever is at its place goes aside, then the staged file moves in.
!macro PlaceInstallFile RELATIVE
  StrCpy $R3 "${RELATIVE}"
  Call PlaceInstallFile
  StrCmp $Held "" 0 swap_failed
!macroend
Function PlaceInstallFile
  ${If} ${FileExists} "$INSTDIR\$R3"
    StrCpy $R0 "$INSTDIR\$R3"
    StrCpy $R1 "$AsideInstall\$R3"
    Call MoveAside
    ${If} $Held != ""
      Return
    ${EndIf}
  ${EndIf}
  StrCpy $R0 "$StageInstall\$R3"
  StrCpy $R1 "$INSTDIR\$R3"
  Call MoveAside
FunctionEnd

; unplace-files.nsh, in the reverse order: a file that moved in goes back
; to the staging folder, which frees its place for what was there.
!macro UnplaceInstallFile RELATIVE
  StrCpy $R3 "${RELATIVE}"
  Call UnplaceInstallFile
!macroend
Function UnplaceInstallFile
  ${IfNot} ${FileExists} "$StageInstall\$R3"
  ${AndIf} ${FileExists} "$INSTDIR\$R3"
    StrCpy $R0 "$INSTDIR\$R3"
    StrCpy $R1 "$StageInstall\$R3"
    Call MoveBack
  ${EndIf}
FunctionEnd

; MoveAside while undoing: reports in $RestoreHeld, keeping $Held.
Function MoveBack
  StrCpy $R3 $Held
  StrCpy $Held ""
  Call MoveAside
  ${If} $Held != ""
  ${AndIf} $RestoreHeld == ""
    StrCpy $RestoreHeld $Held
  ${EndIf}
  StrCpy $Held $R3
FunctionEnd

; Calls the function at address $R7 with $R9 set to each file the previous
; version installed in its install folder, as a path relative to it, from
; the list sealed into its package (artifact-manifest.json, one file a line
; below "files"). Its bundle moves whole, so its files are left out. A name
; that a package could not hold (an escape, a parent, a drive) is skipped,
; as is everything when the list is missing: then only the files this
; version installs move aside, and a file only the previous version had
; stays.
Function ForEachPreviousFile
  ClearErrors
  FileOpen $R4 "$PLUGINSDIR\artifact-manifest.json" r
  ${If} ${Errors}
    Return
  ${EndIf}
  StrCpy $R5 0
  ${Do}
    ClearErrors
    FileRead $R4 $R6
    ${If} ${Errors}
      ${ExitDo}
    ${EndIf}
    ${TrimNewLines} "$R6" $R6
    ${If} $R5 == 0
      ${If} $R6 == '  "files": {'
        StrCpy $R5 1
      ${EndIf}
      ${Continue}
    ${EndIf}
    StrCpy $R9 $R6 5
    ${If} $R9 != '    "'
      ${ExitDo}
    ${EndIf}
    ClearErrors
    ${WordFind} "$R6" '"' "E+2" $R9
    ${If} ${Errors}
      ${Continue}
    ${EndIf}
    StrCpy $R6 $R9 5
    ${If} $R6 == "VST3/"
      ${Continue}
    ${EndIf}
    StrCpy $R6 $R9 1
    ${If} $R6 == "/"
      ${Continue}
    ${EndIf}
    ClearErrors
    ${WordFind} "$R9" "\" "E+1" $R6
    ${IfNot} ${Errors}
      ${Continue}
    ${EndIf}
    ${WordFind} "$R9" ":" "E+1" $R6
    ${IfNot} ${Errors}
      ${Continue}
    ${EndIf}
    ${WordFind} "$R9" ".." "E+1" $R6
    ${IfNot} ${Errors}
      ${Continue}
    ${EndIf}
    ${WordReplace} "$R9" "/" "\" "+" $R9
    Call $R7
  ${Loop}
  FileClose $R4
FunctionEnd

; Moves the previous version's own files aside: those its list names, its
; uninstaller, the one REL-54 moved aside, and the list itself.
Function MovePreviousFilesAside
  Delete "$PLUGINSDIR\artifact-manifest.json"
  ${If} ${FileExists} "$PreviousInstallDir\artifact-manifest.json"
    CopyFiles /SILENT "$PreviousInstallDir\artifact-manifest.json" "$PLUGINSDIR"
  ${Else}
    DetailPrint "$PreviousInstallDir has no artifact-manifest.json listing the previous version's files, so files only that version had stay."
  ${EndIf}
  GetFunctionAddress $R7 MovePreviousFileAside
  Call ForEachPreviousFile
  ${If} $Held != ""
    Return
  ${EndIf}
  StrCpy $R9 "Uninstall.exe"
  Call MovePreviousFileAside
  StrCpy $R9 "Uninstall-previous.exe"
  Call MovePreviousFileAside
  StrCpy $R9 "artifact-manifest.json"
  Call MovePreviousFileAside
FunctionEnd
Function MovePreviousFileAside
  ${If} $Held == ""
  ${AndIf} ${FileExists} "$PreviousInstallDir\$R9"
    StrCpy $R0 "$PreviousInstallDir\$R9"
    StrCpy $R1 "$AsidePrevious\$R9"
    Call MoveAside
  ${EndIf}
FunctionEnd

; After the upgrade: each folder above a previous version's file that is
; left empty, up to its install folder.
Function RemovePreviousFolder
  ${GetParent} "$PreviousInstallDir\$R9" $R0
  StrLen $R1 $PreviousInstallDir
  ${Do}
    StrLen $R2 $R0
    ${If} $R2 <= $R1
      ${ExitDo}
    ${EndIf}
    RMDir "$R0"
    ${GetParent} "$R0" $R0
  ${Loop}
FunctionEnd

; The staging folders, after a step before the swap failed.
Function RemoveStaging
  RMDir /r "${CONVOLVER_SETUP_COMMON}\new"
  RMDir "${CONVOLVER_SETUP_COMMON}"
  RMDir /r "$StageInstall"
  RMDir "$INSTDIR\${CONVOLVER_SETUP}"
  ${If} $INSTDIR != $PreviousInstallDir
    RMDir "$INSTDIR"
  ${EndIf}
FunctionEnd

; The bundle: if the installed one was moved aside, the new one (if it
; moved in) goes to the discard folder and the installed one back into
; place. Nothing is deleted until both moves have happened.
Function RestoreBundle
  ${IfNot} ${FileExists} "$AsideBundle\*.*"
    Return
  ${EndIf}
  ${If} ${FileExists} "${CONVOLVER_COMMON_BUNDLE}"
    StrCpy $R0 "${CONVOLVER_COMMON_BUNDLE}"
    StrCpy $R1 "${CONVOLVER_SETUP_COMMON}\discard\Convolver.vst3"
    Call MoveBack
    ${If} $RestoreHeld != ""
      Return
    ${EndIf}
  ${EndIf}
  StrCpy $R0 $AsideBundle
  StrCpy $R1 "${CONVOLVER_COMMON_BUNDLE}"
  Call MoveBack
FunctionEnd

; Every file below $ListAside goes back to the same place below $ListHome.
; A file at that place, which the interrupted swap moved in, first goes to
; the discard folder beside it; if it cannot, the set-aside file stays
; where it is, and nothing is deleted. The files are listed first, as
; moving them while Locate walks the folder could skip some.
Function RestoreSetAside
  ${IfNot} ${FileExists} "$ListAside\*.*"
    Return
  ${EndIf}
  FileOpen $ListFile "$PLUGINSDIR\set-aside.txt" w
  FileWriteUTF16LE /BOM $ListFile ""
  ${Locate} "$ListAside" "/L=F" "ListSetAsideFile"
  FileClose $ListFile
  StrLen $R5 "$ListAside\"
  FileOpen $ListFile "$PLUGINSDIR\set-aside.txt" r
  ${Do}
    ClearErrors
    FileReadUTF16LE $ListFile $R4
    ${If} ${Errors}
      ${ExitDo}
    ${EndIf}
    ${TrimNewLines} "$R4" $R4
    ${If} $R4 == ""
      ${Continue}
    ${EndIf}
    StrCpy $R6 $R4 "" $R5
    ${If} ${FileExists} "$ListHome\$R6"
      StrCpy $R7 $RestoreHeld
      StrCpy $RestoreHeld ""
      StrCpy $R0 "$ListHome\$R6"
      StrCpy $R1 "$ListHome\${CONVOLVER_SETUP}\discard\$R6"
      Call MoveBack
      ${If} $RestoreHeld != ""
        ${If} $R7 == ""
          StrCpy $R7 $RestoreHeld
        ${EndIf}
        StrCpy $RestoreHeld $R7
        ${Continue}
      ${EndIf}
      StrCpy $RestoreHeld $R7
    ${EndIf}
    StrCpy $R0 $R4
    StrCpy $R1 "$ListHome\$R6"
    Call MoveBack
  ${Loop}
  FileClose $ListFile
FunctionEnd
Function ListSetAsideFile
  FileWriteUTF16LE $ListFile "$R9$\r$\n"
  Push "continue"
FunctionEnd

; Undo the swap: the new files go back to staging, and the previous
; version's files back into place. Then the staging folders go, unless
; something could not be put back: the record stays for the next run.
Function Restore
  SetOutPath "$PLUGINSDIR"
  StrCpy $RestoreHeld ""
  !include "${GENERATED}\unplace-files.nsh"
  Call RestoreBundle
  StrCpy $ListAside $AsideInstall
  StrCpy $ListHome $INSTDIR
  Call RestoreSetAside
  ${If} $AsidePrevious != $AsideInstall
    StrCpy $ListAside $AsidePrevious
    StrCpy $ListHome $PreviousInstallDir
    Call RestoreSetAside
  ${EndIf}
  ${If} $RestoreHeld == ""
    Delete "${CONVOLVER_UPGRADE_RECORD}"
    RMDir /r "${CONVOLVER_SETUP_COMMON}"
    RMDir /r "$INSTDIR\${CONVOLVER_SETUP}"
    ${If} $PreviousInstallDir != ""
      RMDir /r "$PreviousInstallDir\${CONVOLVER_SETUP}"
    ${EndIf}
    ${If} $INSTDIR != $PreviousInstallDir
      RMDir "$INSTDIR"
    ${EndIf}
  ${EndIf}
FunctionEnd

; Before staging: if a run was interrupted (its record is still there),
; put back what it moved aside, from the folders it recorded (this run's
; and the recorded installation's, if the record cannot be read), moving
; what it had moved in to the discard folders. Then remove what any
; earlier run left, such as files Windows held when a finished run tried
; to delete them; if anything is left, stop before changing anything, as
; this run's moves need those folders empty.
Function FinishInterruptedRun
  ${If} ${FileExists} "${CONVOLVER_UPGRADE_RECORD}"
    StrCpy $1 ""
    StrCpy $2 ""
    ClearErrors
    FileOpen $0 "${CONVOLVER_UPGRADE_RECORD}" r
    ${IfNot} ${Errors}
      FileReadUTF16LE $0 $1
      FileReadUTF16LE $0 $2
      FileClose $0
    ${EndIf}
    ${TrimNewLines} "$1" $1
    ${TrimNewLines} "$2" $2
    ${If} $1 == ""
      StrCpy $1 $INSTDIR
    ${EndIf}
    ${If} $2 == ""
      StrCpy $2 $PreviousInstallDir
    ${EndIf}
    DetailPrint "An earlier setup was interrupted; putting back the files it moved aside."
    StrCpy $RestoreHeld ""
    Call RestoreBundle
    StrCpy $ListAside "$1\${CONVOLVER_SETUP}\previous"
    StrCpy $ListHome $1
    Call RestoreSetAside
    ${If} $2 != ""
    ${AndIf} $2 != $1
      StrCpy $ListAside "$2\${CONVOLVER_SETUP}\previous"
      StrCpy $ListHome $2
      Call RestoreSetAside
    ${EndIf}
    ${If} $RestoreHeld != ""
      MessageBox MB_ICONSTOP "Convolver ${CONVOLVER_VERSION} was not installed. An earlier setup was interrupted, and the files it moved aside could not all be put back, because Windows is using:$\r$\n$RestoreHeld$\r$\nClose your plug-in hosts, or restart Windows, and run this setup again: it puts back the rest first." /SD IDOK
      SetErrorLevel 1
      Abort
    ${EndIf}
    RMDir /r "$1\${CONVOLVER_SETUP}"
    ${If} $2 != ""
      RMDir /r "$2\${CONVOLVER_SETUP}"
    ${EndIf}
    Delete "${CONVOLVER_UPGRADE_RECORD}"
  ${EndIf}
  RMDir /r "${CONVOLVER_SETUP_COMMON}"
  RMDir /r "$INSTDIR\${CONVOLVER_SETUP}"
  ${If} $PreviousInstallDir != ""
    RMDir /r "$PreviousInstallDir\${CONVOLVER_SETUP}"
  ${EndIf}
  StrCpy $0 ""
  ${If} ${FileExists} "${CONVOLVER_SETUP_COMMON}"
    StrCpy $0 "${CONVOLVER_SETUP_COMMON}"
  ${ElseIf} ${FileExists} "$INSTDIR\${CONVOLVER_SETUP}"
    StrCpy $0 "$INSTDIR\${CONVOLVER_SETUP}"
  ${ElseIf} $PreviousInstallDir != ""
  ${AndIf} ${FileExists} "$PreviousInstallDir\${CONVOLVER_SETUP}"
    StrCpy $0 "$PreviousInstallDir\${CONVOLVER_SETUP}"
  ${EndIf}
  ${If} $0 != ""
    MessageBox MB_ICONSTOP "Convolver ${CONVOLVER_VERSION} was not installed, and nothing was changed. Windows is still using a file that an earlier setup could not delete, in:$\r$\n$0$\r$\nRestart Windows, which deletes it, and run this setup again." /SD IDOK
    SetErrorLevel 1
    Abort
  ${EndIf}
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
  ; REL-55: an upgrade never runs the previous version's uninstaller, which
  ; deletes file by file and stops at the first one a host holds, leaving
  ; neither version whole. Instead:
  ; 1. Finish what an interrupted run left (FinishInterruptedRun).
  ; 2. Stage: write every new file into a staging folder on the same drive
  ;    as where it goes.
  ; 3. Check: every staged file is there, and moduleinfo.json reads as this
  ;    version.
  ; 4. Swap: move the installed bundle aside whole and the new one in, then
  ;    the previous version's own files (the list in its
  ;    artifact-manifest.json) and anything else at a new file's place
  ;    aside, and the new files in. Each move is a rename, which either
  ;    happens or changes nothing, and Windows refuses it for a file in use.
  ;    Files of the user's own in the install folder stay where they are.
  ; 5. Commit: write the registry, then delete what was moved aside.
  ; If any move in step 4 fails, everything moved goes back (Restore), so
  ; the previous version is still installed and works.
  StrCpy $StageBundle "${CONVOLVER_SETUP_COMMON}\new\Convolver.vst3"
  StrCpy $AsideBundle "${CONVOLVER_SETUP_COMMON}\previous\Convolver.vst3"
  StrCpy $StageInstall "$INSTDIR\${CONVOLVER_SETUP}\new"
  StrCpy $AsideInstall "$INSTDIR\${CONVOLVER_SETUP}\previous"
  ${If} $PreviousInstallDir == ""
    StrCpy $AsidePrevious $AsideInstall
  ${Else}
    StrCpy $AsidePrevious "$PreviousInstallDir\${CONVOLVER_SETUP}\previous"
  ${EndIf}
  Call FinishInterruptedRun

  DetailPrint "Writing Convolver ${CONVOLVER_VERSION} beside the installed files."
  ClearErrors
  CreateDirectory "$StageInstall"
  WriteUninstaller "$StageInstall\Uninstall.exe"
  !include "${GENERATED}\stage-files.nsh"
  ${If} ${Errors}
    SetOutPath "$PLUGINSDIR"
    Call RemoveStaging
    MessageBox MB_ICONSTOP "Convolver ${CONVOLVER_VERSION} was not installed, and nothing was changed. Its files could not all be written to $StageInstall and $StageBundle. Check that both drives have space and that nothing else is writing there, then run this setup again." /SD IDOK
    SetErrorLevel 1
    Abort
  ${EndIf}
  StrCpy $Held ""
  !include "${GENERATED}\check-files.nsh"
  ${If} $Held == ""
    nsExec::ExecToStack '"$PLUGINSDIR\moduleinfo-reader.exe" "$StageBundle\Contents\Resources\moduleinfo.json" ${CONVOLVER_PROCESSOR_CID}'
    Pop $1
    Pop $2
    ${If} $1 != 0
    ${OrIf} $2 != "${CONVOLVER_VERSION}"
      StrCpy $Held "$StageBundle\Contents\Resources\moduleinfo.json"
    ${EndIf}
  ${EndIf}
  ; The working folder must not be one that moves.
  SetOutPath "$PLUGINSDIR"
  ${If} $Held != ""
    Call RemoveStaging
    MessageBox MB_ICONSTOP "Convolver ${CONVOLVER_VERSION} was not installed, and nothing was changed. A file it wrote is missing or does not read as version ${CONVOLVER_VERSION}:$\r$\n$Held$\r$\nDownload the installer again and run it." /SD IDOK
    SetErrorLevel 1
    Abort
  ${EndIf}

  ; A record of the run, so that if it is interrupted, the next one puts
  ; the previous version back (FinishInterruptedRun). It goes once the
  ; registry names this version.
  ; It must be on the disk before the first move, which a power cut could
  ; otherwise keep while losing the record.
  ClearErrors
  FileOpen $0 "${CONVOLVER_UPGRADE_RECORD}" w
  FileWriteUTF16LE /BOM $0 "$INSTDIR$\r$\n$PreviousInstallDir$\r$\n"
  System::Call 'kernel32::FlushFileBuffers(p r0) i .r1'
  FileClose $0
  ${If} $1 == 0
    SetErrors
  ${EndIf}
  ${If} ${Errors}
    Call RemoveStaging
    MessageBox MB_ICONSTOP "Convolver ${CONVOLVER_VERSION} was not installed, and nothing was changed. It could not write ${CONVOLVER_UPGRADE_RECORD}. Run this setup again." /SD IDOK
    SetErrorLevel 1
    Abort
  ${EndIf}
  DetailPrint "Moving the installed files aside and the new ones into place."
  StrCpy $Held ""
  ${If} ${FileExists} "${CONVOLVER_COMMON_BUNDLE}\*.*"
    StrCpy $R0 "${CONVOLVER_COMMON_BUNDLE}"
    StrCpy $R1 $AsideBundle
    Call MoveAside
    StrCmp $Held "" 0 swap_failed
  ${EndIf}
  StrCpy $R0 $StageBundle
  StrCpy $R1 "${CONVOLVER_COMMON_BUNDLE}"
  Call MoveAside
  StrCmp $Held "" 0 swap_failed
  ${If} $PreviousInstallDir != ""
    Call MovePreviousFilesAside
    StrCmp $Held "" 0 swap_failed
  ${EndIf}
  !include "${GENERATED}\place-files.nsh"

  WriteRegStr HKLM "Software\Convolver" "InstallDir" "$INSTDIR"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\Convolver" "DisplayName" "${CONVOLVER_DISPLAY_NAME}"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\Convolver" "DisplayVersion" "${CONVOLVER_VERSION}"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\Convolver" "UninstallString" '"$INSTDIR\Uninstall.exe"'
  Delete "${CONVOLVER_UPGRADE_RECORD}"
  ; What Windows still holds, such as an uninstaller x64 emulation keeps
  ; mapped (REL-54), goes at the next restart.
  RMDir /r /REBOOTOK "${CONVOLVER_SETUP_COMMON}"
  RMDir /r /REBOOTOK "$INSTDIR\${CONVOLVER_SETUP}"
  ${If} $PreviousInstallDir != ""
  ${AndIf} $PreviousInstallDir != $INSTDIR
    RMDir /r /REBOOTOK "$PreviousInstallDir\${CONVOLVER_SETUP}"
  ${EndIf}
  ${If} $PreviousInstallDir != ""
    GetFunctionAddress $R7 RemovePreviousFolder
    Call ForEachPreviousFile
    ${If} $PreviousInstallDir != $INSTDIR
      RMDir /REBOOTOK "$PreviousInstallDir"
    ${EndIf}
  ${EndIf}
  SetOutPath "$INSTDIR"
  Return

  swap_failed:
  DetailPrint "Could not move $Held; moving everything back."
  Call Restore
  ${If} $RestoreHeld != ""
    MessageBox MB_ICONSTOP "Convolver ${CONVOLVER_VERSION} was not installed. Windows is using this file, so it could not be moved:$\r$\n$Held$\r$\nThe files moved aside could not all be put back either, because Windows is using:$\r$\n$RestoreHeld$\r$\nRestart Windows and run this setup again: it puts back the installed version first." /SD IDOK
  ${ElseIf} $PreviousVersion != ""
    MessageBox MB_ICONSTOP "Convolver ${CONVOLVER_VERSION} was not installed. Convolver $PreviousVersion is still installed and works. Windows is using this file, so it could not be moved:$\r$\n$Held$\r$\nClose your plug-in hosts, or restart Windows, and run this setup again." /SD IDOK
  ${Else}
    MessageBox MB_ICONSTOP "Convolver ${CONVOLVER_VERSION} was not installed, and nothing was changed. Windows is using this file, so it could not be moved:$\r$\n$Held$\r$\nClose your plug-in hosts, or restart Windows, and run this setup again." /SD IDOK
  ${EndIf}
  SetErrorLevel 1
  Abort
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
    ${Case2} "move" "failed"
      MessageBox MB_ICONEXCLAMATION "Hosts will keep using Convolver $UserCopyVersion in your account's VST3 folder, not ${CONVOLVER_VERSION}. Close your hosts and delete it to use ${CONVOLVER_VERSION}:$\r$\n$UserCopy" /SD IDOK
  ${EndSelect}
SectionEnd

; REL-34: the installation replaces a Convolver.vst3 already in the
; all-users VST3 folder whole (SecMain moves it aside), as an upgrade must, so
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
  ; REL-55: what an upgrade could not yet delete, which Windows held.
  RMDir /r "$INSTDIR\${CONVOLVER_SETUP}"
  RMDir /r "${CONVOLVER_SETUP_COMMON}"
  RMDir "$INSTDIR"
  DeleteRegKey HKLM "Software\Convolver"
  DeleteRegKey HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\Convolver"
SectionEnd
