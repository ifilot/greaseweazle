; SPDX-FileCopyrightText: 2025-2026 Ivo Filot and contributors
; SPDX-License-Identifier: GPL-3.0-or-later

Unicode true
SetCompressor /SOLID lzma
CRCCheck on
RequestExecutionLevel admin

!include "MUI2.nsh"
!include "x64.nsh"

!ifndef Stage
  !error "Stage must point to the deployed GreaseGUI application tree."
!endif
!ifndef AppVersion
  !error "AppVersion must contain the release version."
!endif
!ifndef AppIcon
  !error "AppIcon must point to the GreaseGUI .ico file."
!endif
!ifndef LicenseFile
  !error "LicenseFile must point to the GreaseGUI GPL license."
!endif
!ifndef InstallerOutput
  !error "InstallerOutput must contain the output executable path."
!endif
!ifndef EstimatedSize
  !define EstimatedSize 0
!endif

!define ProductName "GreaseGUI"
!define ProductDescription "Greaseweazle Floppy Disk Toolbox"
!define ProductId "nl.ivofilot.greasegui"
!define ProductRegistryKey "Software\Ivo Filot\GreaseGUI"
!define UninstallRegistryKey "Software\Microsoft\Windows\CurrentVersion\Uninstall\${ProductId}"
!define ProductUrl "https://github.com/ifilot/greaseweazle"

Name "${ProductName} ${AppVersion}"
OutFile "${InstallerOutput}"
InstallDir "$PROGRAMFILES64\GreaseGUI"
InstallDirRegKey HKLM "${ProductRegistryKey}" "InstallLocation"
BrandingText "GreaseGUI v${AppVersion}"
Icon "${AppIcon}"
UninstallIcon "${AppIcon}"
VIProductVersion "${AppVersion}.0"
VIAddVersionKey /LANG=1033 "ProductName" "${ProductName}"
VIAddVersionKey /LANG=1033 "ProductVersion" "${AppVersion}"
VIAddVersionKey /LANG=1033 "FileVersion" "${AppVersion}"
VIAddVersionKey /LANG=1033 "CompanyName" "Ivo Filot and contributors"
VIAddVersionKey /LANG=1033 "FileDescription" "${ProductName} Setup"
VIAddVersionKey /LANG=1033 "LegalCopyright" "Copyright 2025-2026 Ivo Filot and contributors"

!define MUI_ABORTWARNING
!define MUI_ICON "${AppIcon}"
!define MUI_UNICON "${AppIcon}"
!define MUI_FINISHPAGE_RUN "$INSTDIR\GreaseGUI.exe"
!define MUI_FINISHPAGE_RUN_TEXT "Launch GreaseGUI"
!define MUI_STARTMENUPAGE_DEFAULTFOLDER "GreaseGUI"
!define MUI_STARTMENUPAGE_REGISTRY_ROOT HKLM
!define MUI_STARTMENUPAGE_REGISTRY_KEY "${ProductRegistryKey}"
!define MUI_STARTMENUPAGE_REGISTRY_VALUENAME "StartMenuFolder"

Var StartMenuFolder

!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_LICENSE "${LicenseFile}"
!insertmacro MUI_PAGE_COMPONENTS
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_STARTMENU Application $StartMenuFolder
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH

!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_UNPAGE_FINISH

!insertmacro MUI_LANGUAGE "English"

Function .onInit
  ${IfNot} ${RunningX64}
    MessageBox MB_ICONSTOP "${ProductName} requires 64-bit Windows."
    Abort
  ${EndIf}

  SetRegView 64
  SetShellVarContext all
FunctionEnd

Section "!GreaseGUI (required)" SecApplication
  SectionIn RO
  SetRegView 64
  SetShellVarContext all
  SetOutPath "$INSTDIR"

  File /r "${Stage}\*"
  WriteUninstaller "$INSTDIR\Uninstall GreaseGUI.exe"

  ; Respect a changed component selection during an in-place upgrade.
  Delete "$DESKTOP\GreaseGUI.lnk"

  !insertmacro MUI_STARTMENU_WRITE_BEGIN Application
    CreateDirectory "$SMPROGRAMS\$StartMenuFolder"
    CreateShortcut "$SMPROGRAMS\$StartMenuFolder\GreaseGUI.lnk" \
      "$INSTDIR\GreaseGUI.exe" "" "$INSTDIR\GreaseGUI.exe" 0
    CreateShortcut "$SMPROGRAMS\$StartMenuFolder\Uninstall GreaseGUI.lnk" \
      "$INSTDIR\Uninstall GreaseGUI.exe"
  !insertmacro MUI_STARTMENU_WRITE_END

  WriteRegStr HKLM "${ProductRegistryKey}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKLM "${UninstallRegistryKey}" "DisplayName" "${ProductName}"
  WriteRegStr HKLM "${UninstallRegistryKey}" "DisplayVersion" "${AppVersion}"
  WriteRegStr HKLM "${UninstallRegistryKey}" "Publisher" "Ivo Filot and contributors"
  WriteRegStr HKLM "${UninstallRegistryKey}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKLM "${UninstallRegistryKey}" "DisplayIcon" "$INSTDIR\GreaseGUI.exe,0"
  WriteRegStr HKLM "${UninstallRegistryKey}" "UninstallString" '$\"$INSTDIR\Uninstall GreaseGUI.exe$\"'
  WriteRegStr HKLM "${UninstallRegistryKey}" "QuietUninstallString" '$\"$INSTDIR\Uninstall GreaseGUI.exe$\" /S'
  WriteRegStr HKLM "${UninstallRegistryKey}" "URLInfoAbout" "${ProductUrl}"
  WriteRegStr HKLM "${UninstallRegistryKey}" "Comments" "${ProductDescription}"
  WriteRegDWORD HKLM "${UninstallRegistryKey}" "EstimatedSize" ${EstimatedSize}
  WriteRegDWORD HKLM "${UninstallRegistryKey}" "NoModify" 1
  WriteRegDWORD HKLM "${UninstallRegistryKey}" "NoRepair" 1
SectionEnd

Section "Desktop shortcut" SecDesktopShortcut
  SetShellVarContext all
  CreateShortcut "$DESKTOP\GreaseGUI.lnk" "$INSTDIR\GreaseGUI.exe" "" \
    "$INSTDIR\GreaseGUI.exe" 0
SectionEnd

LangString DESC_SecApplication ${LANG_ENGLISH} \
  "The GreaseGUI application and the Qt libraries it needs."
LangString DESC_SecDesktopShortcut ${LANG_ENGLISH} \
  "Add a GreaseGUI shortcut to the desktop."

!insertmacro MUI_FUNCTION_DESCRIPTION_BEGIN
  !insertmacro MUI_DESCRIPTION_TEXT ${SecApplication} $(DESC_SecApplication)
  !insertmacro MUI_DESCRIPTION_TEXT ${SecDesktopShortcut} $(DESC_SecDesktopShortcut)
!insertmacro MUI_FUNCTION_DESCRIPTION_END

Section "Uninstall"
  SetRegView 64
  SetShellVarContext all

  Delete "$DESKTOP\GreaseGUI.lnk"
  !insertmacro MUI_STARTMENU_GETFOLDER Application $StartMenuFolder
  RMDir /r "$SMPROGRAMS\$StartMenuFolder"

  DeleteRegKey HKLM "${UninstallRegistryKey}"
  DeleteRegKey HKLM "${ProductRegistryKey}"
  RMDir /r "$INSTDIR"
SectionEnd
