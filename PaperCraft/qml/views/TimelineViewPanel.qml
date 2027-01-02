import QtQuick
import PaperCraft 1.0

// VISTA DA TIMELINE: zoom temporal, ajustar, centralizar o quadro atual e a altura das linhas. Uma fileira só; no celular
// estreito ela quebra em duas.
TimelinePopover {
    id: root
    property Item panel: null // a timeline mostrada (as contas de rolagem dependem da largura dela)
    readonly property real side: root.panel ? root.panel.toolSize : 35
    readonly property real rowWidth: 6 * root.side + 48 + 6 * flow.spacing
    tallWidth: root.rowWidth + 2 * root.padding + 2
    tallHeight: flow.implicitHeight
    contentHeight: flow.implicitHeight
    Flow {
        id: flow
        width: root.innerWidth
        spacing: Math.round(4 * Access.gap)
        FlipButton { objectName: "timelineZoomOutButton"; implicitWidth: root.side; implicitHeight: root.side; iconSize: 20; icon: "zoomOut"; onClicked: timeline.zoomBy(1 / 1.25) }
        FlipButton { objectName: "timelineZoomInButton"; implicitWidth: root.side; implicitHeight: root.side; iconSize: 20; icon: "zoomIn"; onClicked: timeline.zoomBy(1.25) }
        FlipButton { objectName: "timelineFitButton"; implicitWidth: root.side; implicitHeight: root.side; iconSize: 20; icon: "fit"; onClicked: root.panel.fitAll() }
        FlipButton { objectName: "centerPlayheadButton"; implicitWidth: root.side; implicitHeight: root.side; iconSize: 20; icon: "target"; onClicked: root.panel.centerPlayhead() }
        FlipButton { objectName: "rowsLessButton"; implicitWidth: root.side; implicitHeight: root.side; iconSize: 20; icon: "rowsLess"; onClicked: timeline.scaleRows(1 / 1.25, root.panel.rowH) }
        FlipButton { objectName: "rowsMoreButton"; implicitWidth: root.side; implicitHeight: root.side; iconSize: 20; icon: "rowsMore"; onClicked: timeline.scaleRows(1.25, root.panel.rowH) }
        FlipButton { objectName: "rowsAutoButton"; implicitWidth: Math.round(48 * Access.targetScale); implicitHeight: root.side; text: "A"; label: qsTr("Linhas automáticas"); active: timeline.rowHeight === 0; onClicked: timeline.autoRows() }
    }
}
