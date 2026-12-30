;---------------------------------------------------------;
;Created 08-24 april 2013 by                                 ;
;(C) Kravtsov Konstantin Ivanovich, Novokuznetsk, Russia  ;
;State of Art edition version - see below NSI_VER                                   ;
;LogicLib and Winver applied by Leon Bottou               ;             ;
;----------------------------------------------------------

; master2 uses stock Unicode NSIS 3 and the inventory from installer-files.py.
; The original 9.2 script used the optional logging build of NSIS 3.05.
!ifndef PACKAGE_MANIFEST
  !error "Run installer-files.py on a fresh package staging directory"
!endif
!include "${PACKAGE_MANIFEST}"

;INSTALLER START
;---------------
;prepare names

RequestExecutionLevel admin
Unicode true

!define NSI_VER "9.3-master2"
!define DJVULIBRE_NAME "DjVuLibre"
!define CLASSES "Software\Classes\"
!define DJVIEW_NAME "DjView"

!define PRODUCT_NAME "${DJVULIBRE_NAME} ${DJVIEW_NAME}"
!define UNINST_NAME "${DJVULIBRE_NAME}+${DJVIEW_NAME}" ; for uninstaller
!define MENU_NAME "${DJVULIBRE_NAME}"
!define PRODUCT_VERSION "${DJVULIBRE_VERSION}+${DJVIEW_VERSION}"

;provide other info
!define PRODUCT_PUBLISHER "DjVuZone"
!define DJVULIBRE_WEB_SITE "http://djvu.sourceforge.net"
!define DJVUORG_WEB_SITE "http://djvu.org"
!define DJVIEW_OPTS "--outline --continuous"
!define PRODUCT_DOWNLOAD_PAGE "http://sourceforge.net/projects/djvu/files/DjVuLibre_Windows/"
!define PRODUCT_ONLINEHELP_PAGE "http://djvu.sourceforge.net/doc/index.html"
!define PRODUCT_DIR_REGKEY "Software\Microsoft\Windows\CurrentVersion\App Paths\djview.exe"
!define PRODUCT_UNINST_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\${UNINST_NAME}"
!define PRODUCT_UNINST_ROOT_KEY "HKLM"


;label for HCR
!define FILEID "Djview.DjVuFile"

;const for url.lnk
!define RUN_URL "$WINDIR\system32\rundll32.exe"
!define ICO_URL "$WINDIR\system32\url.dll"
!define URL_PAR " url.dll,FileProtocolHandler"

;vars
Var Djvu_EXT ; ext var
Var COUNT    ; counter var
Var KEY_VAL  ; readed key valuse
Var TMP_EXT  ; for temp reading ext val from reg

;fill installer description
VIProductVersion "${VI_PRODUCT_VERSION}"

;end-user doesnot see
;djvulibre version anywhere except installer
;dll's and utils doesn't report any
VIAddVersionKey "DjvuLibreVersion" ${DJVULIBRE_VERSION}
VIAddVersionKey "DjViewVersion" ${DJVIEW_VERSION}
VIAddVersionKey "Installer by" "Konstantin Kravtsov (C) 2013"
VIAddVersionKey "FileVersion" ${PRODUCT_VERSION}
VIAddVersionKey "ProductName" "${PRODUCT_NAME}"
VIAddVersionKey "LegalCopyright" "GPL v2+"
VIAddVersionKey "CompanyName" ${PRODUCT_PUBLISHER}
VIAddVersionKey "FileDescription" "DjVu view, edit and create tools for Windows"

;----------------
;Includes section
;----------------

!include "LogicLib.nsh"
!include "WinVer.nsh"
!include "x64.nsh"


;---------------
;Install section
;---------------

SetCompressor /SOLID lzma
Name "${PRODUCT_NAME} ${PRODUCT_VERSION} (master2 ${PACKAGE_ARCH})"
!if "${PACKAGE_ARCH}" == "x64"
OutFile "..\DjVuLibre-${DJVULIBRE_VERSION}_DjView-${DJVIEW_VERSION}_x64_master2_Setup.exe"
InstallDir "$PROGRAMFILES64\DjVuLibre"
!else
OutFile "..\DjVuLibre-${DJVULIBRE_VERSION}_DjView-${DJVIEW_VERSION}_master2_Setup.exe"
InstallDir "$PROGRAMFILES\DjVuLibre"
InstallDirRegKey HKLM "${PRODUCT_DIR_REGKEY}" ""
!endif
ShowInstDetails show
ShowUnInstDetails show

