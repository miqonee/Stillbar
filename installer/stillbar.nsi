; Match the x64 payload on NSIS installations with native x64 stubs.
!if /FileExists "${NSISDIR}\Stubs\lzma_solid-amd64-unicode"
    Target amd64-unicode
!endif
Unicode true
ManifestSupportedOS all
RequestExecutionLevel user
SetCompressor /SOLID lzma
SetCompressorDictSize 8
!include "MUI2.nsh"
!include "FileFunc.nsh"
!include "x64.nsh"
!include "WinVer.nsh"
!include "nsDialogs.nsh"
!define UNINSTALL_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\Stillbar"
!define MUI_ICON "${ICON}"
!define MUI_UNICON "${ICON}"
Name "Stillbar"
Caption "Stillbar ${VERSION}"
OutFile "${OUTFILE}"
InstallDir "$LOCALAPPDATA\Programs\Stillbar"
VIProductVersion "${VERSION}.0"
VIAddVersionKey ProductName "Stillbar"
VIAddVersionKey FileDescription "Установка Stillbar для Windows 11"
VIAddVersionKey FileVersion "${VERSION}"
VIAddVersionKey ProductVersion "${VERSION}"
VIAddVersionKey LegalCopyright "Stillbar contributors"
BrandingText "Stillbar  ${VERSION}"
ShowInstDetails nevershow
AutoCloseWindow true
Var Browser
Var BrowserOption
Var Updating
Var Stage
Var Backup
Var Portable
Var Relaunch
Var ErrorText
Var PathCaption
Var PathText

Page custom Options OptionsLeave
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "Russian"

Function Options
    !insertmacro MUI_HEADER_TEXT "Установка Stillbar" "Медиаплеер на панели задач Windows 11"
    nsDialogs::Create 1018
    Pop $0
    ${If} $0 == error
        Abort
    ${EndIf}
    ${NSD_CreateLabel} 0 5u 100% 15u "Папка программы · Нажмите на путь, чтобы скопировать"
    Pop $PathCaption
    ${NSD_CreateLink} 0 22u 100% 26u "$INSTDIR"
    Pop $0
    ${NSD_OnClick} $0 CopyInstallPath
    ${NSD_CreateText} 0 0 1u 1u "$INSTDIR"
    Pop $PathText
    ShowWindow $PathText ${SW_HIDE}
    ${NSD_CreateCheckbox} 0 51u 100% 15u "Подготовить Stillbar Media для Яндекс Браузера"
    Pop $BrowserOption
    ${If} $Browser == 1
        ${NSD_Check} $BrowserOption
    ${EndIf}
    ${NSD_CreateLabel} 10u 72u 95% 44u "В комплекте уже есть расширение и компонент связи. После установки Stillbar покажет, как добавить папку в Яндекс в режиме разработчика."
    Pop $0
    ${NSD_CreateLabel} 0 121u 100% 20u "Для других браузеров с медиасессиями Windows расширение не требуется."
    Pop $0
    nsDialogs::Show
FunctionEnd

Function CopyInstallPath
    Pop $0
    System::Call 'user32::GetClipboardSequenceNumber() i.r1'
    SendMessage $PathText ${EM_SETSEL} 0 -1
    SendMessage $PathText ${WM_COPY} 0 0
    System::Call 'user32::GetClipboardSequenceNumber() i.r2'
    ${If} $1 != $2
        ${NSD_SetText} $PathCaption "Путь к папке программы скопирован."
    ${Else}
        ${NSD_SetText} $PathCaption "Не удалось скопировать путь. Нажмите ещё раз."
    ${EndIf}
FunctionEnd

Function OptionsLeave
    ${NSD_GetState} $BrowserOption $Browser
FunctionEnd

