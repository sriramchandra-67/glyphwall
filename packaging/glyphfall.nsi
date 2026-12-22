Unicode true
RequestExecutionLevel user
ManifestDPIAware true
!include "LogicLib.nsh"
!include "FileFunc.nsh"
!include "WinVer.nsh"
!include "x64.nsh"

!define ProductKey "Software\Microsoft\Windows\CurrentVersion\Uninstall\Glyphfall"
!define RunKey "Software\Microsoft\Windows\CurrentVersion\Run"
!define Destination "$LOCALAPPDATA\Programs\Glyphfall"

Name "Glyphfall"
Caption "Glyphfall ${Version} Setup"
OutFile "${Output}"
InstallDir "${Destination}"
VIProductVersion "${Version}.0"
VIAddVersionKey "ProductName" "Glyphfall"
VIAddVersionKey "FileDescription" "Glyphfall x64 per-user installer"
VIAddVersionKey "FileVersion" "${Version}"
VIAddVersionKey "ProductVersion" "${Version}"
VIAddVersionKey "LegalCopyright" "Glyphfall contributors"
SetCompressor /SOLID lzma
ShowInstDetails show
ShowUninstDetails show

Page components
Page instfiles
UninstPage components
UninstPage instfiles
ComponentText "Install or update Glyphfall for this user. Setup will close this installation's running picker and wallpaper."
UninstallText "Remove Glyphfall and its sign-in entry. Your media files are kept."
UninstallCaption "Uninstall Glyphfall"

Var staging
Var previous
Var upgrading

!macro StopOwned
    ${If} ${FileExists} "$INSTDIR\glyphfall-gui.exe"
        ClearErrors
        ExecWait '"$INSTDIR\glyphfall-gui.exe" --shutdown' $0
        ${If} ${Errors}
        ${OrIf} $0 != 0
            MessageBox MB_OK|MB_ICONSTOP "Exit Glyphfall from the tray and try again. Its processes could not be closed safely." /SD IDOK
            Abort
        ${EndIf}
    ${EndIf}
!macroend

!macro Lock
    SetShellVarContext current
    SetRegView 64
    System::Call 'kernel32::CreateMutexW(p0, i0, w "Local\Glyphfall.Install") p.r0 ?e'
    Pop $1
    ${If} $0 == 0
    ${OrIf} $1 == 183
        MessageBox MB_OK|MB_ICONSTOP "Another Glyphfall setup is running." /SD IDOK
        Abort
    ${EndIf}
!macroend

Function .onInit
    !insertmacro Lock
    ReadRegStr $0 HKLM "Software\Microsoft\Windows NT\CurrentVersion" "CurrentBuildNumber"
    ${IfNot} ${RunningX64}
    ${OrIf} $0 < 19045
        MessageBox MB_OK|MB_ICONSTOP "Glyphfall requires Windows 10 22H2 or Windows 11 on x64." /SD IDOK
        Abort
    ${EndIf}
    StrCpy $INSTDIR "${Destination}"
    ${If} ${FileExists} "$INSTDIR\*.*"
        ReadRegStr $0 HKCU "${ProductKey}" "InstallLocation"
        ${If} $0 != "$INSTDIR"
            MessageBox MB_OK|MB_ICONSTOP "A different folder already exists at $INSTDIR. Move it before installing." /SD IDOK
            Abort
        ${EndIf}
    ${EndIf}
FunctionEnd

