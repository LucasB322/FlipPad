import QtQuick

// Um vinco no papelão (separa grupos): um risco escuro com a quina de baixo clara.
Item {
    id: root
    property bool vertical: false
    property real length: 40
    implicitWidth: vertical ? 2 : length
    implicitHeight: vertical ? length : 2
    Rectangle { width: root.vertical ? 1 : parent.width; height: root.vertical ? parent.height : 1; color: "#6A3C2008" }
    Rectangle { x: root.vertical ? 1 : 0; y: root.vertical ? 0 : 1; width: root.vertical ? 1 : parent.width; height: root.vertical ? parent.height : 1; color: "#4AFFF6E0" }
}