; MUI 1.67 compatible ------
!include "MUI.nsh"

;settings
!define MUI_ABORTWARNING
!define MUI_HEADERIMAGE
!define MUI_ICON "${NSISDIR}\Contrib\Graphics\Icons\win-install.ico"
!define MUI_UNICON "${NSISDIR}\Contrib\Graphics\Icons\win-uninstall.ico"

;language selection dialog settings
!define MUI_LANGDLL_ALWAYSSHOW
!define MUI_LANGDLL_REGISTRY_ROOT "${PRODUCT_UNINST_ROOT_KEY}"
!define MUI_LANGDLL_REGISTRY_KEY "${PRODUCT_UNINST_KEY}"
!define MUI_LANGDLL_REGISTRY_VALUENAME "NSIS:Language"

;workaround lang change effect
!define MUI_PAGE_CUSTOMFUNCTION_PRE preWelcomePage

;set components decription layout bottom
!define MUI_COMPONENTSPAGE_SMALLDESC


;welcome page
!define MUI_WELCOMEPAGE_TITLE_3LINES
!insertmacro MUI_PAGE_WELCOME

;license page
!insertmacro MUI_PAGE_LICENSE "COPYING.txt"

;directory page
!insertmacro MUI_PAGE_DIRECTORY

;install options page
!insertmacro MUI_PAGE_COMPONENTS

;instfiles page
!insertmacro MUI_PAGE_INSTFILES

;finish page
!define MUI_FINISHPAGE_RUN " "
!define MUI_FINISHPAGE_RUN_TEXT $(Launch_LAB)
!define MUI_FINISHPAGE_RUN_NOTCHECKED
!define MUI_FINISHPAGE_RUN_FUNCTION "LaunchReadme"
!define MUI_FINISHPAGE_NOAUTOCLOSE
!define MUI_FINISHPAGE_TITLE_3LINES
!insertmacro MUI_PAGE_FINISH

;uninstaller pages
!insertmacro MUI_UNPAGE_INSTFILES

;reserve files
!insertmacro MUI_RESERVEFILE_INSTALLOPTIONS

;language files
!insertmacro MUI_LANGUAGE "English"
!insertmacro MUI_LANGUAGE "Russian"
!insertmacro MUI_LANGUAGE "Spanish"

; end MUI 1.67 compatible ------


Function .onInit
!if "${PACKAGE_ARCH}" == "x64"
  ${IfNot} ${RunningX64}
    SetErrorLevel 1
    Abort $(InstallFailed)
  ${EndIf}
  SetRegView 64
!endif
  ;check language
  ${IfNot} ${Silent}
    !insertmacro MUI_LANGDLL_DISPLAY
  ${EndIf}
FunctionEnd

Function preWelcomePage
  ReadRegStr $KEY_VAL  ${PRODUCT_UNINST_ROOT_KEY} "${PRODUCT_UNINST_KEY}" "UninstallString"
  ${If} "$KEY_VAL" != ""
    ReadRegStr $COUNT ${PRODUCT_UNINST_ROOT_KEY} "${PRODUCT_UNINST_KEY}" "DisplayVersion"
    ${If} "$COUNT" == "${PRODUCT_VERSION}"
      MessageBox MB_YESNO|MB_ICONEXCLAMATION $(Message_AlreadyInstalled) IDNO cancel
    ${ElseIf} "$COUNT" S< "${PRODUCT_VERSION}"
      MessageBox MB_YESNO|MB_ICONEXCLAMATION $(Message_OldFound) IDNO cancel
    ${ElseIf} "$COUNT" S> "${PRODUCT_VERSION}"
      MessageBox MB_YESNO|MB_ICONEXCLAMATION $(Message_NewFound) IDNO cancel
    ${EndIf}
    ClearErrors
    ; Older packages recorded an unquoted executable path.
    StrCpy $0 $KEY_VAL 1
    ${If} $0 == '"'
      ExecWait '$KEY_VAL' $0
    ${Else}
      ExecWait '"$KEY_VAL"' $0
    ${EndIf}
    IfErrors cancel
    StrCmp $0 0 done cancel
  ${EndIf}
  Goto done
cancel:
  SetErrorLevel 1
  Quit
done:
FunctionEnd

