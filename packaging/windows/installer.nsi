!include "MUI2.nsh"

Name "Traverse Calculator Survey"
OutFile "..\..\TraverseCalculatorSurvey-Windows-x64-Setup.exe"
InstallDir "$PROGRAMFILES64\TraverseCalculator"
InstallDirRegKey HKCU "Software\TraverseCalculator" ""
RequestExecutionLevel user

!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH

!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES

!insertmacro MUI_LANGUAGE "English"

Section "Install"
  SetOutPath "$INSTDIR"
  File /r "..\..\dist_win\*.*"
  CreateDirectory "$SMPROGRAMS\Traverse Calculator Survey"
  CreateShortcut "$SMPROGRAMS\Traverse Calculator Survey\Traverse Calculator Survey.lnk" "$INSTDIR\traverse_calculator.exe"
  CreateShortcut "$DESKTOP\Traverse Calculator Survey.lnk" "$INSTDIR\traverse_calculator.exe"
  WriteUninstaller "$INSTDIR\Uninstall.exe"
SectionEnd

Section "Uninstall"
  Delete "$DESKTOP\Traverse Calculator Survey.lnk"
  RMDir /r "$SMPROGRAMS\Traverse Calculator Survey"
  RMDir /r "$INSTDIR"
SectionEnd
