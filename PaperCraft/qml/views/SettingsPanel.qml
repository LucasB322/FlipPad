import QtQuick
import PaperCraft 1.0

// As Configurações dentro do editor: a mesma peça do Teatro (SettingsBook), numa janela de cartolina que se move e se recolhe
// como as outras. Tudo é gravado nas preferências, não no projeto.
Item {
    id: root
    property alias page: book.page
    readonly property Theme theme: Theme {}
    signal closeRequested()
    signal inputRequested(string tab) // gestos ou atalhos
    signal assemblyRequested()        // ver a montagem do ateliê de novo
    function show(page, what) { book.show(page, what || "") }
    implicitHeight: 620
    PaperPanel { seedKey: "SettingsPanel" }
    SettingsBook {
        id: book
        objectName: "settingsBook"
        anchors.fill: parent
        anchors.margins: 10
        anchors.bottomMargin: 18
        inEditor: true
        page: "geral"
        onCloseRequested: root.closeRequested()
        onInputRequested: (tab) => root.inputRequested(tab)
        onAssemblyRequested: root.assemblyRequested()
        onLessonStarted: root.closeRequested()
    }
}