Function RegisterExt
  Pop $Djvu_EXT
  ClearErrors
  ReadRegStr $TMP_EXT HKLM "${CLASSES}$Djvu_EXT" ""
  ${IfNot} ${Errors}
    WriteRegStr HKLM "${PRODUCT_UNINST_KEY}" "Previous$Djvu_EXT" "$TMP_EXT"
    IfErrors failed
  ${EndIf}
  ClearErrors
  WriteRegStr HKLM "${CLASSES}$Djvu_EXT" "" "${FILEID}"
  IfErrors failed
  Return
failed:
  SetErrorLevel 1
  Abort $(InstallFailed)
FunctionEnd

Function LaunchReadme
  Exec '"$INSTDIR\djview.exe" --outline --continuous "$INSTDIR\doc\djvulibre-book-en.djvu"'
FunctionEnd


; File names are compiled into both sides. No paths come from an install log.
!macro CheckFile Rel
  IfFileExists "$INSTDIR\${Rel}" occupied
!macroend

!macro MakeDirectory Rel
  CreateDirectory "$INSTDIR\${Rel}"
  IfErrors failed
!macroend

!macro InstallFile Rel
  File "/oname=$INSTDIR\${Rel}" "${Rel}"
  IfErrors failed
!macroend

!macro RemoveFile Rel
  IfFileExists "$INSTDIR\${Rel}" 0 +4
    ClearErrors
    Delete "$INSTDIR\${Rel}"
    IfErrors failed
!macroend

!macro RemoveDirectory Rel
  RMDir "$INSTDIR\${Rel}"
!macroend

Section "-!DjVuLibre" scDjVuLibre
  SectionIn RO
  ; The two architectures share file associations, menu and desktop shortcuts.
  ${If} ${RunningX64}
!if "${PACKAGE_ARCH}" == "x64"
    SetRegView 32
!else
    SetRegView 64
!endif
    ReadRegStr $0 HKLM "${PRODUCT_UNINST_KEY}" "UninstallString"
    SetRegView lastused
    StrCmp $0 "" 0 occupied
  ${EndIf}
  ReadRegStr $0 HKLM "${PRODUCT_UNINST_KEY}" "UninstallString"
  StrCmp $0 "" 0 occupied
  StrLen $0 $INSTDIR
  IntCmp $0 ${MAX_ROOT} +1 +1 occupied
  IfFileExists "$INSTDIR\uninst.exe" occupied
  !insertmacro PackageFiles CheckFile
  ClearErrors
  SetOutPath "$INSTDIR"
  IfErrors failed
  SetOverwrite on
  !insertmacro PackageDirectories MakeDirectory
  !insertmacro PackageFiles InstallFile
  WriteUninstaller "$INSTDIR\uninst.exe"
  IfErrors failed
  WriteRegStr HKLM "${PRODUCT_UNINST_KEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKLM "${PRODUCT_UNINST_KEY}" "PackageID" "${PACKAGE_ID}"
  WriteRegStr HKLM "${PRODUCT_UNINST_KEY}" "NSIS:Language" "$LANGUAGE"
  WriteRegStr HKLM "${PRODUCT_UNINST_KEY}" "UninstallString" '"$INSTDIR\uninst.exe"'
  IfErrors failed
  ExecWait '"$INSTDIR\vcredist_${PACKAGE_ARCH}.exe" /passive /norestart'
  Goto done
occupied:
  MessageBox MB_ICONSTOP|MB_OK $(Conflict) /SD IDOK
  SetErrorLevel 1
  Quit
failed:
  SetErrorLevel 1
  Abort $(InstallFailed)
done:
SectionEnd

;--- registry
Section "-registry"
  SectionIn RO
  DetailPrint "Updating registry"
  ;; app registration
  WriteRegStr HKLM "${PRODUCT_DIR_REGKEY}" "" "$INSTDIR\djview.exe"
  WriteRegStr HKLM "${PRODUCT_DIR_REGKEY}" "Path" "$INSTDIR"
  WriteRegStr HKLM "${CLASSES}Applications\djview.exe" "FriendlyAppName" "DjView"
  WriteRegStr HKLM "${CLASSES}Applications\djview.exe\SupportedTypes\.djvu" "" ""
  WriteRegStr HKLM "${CLASSES}Applications\djview.exe\SupportedTypes\.djv" "" ""
  WriteRegStr HKLM "${CLASSES}Applications\djview.exe\shell\open\command" "" '"$INSTDIR\djview.exe" "%1"'
  ${If} ${AtLeastWin7}
    WriteRegDWORD HKLM "${PRODUCT_DIR_REGKEY}" "UseUrl" 1
    WriteRegStr HKLM "${CLASSES}Applications\djview.exe\SupportedProtocols\http" "" ""
    WriteRegStr HKLM "${CLASSES}Applications\djview.exe\SupportedProtocols\https" "" ""
  ${EndIf}
  ;; fileid
  WriteRegStr HKLM "${CLASSES}${FILEID}" "" "DjVu File"
  WriteRegStr HKLM "${CLASSES}${FILEID}\DefaultIcon" "" "$INSTDIR\djview.exe,1"
  WriteRegStr HKLM "${CLASSES}${FILEID}\shell\open\command" "" '"$INSTDIR\djview.exe" "%1"'
  ;; open with
  WriteRegStr HKLM "${CLASSES}.djv\OpenWithProgids" ${FILEID} ""
  WriteRegStr HKLM "${CLASSES}.djvu\OpenWithProgids" ${FILEID} ""
