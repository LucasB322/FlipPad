import QtQuick
import QtQuick.Dialogs

// Seletor de arquivos do sistema (V.3 fase 7). Fica num arquivo próprio, carregado por um Loader: se o módulo
// QtQuick.Dialogs faltar numa instalação, só o seletor deixa de existir (o resto do FlipPad funciona e arrastar um arquivo
// para a janela continua importando). No Android/iOS é o seletor nativo (galeria para "Foto").
FileDialog {
    id: dialog
    property string kind: "file"
    signal picked(string url, string kind)
    title: kind === "photo" ? qsTr("Escolher foto") : kind === "gif" ? qsTr("Escolher GIF animado") : kind === "audio" ? qsTr("Escolher áudio")
         : kind === "library" ? qsTr("Escolher sons para a biblioteca")
         : kind === "brushTip" ? qsTr("Escolher imagem para ponta de pincel (PNG com transparência)")
         : kind === "font" ? qsTr("Escolher fonte (OTF, TTF ou TTC)") : qsTr("Escolher arquivo")
    fileMode: FileDialog.OpenFile
    nameFilters: importer.filtersFor(kind === "library" ? "audio" : kind)
    onAccepted: dialog.picked(selectedFile.toString(), kind)
    // O arquivo escolhido vai para quem importa (antes do Mega Update este sinal não chegava a ninguém: escolher um arquivo
    // no seletor não fazia nada, só arrastar para a janela importava). "library": vai para os Albums.
    onPicked: (url, kind) => kind === "brushTip" ? brushes.importTip(url) : kind === "library"
              ? soundLibrary.importFiles([url], ["sfx", "music", "ambience", "foley", "voices"].indexOf(soundLibrary.category) >= 0
                                                ? soundLibrary.category : "sfx")
              : importer.openFile(url, kind)
}
