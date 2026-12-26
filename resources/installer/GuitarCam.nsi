; Copyright (C) 2026 Ruben
; SPDX-License-Identifier: AGPL-3.0-only

; The Windows installer, built by the gc_installer target (cmake/Installer.cmake) with NSIS:
;   makensis /DVERSION=<x.y.z> /DSTAGE=<installed app> /DFILES=<its file list> /DICON=<app icon>
;            /DNSIS_LICENSE=<NSIS COPYING> /DOUTFILE=<setup.exe>
;
; For the user who runs it, without administrator rights: always the same folder, so an update replaces the files in place
; and Windows remembers the permissions given to GuitarCam.exe. The settings and takes of the user are elsewhere and are
; never touched, neither by an update nor by the uninstaller.
; Silent use: GuitarCam-<version>-setup.exe /S, Uninstall.exe /S. Exit code 2 when GuitarCam is open and it cannot go on.

Unicode true
ManifestDPIAware true
; zlib: the stub then carries only NSIS's zlib/libpng licence.
SetCompressor /SOLID zlib
RequestExecutionLevel user

!define APP "GuitarCam"
!define UNINSTALL_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\${APP}"

Name "${APP} ${VERSION}"
OutFile "${OUTFILE}"
InstallDir "$LOCALAPPDATA\Programs\${APP}"
BrandingText "${APP} ${VERSION}"
ShowInstDetails nevershow
ShowUninstDetails nevershow

VIProductVersion "${VERSION}.0"
VIAddVersionKey "ProductName" "${APP}"
VIAddVersionKey "ProductVersion" "${VERSION}"
VIAddVersionKey "FileVersion" "${VERSION}"
VIAddVersionKey "FileDescription" "${APP} ${VERSION} setup"
VIAddVersionKey "LegalCopyright" "GNU AGPLv3"

!include "MUI2.nsh"

!define MUI_ICON "${ICON}"
!define MUI_UNICON "${ICON}"
!define MUI_ABORTWARNING
!define MUI_FINISHPAGE_RUN "$INSTDIR\${APP}.exe"
!define MUI_FINISHPAGE_RUN_TEXT "Open ${APP} now"

!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"

; Waits until GuitarCam is closed: a running program's files cannot be replaced. Silent: gives up with exit code 2.
!macro WaitUntilClosed un
Function ${un}WaitUntilClosed
    IfFileExists "$INSTDIR\${APP}.exe" 0 done
    retry:
        ClearErrors
        FileOpen $0 "$INSTDIR\${APP}.exe" a
        IfErrors 0 closed
        IfSilent 0 ask
            SetErrorLevel 2
            Quit
        ask:
            MessageBox MB_RETRYCANCEL|MB_ICONEXCLAMATION "${APP} is open. Close it, then choose Retry." IDRETRY retry
            Quit
    closed:
        FileClose $0
    done:
FunctionEnd
!macroend
!insertmacro WaitUntilClosed ""
!insertmacro WaitUntilClosed "un."

; Removes exactly the files this installer puts in the folder (the list is written when it is built), and the folders left
; empty: the folder may hold other files.
!macro RemoveAppFiles
    !include "${FILES}"
    Delete "$INSTDIR\licenses\NSIS-LICENSE.txt"
    RMDir "$INSTDIR\licenses"
!macroend

Section "Install"
    Call WaitUntilClosed
    ; An older version is removed by its own uninstaller, which knows its files.
    IfFileExists "$INSTDIR\Uninstall.exe" 0 +2
        ExecWait '"$INSTDIR\Uninstall.exe" /S _?=$INSTDIR'
    SetOutPath "$INSTDIR"
    File /r "${STAGE}\*.*"
    SetOutPath "$INSTDIR\licenses"
    File "/oname=NSIS-LICENSE.txt" "${NSIS_LICENSE}" ; the installer and Uninstall.exe are made with NSIS
    SetOutPath "$INSTDIR"
    WriteUninstaller "$INSTDIR\Uninstall.exe"

    CreateShortcut "$SMPROGRAMS\${APP}.lnk" "$INSTDIR\${APP}.exe"
    CreateShortcut "$DESKTOP\${APP}.lnk" "$INSTDIR\${APP}.exe"

    WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayName" "${APP}"
    WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayVersion" "${VERSION}"
    WriteRegStr HKCU "${UNINSTALL_KEY}" "Publisher" "${APP}"
    WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayIcon" "$INSTDIR\${APP}.exe"
    WriteRegStr HKCU "${UNINSTALL_KEY}" "InstallLocation" "$INSTDIR"
    WriteRegStr HKCU "${UNINSTALL_KEY}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
    WriteRegStr HKCU "${UNINSTALL_KEY}" "QuietUninstallString" '"$INSTDIR\Uninstall.exe" /S'
    WriteRegDWORD HKCU "${UNINSTALL_KEY}" "NoModify" 1
    WriteRegDWORD HKCU "${UNINSTALL_KEY}" "NoRepair" 1
SectionEnd

Section "Uninstall"
    Call un.WaitUntilClosed
    Delete "$SMPROGRAMS\${APP}.lnk"
    Delete "$DESKTOP\${APP}.lnk"
    !insertmacro RemoveAppFiles
    Delete "$INSTDIR\Uninstall.exe"
    RMDir "$INSTDIR" ; only when nothing else is left in it
    DeleteRegKey HKCU "${UNINSTALL_KEY}"
SectionEnd