SectionEnd

;--- associations
Section "$(secAssoc)" scAssoc
  DetailPrint "Creating associations"
  WriteRegDWORD HKLM "${PRODUCT_UNINST_KEY}" "Associations" 1
  push ".djvu"
  Call RegisterExt
  push ".djv"
  Call RegisterExt
SectionEnd

; Keep a record only for shortcuts actually created by this installation.
!macro Link Mode ID Path Target Args Icon
  !if "${Mode}" == "install"
    ${IfNot} ${FileExists} "${Path}"
      ClearErrors
      CreateShortCut "${Path}" "${Target}" '${Args}' "${Icon}" 0
      ${IfNot} ${Errors}
        WriteRegDWORD HKLM "${PRODUCT_UNINST_KEY}" "${ID}" 1
      ${EndIf}
    ${EndIf}
  !else
    ReadRegDWORD $0 HKLM "${PRODUCT_UNINST_KEY}" "${ID}"
    ${If} $0 == 1
    ${AndIf} ${FileExists} "${Path}"
      ClearErrors
      Delete "${Path}"
      IfErrors failed
    ${EndIf}
  !endif
!macroend

!macro Menu Mode
  !insertmacro Link ${Mode} Link1 "$SMPROGRAMS\${MENU_NAME}\DjView.lnk" "$INSTDIR\djview.exe" '' ""
  !insertmacro Link ${Mode} Link2 "$SMPROGRAMS\${MENU_NAME}\$(Uninst_DIR)\$(Uninst_LNK).lnk" "$INSTDIR\uninst.exe" '' ""
  !insertmacro Link ${Mode} Link3 "$SMPROGRAMS\${MENU_NAME}\$(Doc_DIR)\$(WEB_LNK) Djvu.org.lnk" ${RUN_URL} '${URL_PAR} ${DJVUORG_WEB_SITE}' ${ICO_URL}
  !insertmacro Link ${Mode} Link4 "$SMPROGRAMS\${MENU_NAME}\$(Doc_DIR)\$(WEB_LNK) DjvuLibre.lnk" ${RUN_URL} '${URL_PAR} ${DJVULIBRE_WEB_SITE}' ${ICO_URL}
  !insertmacro Link ${Mode} Link5 "$SMPROGRAMS\${MENU_NAME}\$(Doc_DIR)\$(WEB_LNK) DjVuLibre $(WebDL_LNK).lnk" ${RUN_URL} '${URL_PAR} ${PRODUCT_DOWNLOAD_PAGE}' ${ICO_URL}
  !insertmacro Link ${Mode} Link6 "$SMPROGRAMS\${MENU_NAME}\$(Doc_DIR)\Online documentation.lnk" ${RUN_URL} '${URL_PAR} ${PRODUCT_ONLINEHELP_PAGE}' ${ICO_URL}
  !insertmacro Link ${Mode} Link7 "$SMPROGRAMS\${MENU_NAME}\$(Doc_DIR)\$(Lic_TXT).lnk" "$INSTDIR\COPYING.txt" '' ""
  !insertmacro Link ${Mode} Link8 "$SMPROGRAMS\${MENU_NAME}\$(Doc_DIR)\DjVuLibre documentation.lnk" "$INSTDIR\djview.exe" '${DJVIEW_OPTS} "$INSTDIR\doc\djvulibre-book-en.djvu"' ''
  !insertmacro Link ${Mode} Link9 "$SMPROGRAMS\${MENU_NAME}\$(Doc_DIR)\Specification of the DjVu format (v2).lnk" "$INSTDIR\djview.exe" '${DJVIEW_OPTS} "$INSTDIR\doc\djvu2spec.djvu"' ''
  !insertmacro Link ${Mode} Link10 "$SMPROGRAMS\${MENU_NAME}\$(Doc_DIR)\Specification of the DjVu format (v3).lnk" "$INSTDIR\djview.exe" '${DJVIEW_OPTS} "$INSTDIR\doc\djvu3spec.djvu"' ''
  !insertmacro Link ${Mode} Link11 "$SMPROGRAMS\${MENU_NAME}\$(Doc_DIR)\Specification of the DjVu format (changes).lnk" "$INSTDIR\doc\djvuchanges.txt" '' ""
  !insertmacro Link ${Mode} Link12 "$SMPROGRAMS\${MENU_NAME}\$(Doc_DIR)\Lizardtech License Notes 2002.lnk" "$INSTDIR\djview.exe" '"$INSTDIR\doc\lizard2002.djvu"' ''
  !insertmacro Link ${Mode} Link13 "$SMPROGRAMS\${MENU_NAME}\$(Doc_DIR)\Lizardtech License Notes 2007.lnk" "$INSTDIR\djview.exe" '"$INSTDIR\doc\lizard2007.djvu"' ''
  ${If} $LANGUAGE == ${LANG_RUSSIAN}
    !insertmacro Link ${Mode} Link14 "$SMPROGRAMS\${MENU_NAME}\$(Doc_DIR)\$(Doc_LNK) ${DJVULIBRE_NAME}.lnk" "$INSTDIR\djview.exe" '${DJVIEW_OPTS} "$INSTDIR\doc\djvulibre-book-ru.djvu"' ''
  ${EndIf}
