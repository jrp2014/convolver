; SPDX-License-Identifier: GPL-2.0-or-later
Unicode true
!include "MUI2.nsh"
!include "x64.nsh"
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
!define MUI_ABORTWARNING
!insertmacro MUI_PAGE_WELCOME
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
FunctionEnd

Section "Convolver"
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

Section "Uninstall"
  SetRegView ${CONVOLVER_REGISTRY_VIEW}
  !include "${GENERATED}\uninstall-files.nsh"
  Delete "$INSTDIR\Uninstall.exe"
  RMDir "$INSTDIR"
  DeleteRegKey HKLM "Software\Convolver"
  DeleteRegKey HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\Convolver"
SectionEnd