Section "Glyphfall ${Version} (x64)" Install
    SectionIn RO
    !insertmacro StopOwned
    ; Prepare the complete payload alongside the existing installation.
    ClearErrors
    CreateDirectory "$LOCALAPPDATA\Programs"
    IfErrors noStaging
    GetTempFileName $staging "$LOCALAPPDATA\Programs"
    IfErrors noStaging
    Delete "$staging"
    IfErrors noStaging
    SetOutPath "$staging"
    IfErrors noStaging
    File /r "${Stage}\*"
    IfErrors prepareFailed
    WriteUninstaller "$staging\Uninstall.exe"
    IfErrors prepareFailed
    SetOutPath "$LOCALAPPDATA\Programs"
    StrCpy $previous ""
    ${If} ${FileExists} "$INSTDIR\*.*"
        GetTempFileName $previous "$LOCALAPPDATA\Programs"
        IfErrors prepareFailed
        Delete "$previous"
        IfErrors prepareFailed
        Rename "$INSTDIR" "$previous"
        IfErrors prepareFailed
    ${EndIf}
    ClearErrors
    Rename "$staging" "$INSTDIR"
    ${If} ${Errors}
        ${If} $previous != ""
            Rename "$previous" "$INSTDIR"
        ${EndIf}
        Goto prepareFailed
    ${EndIf}
    SetOutPath "$INSTDIR"
    WriteRegStr HKCU "${ProductKey}" "DisplayName" "Glyphfall"
    WriteRegStr HKCU "${ProductKey}" "DisplayVersion" "${Version}"
    WriteRegStr HKCU "${ProductKey}" "Publisher" "Glyphfall contributors"
    WriteRegStr HKCU "${ProductKey}" "InstallLocation" "$INSTDIR"
    WriteRegStr HKCU "${ProductKey}" "DisplayIcon" "$INSTDIR\glyphfall-gui.exe"
    WriteRegStr HKCU "${ProductKey}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
    WriteRegStr HKCU "${ProductKey}" "QuietUninstallString" '"$INSTDIR\Uninstall.exe" /S'
    WriteRegDWORD HKCU "${ProductKey}" "NoModify" 1
    WriteRegDWORD HKCU "${ProductKey}" "NoRepair" 1
    CreateShortCut "$SMPROGRAMS\Glyphfall.lnk" "$INSTDIR\glyphfall-gui.exe"
    CreateShortCut "$SMPROGRAMS\Exit Glyphfall.lnk" "$INSTDIR\glyphfall-gui.exe" "--shutdown"
    ${If} ${Errors}
        MessageBox MB_OK|MB_ICONSTOP "Windows could not register the installation. Run setup again to repair it." /SD IDOK
        SetErrorLevel 1
    ${EndIf}
    ; Run the previous version's file list only. _?= must be last and unquoted.
    ${If} $previous != ""
        ${If} ${FileExists} "$previous\Uninstall.exe"
            ExecWait '"$previous\Uninstall.exe" /S /UPGRADE _?=$previous' $0
            ${If} $0 == 0
                Delete "$previous\Uninstall.exe"
                RMDir "$previous"
            ${EndIf}
        ${EndIf}
        ${If} ${FileExists} "$previous\*.*"
            DetailPrint "Previous files retained in $previous"
        ${EndIf}
    ${EndIf}
    Goto complete
prepareFailed:
    SetOutPath "$LOCALAPPDATA\Programs"
    StrCpy $INSTDIR "$staging"
    !include "${UninstallList}"
    Delete "$INSTDIR\Uninstall.exe"
    RMDir "$INSTDIR"
noStaging:
    MessageBox MB_OK|MB_ICONSTOP "Cannot install Glyphfall. Close open files, check disk space and retry." /SD IDOK
    Abort
complete:
SectionEnd

Function un.onInit
    SetRegView 64
    ${GetParameters} $0
    ClearErrors
    ${GetOptions} $0 "/UPGRADE" $1
    ${IfNot} ${Errors}
        StrCpy $upgrading 1
    ${Else}
        !insertmacro Lock
        StrCpy $INSTDIR "${Destination}"
        StrCpy $upgrading 0
    ${EndIf}
FunctionEnd

Section "un.Glyphfall"
    SectionIn RO
    ${If} $upgrading == 0
        !insertmacro StopOwned
    ${EndIf}
    SetOutPath "$TEMP"
    !include "${UninstallList}"
    ${If} $upgrading == 0
        ${If} ${FileExists} "$INSTDIR\glyphfall.exe"
        ${OrIf} ${FileExists} "$INSTDIR\glyphfall-gui.exe"
            MessageBox MB_OK|MB_ICONSTOP "Close Glyphfall and try uninstalling again." /SD IDOK
            Abort
        ${EndIf}
        ReadRegStr $0 HKCU "${RunKey}" "Glyphfall"
        ${If} $0 == '"$INSTDIR\glyphfall-gui.exe" --restore'
            DeleteRegValue HKCU "${RunKey}" "Glyphfall"
        ${EndIf}
        Delete "$SMPROGRAMS\Glyphfall.lnk"
        Delete "$SMPROGRAMS\Exit Glyphfall.lnk"
        DeleteRegKey HKCU "${ProductKey}"
        Delete "$INSTDIR\Uninstall.exe"
        RMDir "$INSTDIR"
    ${EndIf}
SectionEnd

Section /o "un.Remove personal settings and history"
    ${If} $upgrading == 0
        Delete "$LOCALAPPDATA\Glyphfall\config.json"
        Delete "$LOCALAPPDATA\Glyphfall\performance.json"
        Delete "$LOCALAPPDATA\Glyphfall\session.json"
        Delete "$LOCALAPPDATA\Glyphfall\playlist.json"
        Delete "$LOCALAPPDATA\Glyphfall\picker.json"
        RMDir "$LOCALAPPDATA\Glyphfall"
    ${EndIf}
SectionEnd
