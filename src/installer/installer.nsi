!include "MUI2.nsh"
!include "nsDialogs.nsh"
!include "LogicLib.nsh"

Name "Handsome Jelly Bros (Empathy Engine)"
OutFile "..\dist\HandsomeJellyBros-Setup.exe"
Unicode True
InstallDir "$LOCALAPPDATA\HandsomeJellyBros"
InstallDirRegKey HKCU "Software\EmpathyEngine\HandsomeJellyBros" "InstallDir"
RequestExecutionLevel user
SetCompressor /SOLID lzma

!define MUI_ICON "..\assets\sprites\app_icon.ico"
!define MUI_UNICON "..\assets\sprites\app_icon.ico"
!define MUI_ABORTWARNING
!define MUI_FINISHPAGE_RUN "$INSTDIR\EmpathyUpdater.exe"
!define MUI_FINISHPAGE_RUN_TEXT "Launch Empathy Updater & Play Handsome Jelly Bros!"

Var PermitDialog
Var PermitEdit
Var PermitCode
Var PermitTier
Var PermitUnlockEpoch
Var PermitDLC

!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_LICENSE "LICENSE.txt"
!insertmacro MUI_PAGE_COMPONENTS
!insertmacro MUI_PAGE_DIRECTORY
Page custom PermitPageCreate PermitPageLeave
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH

!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES

!insertmacro MUI_LANGUAGE "English"

Function PermitPageCreate
  !insertmacro MUI_HEADER_TEXT "Pickle Paper Permit Verification" "Enter your full Pickle Paper Permit Number for first-time access."
  nsDialogs::Create 1018
  Pop $PermitDialog
  ${If} $PermitDialog == error
    Abort
  ${EndIf}

  ${NSD_CreateLabel} 0 8u 100% 24u "A valid Pickle Paper Permit Number is required to install Handsome Jelly Bros. You can also enter a new or DLC code later inside EmpathyUpdater."
  Pop $0

  ${NSD_CreateLabel} 0 42u 100% 12u "Pickle Paper Permit Number:"
  Pop $0

  ${NSD_CreateText} 0 56u 100% 14u "$PermitCode"
  Pop $PermitEdit
  ${NSD_SetFocus} $PermitEdit

  ${NSD_CreateLabel} 0 80u 100% 32u "Tiers: Tier A unlocks Saturday Dec 5 (includes ALL DLC). Tier B unlocks Monday Dec 7. Tier C unlocks Wednesday Dec 9."
  Pop $0

  nsDialogs::Show
FunctionEnd

Function PermitPageLeave
  ${NSD_GetText} $PermitEdit $PermitCode
  ${If} $PermitCode == ""
    MessageBox MB_ICONEXCLAMATION|MB_OK "Please enter your full Pickle Paper Permit Number."
    Abort
  ${EndIf}

  ${If} $PermitCode == "PPDEV-9X4K-7M2Q-8V5R-HANDSOME"
    StrCpy $PermitTier "DEVELOPER"
    StrCpy $PermitUnlockEpoch "0"
    StrCpy $PermitDLC "1"
  ${ElseIf} $PermitCode == "PPATA-8H5C-3F7Y-6D4N-PICKLE26"
    StrCpy $PermitTier "TIER_A"
    StrCpy $PermitUnlockEpoch "1796457600"
    StrCpy $PermitDLC "1"
  ${ElseIf} $PermitCode == "PPBTB-2R9L-5G8M-3K6W-PICKLE26"
    StrCpy $PermitTier "TIER_B"
    StrCpy $PermitUnlockEpoch "1796630400"
    StrCpy $PermitDLC "0"
  ${ElseIf} $PermitCode == "PPCTC-4Q7V-9B2X-5J3S-PICKLE26"
    StrCpy $PermitTier "TIER_C"
    StrCpy $PermitUnlockEpoch "1796803200"
    StrCpy $PermitDLC "0"
  ${Else}
    MessageBox MB_ICONSTOP|MB_OK "Invalid Pickle Paper Permit Number.$\r$\nPlease enter your exact, full permit code."
    Abort
  ${EndIf}
FunctionEnd

