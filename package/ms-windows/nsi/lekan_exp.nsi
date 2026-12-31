;NSIS Modern User Interface
;Header Bitmap Example Script
;Written by Joost Verburg
;edited par Vincent Cloarec

Unicode True

!define LEKAN_VERSION "$%LEKAN_EXPERIMENTAL_VERSION%"
!define PACKAGE_SOURCE "$%NSI_DESTINATION%"
!define PATH_TO_FILES "$%REOS_INSTALL%"

;--------------------------------
;Include Modern UI

  !include "MUI2.nsh"
  !include "WinVer.nsh"

;--------------------------------
;General

  SetCompressor /SOLID lzma

  ;Name and file
  Name "LeKanX"
  OutFile "${PACKAGE_SOURCE}\LeKanX-${LEKAN_VERSION}-install-win64.exe"

  ;Default installation folder
  InstallDir "$PROGRAMFILES64\LeKanX"
  
  ;Get installation folder from registry if available
  ;InstallDirRegKey HKCU "Software\Modern UI Test" ""

  ;Request application privileges for Windows Vista/7 and later
  RequestExecutionLevel none

;--------------------------------
;Interface Configuration
  !define MUI_ICON "lekan.ico"
  !define MUI_UNICON "lekan_remove.ico"
  !define MUI_HEADERIMAGE
  !define MUI_HEADERIMAGE_BITMAP "bannerLekan.bmp"
  !define MUI_ABORTWARNING

  
  ;Finish page action
Function finishpageaction
CreateShortcut "$desktop\LeKanX.lnk" "$instdir\bin\LeKanX.exe"
FunctionEnd

!define MUI_FINISHPAGE_SHOWREADME ""
!define MUI_FINISHPAGE_SHOWREADME_TEXT "创建桌面快捷方式 (LeKanX)"
!define MUI_FINISHPAGE_SHOWREADME_FUNCTION finishpageaction 

;--------------------------------
;Pages

  Var SMDir
  !insertmacro MUI_PAGE_DIRECTORY
  !insertmacro MUI_PAGE_STARTMENU 0 $SMDir
  !insertmacro MUI_PAGE_LICENSE "..\..\..\LICENSE_LEKAN.txt"
  !insertmacro MUI_PAGE_LICENSE "..\..\..\external\telemac\LICENSE.txt"
  !insertmacro MUI_PAGE_INSTFILES
  !insertmacro MUI_PAGE_FINISH
  
  !insertmacro MUI_UNPAGE_CONFIRM
  !insertmacro MUI_UNPAGE_INSTFILES
  !insertmacro MUI_UNPAGE_FINISH
  
;-------------------------
;  Languages Files
  !insertmacro MUI_LANGUAGE "SimpChinese"
  !insertmacro MUI_LANGUAGE "English"

;--------------------------------
;Installer Sections

Section "Install" SecInstall

  SetOutPath "$INSTDIR"
  
  ;Path to file
  File /r "${PATH_TO_FILES}\*.*"

  ;Store installation folder
  WriteRegStr HKLM "Software\LeKanX" "" $INSTDIR
  
  ;Create uninstaller
  WriteUninstaller "$INSTDIR\Uninstall.exe"
  
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\LeKanX" \
                 "DisplayName" "LeKanX"
  WriteRegStr HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\LeKanX" \
                 "UninstallString" "$\"$INSTDIR\Uninstall.exe$\""
  
  
!insertmacro MUI_STARTMENU_WRITE_BEGIN 0 ;This macro sets $SMDir and skips to MUI_STARTMENU_WRITE_END if the "Don't create shortcuts" checkbox is checked... 
CreateDirectory "$SMPROGRAMS\$SMDir"
SetOutPath "$INSTDIR\bin"
CreateShortCut "$SMPROGRAMS\$SMDir\LeKanX.lnk" "$INSTDIR\bin\LeKanX.exe"
!insertmacro MUI_STARTMENU_WRITE_END

SectionEnd


;Uninstaller Section

Section "Uninstall"

  ;ADD YOUR OWN FILES HERE...
  SetShellVarContext all
  
  RMDir /r "$INSTDIR"

  Delete "$INSTDIR\Uninstall.exe"
  
  RMDir "$INSTDIR"
    
  Delete "$desktop\LeKanX.lnk"
  Delete "$SMPROGRAMS\$SMDir\LeKanX.lnk"
  RMDir "$SMPROGRAMS\$SMDir"

  DeleteRegKey HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\LeKanX"
  DeleteRegKey /ifempty HKLM "Software\LeKanX"

SectionEnd
