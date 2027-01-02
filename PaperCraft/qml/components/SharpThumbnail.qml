import QtQuick
import QtQuick.Window
import FlipPad 1.0

// A miniatura de uma célula na densidade da tela. O ThumbnailItem (C++) gera a imagem no seu tamanho lógico; aqui ele é
// pedido maior e mostrado reduzido, para ficar nítido em celulares e telas de alta densidade.
Item {
    id: root
    property alias renderer: thumb.renderer
    property alias frameId: thumb.frameId
    property alias layerId: thumb.layerId
    property alias revision: thumb.revision
    readonly property real dense: Math.max(1, Math.min(3, Math.round(Screen.devicePixelRatio)))
    ThumbnailItem {
        id: thumb
        width: Math.max(1, Math.floor(root.width)) * root.dense
        height: Math.max(1, Math.floor(root.height)) * root.dense
        scale: 1 / root.dense
        transformOrigin: Item.TopLeft
        // um pixel da tela para cada pixel da miniatura (e não `dense` vezes mais)
        textureSize: root.dense > 1 ? Qt.size(width, height) : Qt.size(0, 0)
    }
}