Function .onInit
    SetShellVarContext current
    SetRegView 64
    StrCpy $Browser 1
    StrCpy $Portable 0
    StrCpy $Relaunch 0
    ${IfNot} ${IsNativeAMD64}
    ${OrIfNot} ${AtLeastWin11}
        MessageBox MB_ICONSTOP "Требуется Windows 11 x64." /SD IDOK
        SetErrorLevel 7
        Abort
    ${EndIf}
    ${GetParameters} $0
    ${GetOptions} $0 "/UPDATE=" $Updating
    ${If} $Updating != ""
        ${If} $Updating != "active"
        ${AndIf} $Updating != "inactive"
            SetErrorLevel 8
            Abort
        ${EndIf}
        ${GetOptions} $0 "/WAITPID=" $1
        ${If} $1 != ""
            StrCpy $Relaunch 1
            System::Call 'kernel32::OpenProcess(i 0x100000, i 0, i r1) p.r2'
            ${If} $2 != 0
                System::Call 'kernel32::WaitForSingleObject(p r2, i 20000) i.r3'
                System::Call 'kernel32::CloseHandle(p r2)'
                ${If} $3 != 0
                    SetErrorLevel 9
                    Abort
                ${EndIf}
            ${EndIf}
        ${EndIf}
        IfFileExists "$INSTDIR\Stillbar.exe" +3
            SetErrorLevel 10
            Abort
        ReadRegStr $0 HKCU "${UNINSTALL_KEY}" "InstallLocation"
        ${If} $0 != $INSTDIR
            StrCpy $Portable 1
        ${EndIf}
    ${EndIf}
    ${If} $Portable == 0
        ReadRegStr $0 HKCU "${UNINSTALL_KEY}" "InstallLocation"
        ${If} $0 == $INSTDIR
            ReadRegStr $1 HKCU "Software\Chromium\NativeMessagingHosts\org.stillbar.media" ""
            ${If} $1 == ""
                StrCpy $Browser 0
            ${EndIf}
        ${EndIf}
        FindWindow $0 "Stillbar.Settings"
        ${If} $0 != 0
            MessageBox MB_ICONEXCLAMATION "Завершите Stillbar кнопкой «Завершить работу» и повторите установку." /SD IDOK
            SetErrorLevel 11
            Abort
        ${EndIf}
    ${EndIf}
FunctionEnd

; Every operation is restricted to the shipped files. In particular settings.ini
; and other user files must stay in place on install, upgrade and uninstall.
!macro Payload Action
    !insertmacro ${Action} "Stillbar.exe"
    !insertmacro ${Action} "Stillbar.Core.dll"
    !insertmacro ${Action} "Stillbar.BrowserHost.exe"
    !insertmacro ${Action} "browser-extension\background.js"
    !insertmacro ${Action} "browser-extension\content.js"
    !insertmacro ${Action} "browser-extension\page.js"
    !insertmacro ${Action} "browser-extension\manifest.json"
    !insertmacro ${Action} "browser-extension\popup.html"
    !insertmacro ${Action} "browser-extension\popup.js"
    !insertmacro ${Action} "browser-extension\icon128.png"
    !insertmacro ${Action} "LICENSE"
    !insertmacro ${Action} "README.md"
    !insertmacro ${Action} "README.ru.md"
!macroend
!macro Extract FileName
    File "/oname=${FileName}" "${PAYLOAD}\${FileName}"
!macroend
!macro Install FileName
    ClearErrors
    ${If} ${FileExists} "$INSTDIR\${FileName}"
        Rename "$INSTDIR\${FileName}" "$Backup\${FileName}"
        IfErrors rollback
    ${EndIf}
    Rename "$Stage\${FileName}" "$INSTDIR\${FileName}"
    IfErrors rollback
!macroend
!macro Restore FileName
    ${IfNot} ${FileExists} "$Stage\${FileName}"
        Delete "$INSTDIR\${FileName}"
    ${EndIf}
    ${If} ${FileExists} "$Backup\${FileName}"
        ClearErrors
        Rename "$Backup\${FileName}" "$INSTDIR\${FileName}"
        IfErrors restoreFailed
    ${EndIf}
!macroend
!macro Remove FileName
    Delete "$INSTDIR\${FileName}"
!macroend
!macro Cleanup FileName
    Delete "$Stage\${FileName}"
    Delete "$Backup\${FileName}"
!macroend

Function Cleanup
    Delete "$Stage\settings.snapshot"
    !insertmacro Payload Cleanup
    !insertmacro Cleanup "Uninstall.exe"
    RMDir "$Stage\browser-extension"
    RMDir "$Backup\browser-extension"
    RMDir "$Backup"
    RMDir "$Stage"
FunctionEnd

