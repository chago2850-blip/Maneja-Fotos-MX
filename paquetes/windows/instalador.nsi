; SPDX-License-Identifier: GPL-3.0-or-later
Unicode true
!include "MUI2.nsh"
!include "x64.nsh"

!define CLAVE "Software\Microsoft\Windows\CurrentVersion\Uninstall\Maneja-Fotos-MX"
Name "Maneja-Fotos-MX"
OutFile "${DESTINO}"
InstallDir "$PROGRAMFILES64\Maneja-Fotos-MX"
RequestExecutionLevel admin
SetCompressor /SOLID lzma

!define MUI_ICON "..\..\recursos\logo\icono.ico"
!define MUI_UNICON "..\..\recursos\logo\icono.ico"
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_LICENSE "..\..\LICENSE"
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!define MUI_FINISHPAGE_RUN "$INSTDIR\maneja-fotos-mx.exe"
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "SpanishInternational"
!insertmacro MUI_LANGUAGE "English"

Section
    SetRegView 64
    SetShellVarContext all
    SetOutPath "$INSTDIR"
    File /r "${ORIGEN}\*.*"
    CreateShortcut "$SMPROGRAMS\Maneja-Fotos-MX.lnk" "$INSTDIR\maneja-fotos-mx.exe"
    WriteRegStr HKLM "Software\Classes\.mfmx" "" "ManejaFotosMX.Proyecto"
    WriteRegStr HKLM "Software\Classes\ManejaFotosMX.Proyecto" "" "Proyecto de Maneja-Fotos-MX"
    WriteRegStr HKLM "Software\Classes\ManejaFotosMX.Proyecto\shell\open\command" "" '"$INSTDIR\maneja-fotos-mx.exe" "%1"'
    WriteRegStr HKLM "${CLAVE}" "DisplayName" "Maneja-Fotos-MX"
    WriteRegStr HKLM "${CLAVE}" "DisplayVersion" "${VERSION}"
    WriteRegStr HKLM "${CLAVE}" "DisplayIcon" "$INSTDIR\maneja-fotos-mx.exe"
    WriteRegStr HKLM "${CLAVE}" "Publisher" "Proyecto Maneja-Fotos-MX"
    WriteRegStr HKLM "${CLAVE}" "UninstallString" '"$INSTDIR\desinstalar.exe"'
    WriteUninstaller "$INSTDIR\desinstalar.exe"
SectionEnd

Section "Uninstall"
    SetRegView 64
    SetShellVarContext all
    ; Solo se borra la carpeta si de verdad es la de la app.
    IfFileExists "$INSTDIR\maneja-fotos-mx.exe" 0 +2
        RMDir /r "$INSTDIR"
    Delete "$SMPROGRAMS\Maneja-Fotos-MX.lnk"
    DeleteRegKey HKLM "Software\Classes\.mfmx"
    DeleteRegKey HKLM "Software\Classes\ManejaFotosMX.Proyecto"
    DeleteRegKey HKLM "${CLAVE}"
SectionEnd