Section "Handsome Jelly Bros + Empathy 2D Engine (Required)" SecCore
  SectionIn RO
  SetOutPath "$INSTDIR"
  ; Install bundled fallback first, then fetch latest directly from GitHub
  File "..\build\HandsomeJellyBros.exe"
  File "..\updater\version.json"
  File "..\assets\sprites\app_icon.ico"

  DetailPrint "Fetching latest HandsomeJellyBros.exe directly from GitHub..."
  nsExec::ExecToLog 'curl.exe -fsSL --connect-timeout 6 "https://raw.githubusercontent.com/halxo/handsome-jelly-bros-updates/main/HandsomeJellyBros.exe" -o "$INSTDIR\HandsomeJellyBros.new.exe"'
  Pop $0
  ${If} $0 == 0
    IfFileExists "$INSTDIR\HandsomeJellyBros.new.exe" 0 +3
      Delete "$INSTDIR\HandsomeJellyBros.exe"
      Rename "$INSTDIR\HandsomeJellyBros.new.exe" "$INSTDIR\HandsomeJellyBros.exe"
    DetailPrint "Updated to latest GitHub release!"
  ${Else}
    DetailPrint "Using bundled release (GitHub unreachable)."
  ${EndIf}

  ; Write verified Pickle Paper Permit file
  FileOpen $0 "$INSTDIR\permit.cfg" w
  FileWrite $0 "code=$PermitCode$\r$\n"
  FileWrite $0 "tier=$PermitTier$\r$\n"
  FileWrite $0 "unlock_epoch=$PermitUnlockEpoch$\r$\n"
  FileWrite $0 "dlc=$PermitDLC$\r$\n"
  FileClose $0

  SetOutPath "$INSTDIR\assets\sprites"
  File "..\assets\sprites\*.tga"

  ; Registry & Uninstaller
  WriteRegStr HKCU "Software\EmpathyEngine\HandsomeJellyBros" "InstallDir" "$INSTDIR"
  WriteRegStr HKCU "Software\EmpathyEngine\HandsomeJellyBros" "Version" "1.0.0"
  WriteRegStr HKCU "Software\EmpathyEngine\HandsomeJellyBros" "PermitCode" "$PermitCode"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\HandsomeJellyBros" "DisplayName" "Handsome Jelly Bros (Empathy Engine)"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\HandsomeJellyBros" "DisplayVersion" "1.0.0"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\HandsomeJellyBros" "Publisher" "Empathy Engine Studios"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\HandsomeJellyBros" "DisplayIcon" "$INSTDIR\app_icon.ico"
  WriteRegStr HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\HandsomeJellyBros" "UninstallString" '"$INSTDIR\Uninstall.exe"'
  WriteUninstaller "$INSTDIR\Uninstall.exe"

  CreateDirectory "$SMPROGRAMS\Handsome Jelly Bros"
  CreateShortcut "$SMPROGRAMS\Handsome Jelly Bros\Handsome Jelly Bros (Direct).lnk" "$INSTDIR\HandsomeJellyBros.exe" "" "$INSTDIR\app_icon.ico"
  CreateShortcut "$SMPROGRAMS\Handsome Jelly Bros\Uninstall Handsome Jelly Bros.lnk" "$INSTDIR\Uninstall.exe"
SectionEnd

Section "Empathy Auto-Updater & Launcher" SecUpdater
  SetOutPath "$INSTDIR"
  File "..\build\EmpathyUpdater.exe"
  File "..\updater\updater.cfg"

  CreateDirectory "$SMPROGRAMS\Handsome Jelly Bros"
  CreateShortcut "$SMPROGRAMS\Handsome Jelly Bros\Handsome Jelly Bros (Updater).lnk" "$INSTDIR\EmpathyUpdater.exe" "" "$INSTDIR\app_icon.ico"
SectionEnd

Section "Desktop Shortcut" SecDesktop
  CreateShortcut "$DESKTOP\Handsome Jelly Bros.lnk" "$INSTDIR\EmpathyUpdater.exe" "" "$INSTDIR\app_icon.ico"
SectionEnd

!insertmacro MUI_FUNCTION_DESCRIPTION_BEGIN
  !insertmacro MUI_DESCRIPTION_TEXT ${SecCore} "Installs HandsomeJellyBros.exe, the custom Empathy 2D Engine runtime, and all 2D sprite assets."
  !insertmacro MUI_DESCRIPTION_TEXT ${SecUpdater} "Installs EmpathyUpdater.exe with SHA-256 verified auto-updating and one-click game launch."
  !insertmacro MUI_DESCRIPTION_TEXT ${SecDesktop} "Places a Handsome Jelly Bros shortcut on your Desktop."
!insertmacro MUI_FUNCTION_DESCRIPTION_END

Section "Uninstall"
  Delete "$DESKTOP\Handsome Jelly Bros.lnk"
  Delete "$SMPROGRAMS\Handsome Jelly Bros\*.*"
  RMDir "$SMPROGRAMS\Handsome Jelly Bros"

  Delete "$INSTDIR\assets\sprites\*.*"
  RMDir "$INSTDIR\assets\sprites"
  RMDir "$INSTDIR\assets"
  Delete "$INSTDIR\HandsomeJellyBros.exe"
  Delete "$INSTDIR\HandsomeJellyBros.exe.bak"
  Delete "$INSTDIR\EmpathyUpdater.exe"
  Delete "$INSTDIR\version.json"
  Delete "$INSTDIR\updater.cfg"
  Delete "$INSTDIR\permit.cfg"
  Delete "$INSTDIR\save.dat"
  Delete "$INSTDIR\app_icon.ico"
  Delete "$INSTDIR\Uninstall.exe"
  RMDir "$INSTDIR"

  DeleteRegKey HKCU "Software\EmpathyEngine\HandsomeJellyBros"
  DeleteRegKey HKCU "Software\Microsoft\Windows\CurrentVersion\Uninstall\HandsomeJellyBros"
SectionEnd
