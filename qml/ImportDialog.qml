import QtQuick
import QtQuick.Dialogs

// Seletor de arquivos do sistema (V.3 fase 7). Fica num arquivo próprio, carregado por um Loader: se o módulo
// QtQuick.Dialogs faltar numa instalação, só o seletor deixa de existir (o resto do FlipPad funciona e arrastar um arquivo
// para a janela continua importando). No Android/iOS é o seletor nativo (galeria para "Foto").
FileDialog {
    id: dialog
    property string kind: "file"
    signal picked(string url, string kind)
    title: kind === "photo" ? "Escolher foto" : kind === "gif" ? "Escolher GIF animado" : kind === "audio" ? "Escolher áudio"
         : kind === "font" ? "Escolher fonte (OTF, TTF ou TTC)" : "Escolher arquivo"
    fileMode: FileDialog.OpenFile
    nameFilters: importer.filtersFor(kind)
    onAccepted: dialog.picked(selectedFile.toString(), kind)
}