!macroend

!macro Desktop Mode
  !insertmacro Link ${Mode} Link15 "$DESKTOP\DjView.lnk" "$INSTDIR\djview.exe" '' ""
!macroend

!macro Quick Mode
  !insertmacro Link ${Mode} Link16 "$QUICKLAUNCH\DjView.lnk" "$INSTDIR\djview.exe" '' ""
!macroend

Section "-menuentries"
  SectionIn RO
  SetShellVarContext all
  CreateDirectory "$SMPROGRAMS\${MENU_NAME}"
  CreateDirectory "$SMPROGRAMS\${MENU_NAME}\$(Uninst_DIR)"
  CreateDirectory "$SMPROGRAMS\${MENU_NAME}\$(Doc_DIR)"
  !insertmacro Menu install
SectionEnd

Section "$(secDesk)" scDesk
  SetShellVarContext all
  !insertmacro Desktop install
SectionEnd

Section /o "$(secQuick)" scQuick
  SetShellVarContext current
  !insertmacro Quick install
SectionEnd

; --- post install
Section -Post
  WriteRegStr ${PRODUCT_UNINST_ROOT_KEY} "${PRODUCT_UNINST_KEY}" "DisplayName" "${PRODUCT_NAME}  ${PRODUCT_VERSION} (master2)"
  WriteRegStr ${PRODUCT_UNINST_ROOT_KEY} "${PRODUCT_UNINST_KEY}" "DisplayIcon" "$INSTDIR\djview.exe,0"
  WriteRegStr ${PRODUCT_UNINST_ROOT_KEY} "${PRODUCT_UNINST_KEY}" "DisplayVersion" "${PRODUCT_VERSION}"
  WriteRegStr ${PRODUCT_UNINST_ROOT_KEY} "${PRODUCT_UNINST_KEY}" "URLInfoAbout" "${DJVULIBRE_WEB_SITE}"
  WriteRegStr ${PRODUCT_UNINST_ROOT_KEY} "${PRODUCT_UNINST_KEY}" "Publisher" "${PRODUCT_PUBLISHER}"
  DetailPrint "-----------------------------------------------------------------------------------------------"
  DetailPrint "Installer NSI V.${NSI_VER} by Kravtsov Konstantin Ivanovich, Novokuznetsk, Russia."
  DetailPrint "-----------------------------------------------------------------------------------------------"
SectionEnd



;------------
; Uninstaller 
;------------


Function un.RegisterExt
  Pop $Djvu_EXT
  ReadRegStr $TMP_EXT HKLM "${CLASSES}$Djvu_EXT" ""
  ; Preserve a handler selected by the user after installing DjView.
  ${If} $TMP_EXT == "${FILEID}"
    ClearErrors
    ReadRegStr $TMP_EXT HKLM "${PRODUCT_UNINST_KEY}" "Previous$Djvu_EXT"
    ${If} ${Errors}
      DeleteRegValue HKLM "${CLASSES}$Djvu_EXT" ""
    ${Else}
      WriteRegStr HKLM "${CLASSES}$Djvu_EXT" "" "$TMP_EXT"
    ${EndIf}
  ${EndIf}