Section "Stillbar"
    StrCpy $ErrorText "Не удалось подготовить файлы. Проверьте свободное место и права записи."
    ClearErrors
    SetOutPath "$INSTDIR"
    IfErrors failed
    GetTempFileName $Stage "$INSTDIR"
    IfErrors failed
    Delete "$Stage"
    StrCpy $Backup "$Stage\previous"
    CreateDirectory "$Backup\browser-extension"
    CreateDirectory "$Stage\browser-extension"
    CreateDirectory "$INSTDIR\browser-extension"
    IfErrors stageFailed
    SetOutPath "$Stage"
    IfErrors stageFailed
    SetOverwrite on
    !insertmacro Payload Extract
    IfErrors stageFailed
    ${If} $Portable == 0
        WriteUninstaller "$Stage\Uninstall.exe"
    ${EndIf}
    IfErrors stageFailed
    SetOutPath "$INSTDIR"
    IfErrors stageFailed
    ; Preserve the original INI, including unknown keys, before touching the binaries.
    ${If} ${FileExists} "$INSTDIR\settings.ini"
        StrCpy $ErrorText "Не удалось создать резервную копию настроек. Файлы программы не изменены."
        System::Call 'kernel32::CopyFileW(w "$INSTDIR\settings.ini", w "$Stage\settings.snapshot", i 1) i.r0'
        StrCmp $0 0 stageFailed
        SetFileAttributes "$Stage\settings.snapshot" NORMAL
        System::Call 'kernel32::MoveFileExW(w "$Stage\settings.snapshot", w "$INSTDIR\settings.before-update.ini", i 9) i.r0'
        StrCmp $0 0 stageFailed
    ${EndIf}
    StrCpy $ErrorText "Один из файлов Stillbar занят. Закройте программу и повторите установку."
    !insertmacro Payload Install
    ${If} $Portable == 0
        !insertmacro Install "Uninstall.exe"
    ${EndIf}
    StrCpy $ErrorText "Не удалось подготовить подключение браузера."
    StrCpy $0 0
    ClearErrors
    ${If} $Updating != ""
    ${OrIf} $Browser != 1
        ExecWait '"$INSTDIR\Stillbar.exe" --refresh-browser' $0
    ${Else}
        ExecWait '"$INSTDIR\Stillbar.exe" --prepare-browser' $0
    ${EndIf}
    IfErrors rollback
    StrCmp $0 0 +2
        Goto rollback
    ${If} $Portable == 0
        CreateShortcut "$SMPROGRAMS\Stillbar.lnk" "$INSTDIR\Stillbar.exe"
        WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayName" "Stillbar"
        WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayVersion" "${VERSION}"
        WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayIcon" "$INSTDIR\Stillbar.exe"
        WriteRegStr HKCU "${UNINSTALL_KEY}" "InstallLocation" "$INSTDIR"
        WriteRegStr HKCU "${UNINSTALL_KEY}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
        WriteRegDWORD HKCU "${UNINSTALL_KEY}" "NoModify" 1
        WriteRegDWORD HKCU "${UNINSTALL_KEY}" "NoRepair" 1
    ${EndIf}
    Call Cleanup
    ClearErrors
    ${If} $Relaunch == 1
        Exec '"$INSTDIR\Stillbar.exe" --updated-$Updating'
        IfErrors relaunchFailed
    ${ElseIfNot} ${Silent}
        ${If} $Browser == 1
            Exec '"$INSTDIR\Stillbar.exe" --browsers'
        ${Else}
            Exec '"$INSTDIR\Stillbar.exe"'
        ${EndIf}
    ${EndIf}
    Goto done
relaunchFailed:
    StrCpy $ErrorText "Обновление установлено. Откройте Stillbar вручную."
    Goto failed
stageFailed:
    SetOutPath "$INSTDIR"
    Call Cleanup
    Goto resumePrevious
rollback:
    !insertmacro Payload Restore
    ${If} $Portable == 0
        !insertmacro Restore "Uninstall.exe"
    ${EndIf}
    Call Cleanup
resumePrevious:
    ${If} $Relaunch == 1
        ${If} $Updating == "active"
            Exec '"$INSTDIR\Stillbar.exe" --background'
        ${Else}
            Exec '"$INSTDIR\Stillbar.exe"'
        ${EndIf}
    ${EndIf}
    Goto failed
restoreFailed:
    StrCpy $ErrorText "Не удалось восстановить файлы. Предыдущая копия находится в $Backup"
failed:
    SetErrorLevel 12
    ${If} $Relaunch == 1
        MessageBox MB_ICONSTOP "$ErrorText"
    ${Else}
        MessageBox MB_ICONSTOP "$ErrorText" /SD IDOK
    ${EndIf}
    Abort
done:
SectionEnd

Function un.onInit
    SetShellVarContext current
    SetRegView 64
    ReadRegStr $0 HKCU "${UNINSTALL_KEY}" "InstallLocation"
    ${If} $0 != $INSTDIR
        SetErrorLevel 10
        Abort
    ${EndIf}
    FindWindow $0 "Stillbar.Settings"
    ${If} $0 != 0
        MessageBox MB_ICONEXCLAMATION "Завершите Stillbar кнопкой «Завершить работу» и повторите удаление." /SD IDOK
        SetErrorLevel 11
        Abort
    ${EndIf}
FunctionEnd

Section "Uninstall"
    ClearErrors
    ExecWait '"$INSTDIR\Stillbar.exe" --uninstall' $0
    ${If} ${Errors}
    ${OrIf} $0 != 0
        SetErrorLevel 12
        Abort
    ${EndIf}
    !insertmacro Payload Remove
    RMDir "$INSTDIR\browser-extension"
    Delete "$SMPROGRAMS\Stillbar.lnk"
    DeleteRegKey HKCU "${UNINSTALL_KEY}"
    Delete "$INSTDIR\Uninstall.exe"
    RMDir "$INSTDIR"
SectionEnd
