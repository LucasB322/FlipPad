; Empacota a pasta da versão PaperCraft (flippad_papercraft.exe + Qt + runtime do Visual C++) num ÚNICO .exe portátil.
; O mesmo funcionamento do scripts\windows-portable.nsi do projeto, com pasta própria: as duas versões convivem no mesmo
; computador e uma não apaga os arquivos extraídos da outra.
; Não instala nada, não pede administrador, não escreve no registro. Argumentos são repassados ao programa.
; Uso (feito pelo workflow):  makensis /DSRC=<pasta> /DOUTFILE=<saida.exe> /DVERSION=<versao> [/DICON=<icone.ico>] windows-portable.nsi
Unicode true
!include "FileFunc.nsh"
!insertmacro GetParameters

!ifndef SRC
  !error "Passe /DSRC=<pasta com o flippad_papercraft.exe e as DLLs>"
!endif
!ifndef OUTFILE
  !define OUTFILE "FlipPad-PaperCraft-portatil.exe"
!endif
!ifndef VERSION
  !define VERSION "dev"
!endif
!define PASTA "FlipPad PaperCraft"

!ifdef ICON
  Icon "${ICON}"
!endif
Name "FlipPad"
Caption "FlipPad - preparando na primeira abertura"
OutFile "${OUTFILE}"
RequestExecutionLevel user
SetCompressor /SOLID lzma
AutoCloseWindow true
ShowInstDetails nevershow
BrandingText " "
Page instfiles

Function .onInit
  ${GetParameters} $R1
  StrCpy $0 "$LOCALAPPDATA\${PASTA}\app-${VERSION}"
  IfFileExists "$0\flippad_papercraft.exe" found notfound
  found:
    SetOutPath "$0"
    Exec '"$0\flippad_papercraft.exe" $R1'
    SetErrorLevel 0
    Quit
  notfound:
FunctionEnd

Section
  ${GetParameters} $R1
  StrCpy $0 "$LOCALAPPDATA\${PASTA}\app-${VERSION}"
  ; apaga as versões antigas da PaperCraft já extraídas (cada uma ocupa dezenas de MB)
  FindFirst $1 $2 "$LOCALAPPDATA\${PASTA}\app-*"
  limpar:
    StrCmp $2 "" limpo
    StrCmp $2 "app-${VERSION}" proximo
    RMDir /r "$LOCALAPPDATA\${PASTA}\$2"
  proximo:
    FindNext $1 $2
    Goto limpar
  limpo:
    FindClose $1
  SetOutPath "$0"
  File /r "${SRC}\*.*"
  Exec '"$0\flippad_papercraft.exe" $R1'
SectionEnd