FunctionEnd

Function un.onUninstSuccess
  IfSilent +2
  MessageBox MB_ICONINFORMATION|MB_OK $(UninstSux_MSG)
FunctionEnd

Function un.onInit
!if "${PACKAGE_ARCH}" == "x64"
  SetRegView 64
!endif
  ReadRegStr $0 HKLM "${PRODUCT_UNINST_KEY}" "PackageID"
  StrCmp $0 "${PACKAGE_ID}" 0 mismatch
  ReadRegStr $0 HKLM "${PRODUCT_UNINST_KEY}" "InstallLocation"
  StrCmp $0 $INSTDIR 0 mismatch
  ReadRegStr $0 HKLM "${PRODUCT_UNINST_KEY}" "NSIS:Language"
  StrCmp $0 ${LANG_ENGLISH} matched
  StrCmp $0 ${LANG_RUSSIAN} matched
  StrCmp $0 ${LANG_SPANISH} matched mismatch
matched:
  StrCpy $LANGUAGE $0
  IfSilent +3
  MessageBox MB_ICONQUESTION|MB_YESNO|MB_DEFBUTTON2 $(Uninst_MSG) IDYES +2
  Abort
  Return
mismatch:
  SetErrorLevel 1
  Abort $(Mismatch)
FunctionEnd

Section Uninstall
  SetOutPath "$TEMP"
  !insertmacro PackageFiles RemoveFile
  !insertmacro RemoveDirectories RemoveDirectory
  SetShellVarContext all
  !insertmacro Menu remove
  !insertmacro Desktop remove
  RMDir "$SMPROGRAMS\${MENU_NAME}\$(Doc_DIR)"
  RMDir "$SMPROGRAMS\${MENU_NAME}\$(Uninst_DIR)"
  RMDir "$SMPROGRAMS\${MENU_NAME}"
  SetShellVarContext current
  !insertmacro Quick remove

  ReadRegDWORD $0 HKLM "${PRODUCT_UNINST_KEY}" "Associations"
  ${If} $0 == 1
    Push ".djvu"
    Call un.RegisterExt
    Push ".djv"
    Call un.RegisterExt
  ${EndIf}
  ReadRegStr $0 HKLM "${PRODUCT_DIR_REGKEY}" ""
  ${If} $0 == "$INSTDIR\djview.exe"
    DeleteRegKey HKLM "${PRODUCT_DIR_REGKEY}"
  ${EndIf}
  ReadRegStr $0 HKLM "${CLASSES}${FILEID}\shell\open\command" ""
  ${If} $0 == '"$INSTDIR\djview.exe" "%1"'
    DeleteRegKey HKLM "${CLASSES}${FILEID}"
    DeleteRegValue HKLM "${CLASSES}.djvu\OpenWithProgIDs" "${FILEID}"
    DeleteRegValue HKLM "${CLASSES}.djv\OpenWithProgIDs" "${FILEID}"
  ${EndIf}
  ReadRegStr $0 HKLM "${CLASSES}Applications\djview.exe\shell\open\command" ""
  ${If} $0 == '"$INSTDIR\djview.exe" "%1"'
    DeleteRegKey HKLM "${CLASSES}Applications\djview.exe"
  ${EndIf}
  ClearErrors
  Delete "$INSTDIR\uninst.exe"
  IfErrors failed
  RMDir "$INSTDIR"
  ClearErrors
  DeleteRegKey HKLM "${PRODUCT_UNINST_KEY}"
  IfErrors failed
  Goto done
failed:
  SetErrorLevel 1
  Abort $(RemoveFailed)
done:
SectionEnd

!include "djvulibrelang-ru.nsh"
!include "djvulibrelang-en.nsh"
!include "djvulibrelang-es.nsh"

; Section descriptions set

!insertmacro MUI_FUNCTION_DESCRIPTION_BEGIN
!insertmacro MUI_DESCRIPTION_TEXT ${scAssoc} $(DESC_Assoc)
!insertmacro MUI_DESCRIPTION_TEXT ${scQuick} $(DESC_Quick)
!insertmacro MUI_DESCRIPTION_TEXT ${scDesk} $(DESC_Desk)
!insertmacro MUI_FUNCTION_DESCRIPTION_END
