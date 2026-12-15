; Empacota a pasta do FlipPad (flippad.exe + Qt + runtime do Visual C++) num ÚNICO .exe portátil.
; Ao abrir: na 1ª vez de cada versão extrai para %LOCALAPPDATA%\FlipPad\app-<versão> (poucos segundos,
; com uma barra de progresso) e inicia o programa; nas vezes seguintes só inicia.
; Não instala nada, não pede administrador, não escreve no registro. Argumentos são repassados ao programa.
; Uso (feito pelo workflow):  makensis /DSRC=<pasta> /DOUTFILE=<saida.exe> /DVERSION=<versao> [/DICON=<icone.ico>] windows-portable.nsi
Unicode true
!include "FileFunc.nsh"
!insertmacro GetParameters

!ifndef SRC
  !error "Passe /DSRC=<pasta com o flippad.exe e as DLLs>"
!endif
!ifndef OUTFILE
  !define OUTFILE "FlipPad-portatil.exe"
!endif
!ifndef VERSION
  !define VERSION "dev"
!endif

!ifdef ICON
  Icon "${ICON}"
!endif
Name "FlipPad 3D"
Caption "FlipPad 3D - preparando na primeira abertura"
OutFile "${OUTFILE}"
RequestExecutionLevel user
SetCompressor /SOLID lzma
AutoCloseWindow true
ShowInstDetails nevershow
BrandingText " "
Page instfiles

Function .onInit
  ${GetParameters} $R1
  StrCpy $0 "$LOCALAPPDATA\FlipPad\app-${VERSION}"
  IfFileExists "$0\flippad.exe" found notfound
  found:
    SetOutPath "$0"
    Exec '"$0\flippad.exe" $R1'
    SetErrorLevel 0
    Quit
  notfound:
FunctionEnd

Section
  ${GetParameters} $R1
  StrCpy $0 "$LOCALAPPDATA\FlipPad\app-${VERSION}"
  ; apaga as versões antigas já extraídas (cada uma ocupa dezenas de MB)
  FindFirst $1 $2 "$LOCALAPPDATA\FlipPad\app-*"
  limpar:
    StrCmp $2 "" limpo
    StrCmp $2 "app-${VERSION}" proximo
    RMDir /r "$LOCALAPPDATA\FlipPad\$2"
  proximo:
    FindNext $1 $2
    Goto limpar
  limpo:
    FindClose $1
  SetOutPath "$0"
  File /r "${SRC}\*.*"
  Exec '"$0\flippad.exe" $R1'
SectionEnd
