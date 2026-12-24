; Edition:
;;  24/12/2026 by Tsukini
;
; File Name:
;;  xstyle.nsi
;
; File Description:
;;  Windows installer of xstyle (NSIS): the files of the bundle, the folder added to the PATH of the machine,
;;  Add or remove programs, uninstaller
;;  makensis -DVERSION=x.y.z -DSOURCE=<bundle folder> -DFILES=<list.nsh> -DOUTFILE=<setup.exe> packaging/windows/xstyle.nsi

Unicode true
SetCompressor /SOLID lzma

!ifndef VERSION
    !define VERSION "0.0.0"
!endif
!ifndef SOURCE
    !error "SOURCE (folder of the bundle: xstyle.exe, LICENSE and licenses) is required"
!endif
!ifndef FILES
    !error "FILES (what the uninstaller removes, written by scripts/bundle_windows.sh) is required"
!endif
!ifndef OUTFILE
    !define OUTFILE "xstyle-windows-x64-setup.exe"
!endif
!define UNINSTALL_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\xstyle"
; The PATH stays a REG_EXPAND_SZ and is never read by NSIS (its strings are cut at 1024 characters)
!define ENVIRONMENT "HKLM:\SYSTEM\CurrentControlSet\Control\Session Manager\Environment"
!define READ_PATH "$$p = @((Get-Item '${ENVIRONMENT}').GetValue('Path', '', 'DoNotExpandEnvironmentNames') -split ';' -ne '' -ne '$INSTDIR')"
!define WRITE_PATH "Set-ItemProperty -Path '${ENVIRONMENT}' -Name Path -Type ExpandString -Value"

!include "MUI2.nsh"
!include "x64.nsh"
!include "FileFunc.nsh"

Name "xstyle ${VERSION}"
OutFile "${OUTFILE}"
InstallDir "$PROGRAMFILES64\xstyle"
RequestExecutionLevel admin
BrandingText "xstyle ${VERSION}"
VIProductVersion "${VERSION}.0"
VIAddVersionKey "ProductName" "xstyle"
VIAddVersionKey "ProductVersion" "${VERSION}"
VIAddVersionKey "FileVersion" "${VERSION}"
VIAddVersionKey "FileDescription" "xstyle installer"
VIAddVersionKey "CompanyName" "TsukiNi22"
VIAddVersionKey "LegalCopyright" "MIT"

!define MUI_ICON "${__FILEDIR__}\xstyle.ico"
!define MUI_UNICON "${__FILEDIR__}\xstyle.ico"
!define MUI_ABORTWARNING

!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_LICENSE "${SOURCE}\LICENSE"
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"
!insertmacro MUI_LANGUAGE "French"

Function .onInit
    ${IfNot} ${RunningX64}
        MessageBox MB_ICONSTOP "xstyle needs a 64 bits Windows." /SD IDOK
        Abort
    ${EndIf}
    SetRegView 64

    ; An update goes where the program is (InstallDirRegKey would read the 32 bits view); /D= still wins
    ${If} $INSTDIR == "$PROGRAMFILES64\xstyle"
        ReadRegStr $0 HKLM "Software\xstyle" "InstallDir"
        ${If} $0 != ""
            StrCpy $INSTDIR $0
        ${EndIf}
    ${EndIf}
FunctionEnd

Function un.onInit
    SetRegView 64
FunctionEnd

Section "xstyle"
    ; A folder of its own or an update: never mixed with files of something else
    ${DirState} "$INSTDIR" $0
    ${If} $0 == 1
    ${AndIfNot} ${FileExists} "$INSTDIR\xstyle.exe"
        MessageBox MB_ICONSTOP "$INSTDIR is not empty: choose a folder of its own for xstyle." /SD IDOK
        SetErrorLevel 2
        Abort
    ${EndIf}

    SetOutPath "$INSTDIR"
    File /r "${SOURCE}\*"
    File "/oname=xstyle.ico" "${__FILEDIR__}\xstyle.ico"
    WriteUninstaller "$INSTDIR\uninstall.exe"

    ; Add or remove programs
    WriteRegStr HKLM "Software\xstyle" "InstallDir" "$INSTDIR"
    WriteRegStr HKLM "${UNINSTALL_KEY}" "DisplayName" "xstyle"
    WriteRegStr HKLM "${UNINSTALL_KEY}" "DisplayVersion" "${VERSION}"
    WriteRegStr HKLM "${UNINSTALL_KEY}" "Publisher" "TsukiNi22"
    WriteRegStr HKLM "${UNINSTALL_KEY}" "URLInfoAbout" "https://github.com/TsukiNi22/xstyle"
    WriteRegStr HKLM "${UNINSTALL_KEY}" "DisplayIcon" "$INSTDIR\xstyle.ico"
    WriteRegStr HKLM "${UNINSTALL_KEY}" "InstallLocation" "$INSTDIR"
    WriteRegStr HKLM "${UNINSTALL_KEY}" "UninstallString" '"$INSTDIR\uninstall.exe"'
    WriteRegDWORD HKLM "${UNINSTALL_KEY}" "NoModify" 1
    WriteRegDWORD HKLM "${UNINSTALL_KEY}" "NoRepair" 1

    ; "xstyle" from any new terminal
    nsExec::ExecToLog `powershell -NoProfile -Command "${READ_PATH}; ${WRITE_PATH} (($$p + '$INSTDIR') -join ';')"`
    Pop $0
    SendMessage ${HWND_BROADCAST} ${WM_WININICHANGE} 0 "STR:Environment" /TIMEOUT=5000
SectionEnd

Section "Uninstall"
    nsExec::ExecToLog `powershell -NoProfile -Command "${READ_PATH}; ${WRITE_PATH} ($$p -join ';')"`
    Pop $0
    SendMessage ${HWND_BROADCAST} ${WM_WININICHANGE} 0 "STR:Environment" /TIMEOUT=5000
    ; Only what was installed, never "RMDir /r": the folder was chosen by the user and may hold other files
    !include "${FILES}"
    Delete "$INSTDIR\xstyle.ico"
    Delete "$INSTDIR\uninstall.exe"
    RMDir "$INSTDIR"
    DeleteRegKey HKLM "${UNINSTALL_KEY}"
    DeleteRegKey HKLM "Software\xstyle"
SectionEnd
