Unicode true
!include "MUI2.nsh"
!include "x64.nsh"
!include "LogicLib.nsh"
!ifndef PAYLOAD
 !define PAYLOAD "..\dist"
!endif
!define APP "Timesheet Generator"
!define KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\JesseEarl.TimesheetGenerator"
Name "${APP} 1.1"
OutFile "Timesheet-Generator-1.1.1-Setup.exe"
InstallDir "$LOCALAPPDATA\Programs\Timesheet Generator 1.1"
RequestExecutionLevel user
SetCompressor /SOLID lzma
BrandingText "Jesse Earl   /   Timesheet Generator 1.1.1"
VIProductVersion "1.1.1.0"
VIAddVersionKey "ProductName" "${APP}"
VIAddVersionKey "FileDescription" "Timesheet Generator Setup"
VIAddVersionKey "FileVersion" "1.1.1"
VIAddVersionKey "CompanyName" "Jesse Earl"
VIAddVersionKey "LegalCopyright" "Jesse Earl"
!define MUI_ICON "clock.ico"
!define MUI_UNICON "clock.ico"
!define MUI_WELCOMEFINISHPAGE_BITMAP "side.bmp"
!define MUI_UNWELCOMEFINISHPAGE_BITMAP "side.bmp"
!define MUI_ABORTWARNING
!define MUI_WELCOMEPAGE_TITLE "Set up Timesheet Generator"
!define MUI_WELCOMEPAGE_TEXT "Track hours across job sites and export weekly reports.$\r$\n$\r$\nSetup installs version 1.1.1 for your Windows account. Your data stays on this computer, separate from the program.$\r$\n$\r$\nClose any running copy before continuing. Version 1.0 files will be left in place."
!insertmacro MUI_PAGE_WELCOME
!define MUI_PAGE_HEADER_TEXT "Choose your shortcuts"
!define MUI_PAGE_HEADER_SUBTEXT "A Start menu shortcut is included."
!insertmacro MUI_PAGE_COMPONENTS
!insertmacro MUI_PAGE_INSTFILES
!define MUI_FINISHPAGE_TITLE "Ready to record time"
!define MUI_FINISHPAGE_TEXT "New here? Select Set up admin once. Upgrading from 1.1? Use Admin sign in with your existing password.$\r$\n$\r$\nHave old employee files? Sign in as admin and choose Tools > Import version 1 records. Check your totals before retiring the old copy."
!define MUI_FINISHPAGE_RUN "$INSTDIR\TimesheetGenerator.exe"
!define MUI_FINISHPAGE_RUN_TEXT "Open Timesheet Generator"
!insertmacro MUI_PAGE_FINISH
!define MUI_UNCONFIRMPAGE_TEXT_TOP "Remove Timesheet Generator 1.1 and its shortcuts? Your local database and reports will remain on this PC."
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_UNPAGE_FINISH
!insertmacro MUI_LANGUAGE "English"
!macro CheckClosed
 FindWindow $0 "" "Timesheet Generator"
 ${If} $0 != 0
  MessageBox MB_OK|MB_ICONSTOP "Close Timesheet Generator and try again." /SD IDOK
  SetErrorLevel 2
  Abort
 ${EndIf}
!macroend
Function un.onInit
 !insertmacro CheckClosed
FunctionEnd
Function .onInit
 !insertmacro CheckClosed
 ${IfNot} ${RunningX64}
  MessageBox MB_ICONSTOP "Timesheet Generator needs 64-bit Windows." /SD IDOK
  Abort
 ${EndIf}
FunctionEnd
Section "Timesheet Generator and Start menu shortcut" Core
 SectionIn RO
 !insertmacro CheckClosed
 SetShellVarContext current
 SetOutPath "$INSTDIR"
 File "${PAYLOAD}\TimesheetGenerator.exe"
 File "${PAYLOAD}\libsqlite3-0.dll"
 File "${PAYLOAD}\libxlsxwriter.dll"
 File "${PAYLOAD}\libz-1.dll"
 File "${PAYLOAD}\Notices.txt"
 File "${PAYLOAD}\QuickStart.txt"
 Delete "$DESKTOP\Timesheet Generator 1.1.lnk"
 WriteUninstaller "$INSTDIR\Uninstall.exe"
 CreateShortcut "$SMPROGRAMS\Timesheet Generator 1.1.lnk" "$INSTDIR\TimesheetGenerator.exe"
 WriteRegStr HKCU "${KEY}" "DisplayName" "Timesheet Generator 1.1"
 WriteRegStr HKCU "${KEY}" "DisplayVersion" "1.1.1"
 WriteRegStr HKCU "${KEY}" "Publisher" "Jesse Earl"
 WriteRegStr HKCU "${KEY}" "DisplayIcon" "$INSTDIR\TimesheetGenerator.exe"
 WriteRegStr HKCU "${KEY}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
 WriteRegDWORD HKCU "${KEY}" "NoModify" 1
 WriteRegDWORD HKCU "${KEY}" "NoRepair" 1
SectionEnd
Section "Desktop shortcut" Desk
 CreateShortcut "$DESKTOP\Timesheet Generator 1.1.lnk" "$INSTDIR\TimesheetGenerator.exe"
SectionEnd
!insertmacro MUI_FUNCTION_DESCRIPTION_BEGIN
 !insertmacro MUI_DESCRIPTION_TEXT ${Core} "Installs the desktop app and reporting libraries for your user account. No administrator elevation required."
 !insertmacro MUI_DESCRIPTION_TEXT ${Desk} "Open version 1.1 from your desktop. Version 1.0 shortcuts are unchanged."
!insertmacro MUI_FUNCTION_DESCRIPTION_END
Section "Uninstall"
 !insertmacro CheckClosed
 SetShellVarContext current
 Delete "$INSTDIR\TimesheetGenerator.exe"
 Delete "$INSTDIR\libsqlite3-0.dll"
 Delete "$INSTDIR\libxlsxwriter.dll"
 Delete "$INSTDIR\libz-1.dll"
 Delete "$INSTDIR\Notices.txt"
 Delete "$INSTDIR\QuickStart.txt"
 Delete "$INSTDIR\Uninstall.exe"
 Delete "$SMPROGRAMS\Timesheet Generator 1.1.lnk"
 Delete "$DESKTOP\Timesheet Generator 1.1.lnk"
 DeleteRegKey HKCU "${KEY}"
 RMDir "$INSTDIR"
SectionEnd
