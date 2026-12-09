import QtQuick
import QtQuick.Shapes
import FlipPad 1.0

// Ícones desenhados "à mão" (ateliê, V.3 redesign): os caminhos SVG numa grade de 24x24 passam pelo Atelier.sketch,
// que dá a cada um um leve tremor de lápis (sempre o mesmo para o mesmo ícone), mais uma segunda passada fraca do lápis.
Item {
    id: root
    property string name: ""
    property color color: "#2B3040"
    property real size: 24

    width: size
    height: size
    implicitWidth: size   // para os layouts reservarem o espaço do ícone
    implicitHeight: size

    readonly property var outline: ({
        "pencil": "M5 19l1-4L16 5l3 3L9 18z M14 7l3 3",
        "eraser": "M4 15.5L13.5 6l5.5 5.5L10 21H6z M9 10.5l5.5 5.5",
        "undo": "M9 5L4 10l5 5 M4 10h10a5.5 5.5 0 0 1 0 11h-4",
        "redo": "M15 5l5 5-5 5 M20 10H10a5.5 5.5 0 0 0 0 11h4",
        "trash": "M5 7h14 M9 7V4.5h6V7 M7 7l1 13h8l1-13 M10 11v5 M14 11v5",
        "plus": "M12 5v14 M5 12h14",
        "minus": "M5 12h14",
        "chevronLeft": "M15 5l-7 7 7 7",
        "chevronRight": "M9 5l7 7-7 7",
        "chevronUp": "M5 15l7-7 7 7",
        "chevronDown": "M5 9l7 7 7-7",
        "duplicate": "M9 9h11v11H9z M5 15V4h11",
        "onion": "M14 12a5 5 0 1 1-10 0a5 5 0 1 1 10 0z M20 12a5 5 0 1 1-10 0a5 5 0 1 1 10 0z",
        "grid": "M4 4h16v16H4z M4 9.3h16 M4 14.7h16 M9.3 4v16 M14.7 4v16",
        "eye": "M2 12s4-7 10-7 10 7 10 7-4 7-10 7S2 12 2 12z M12 9a3 3 0 1 0 0 6 3 3 0 0 0 0-6z",
        "eyeOff": "M2 12s4-7 10-7 10 7 10 7-4 7-10 7S2 12 2 12z M3 3l18 18",
        "lock": "M6 11h12v9H6z M8 11V8a4 4 0 0 1 8 0v3",
        "unlock": "M6 11h12v9H6z M8 11V8a4 4 0 0 1 7.7-1.5",
        "folder": "M3 7h6l2 2h10v10H3z",
        "save": "M5 4h12l3 3v13H5z M8 4v5h8V4 M8 20v-6h8v6",
        "layers": "M12 3l9 5-9 5-9-5z M3 12l9 5 9-5 M3 16l9 5 9-5",
        "close": "M6 6l12 12 M18 6L6 18",
        "move": "M12 3v18 M3 12h18 M12 3l-3 3 M12 3l3 3 M12 21l-3-3 M12 21l3-3 M3 12l3-3 M3 12l3 3 M21 12l-3-3 M21 12l-3 3",
        "hand": "M8 13V6.5a1.5 1.5 0 0 1 3 0V12 M11 11V4.5a1.5 1.5 0 0 1 3 0V12 M14 11V6a1.5 1.5 0 0 1 3 0v8a7 7 0 0 1-7 7c-2.5 0-4-1.2-5.3-3.2L3.5 15.5a1.4 1.4 0 0 1 2.3-1.6L8 16",
        "zoomIn": "M10.5 4a6.5 6.5 0 1 1 0 13a6.5 6.5 0 1 1 0-13z M15.5 15.5L20 20 M10.5 7.5v6 M7.5 10.5h6",
        "zoomOut": "M10.5 4a6.5 6.5 0 1 1 0 13a6.5 6.5 0 1 1 0-13z M15.5 15.5L20 20 M7.5 10.5h6",
        "fit": "M4 9V4h5 M20 9V4h-5 M4 15v5h5 M20 15v5h-5 M8 8h8v8H8z",
        "expand": "M4 9V4h5 M4 4l6 6 M20 9V4h-5 M20 4l-6 6 M4 15v5h5 M4 20l6-6 M20 15v5h-5 M20 20l-6-6",
        "shrink": "M10 4v6H4 M10 10L4 4 M14 4v6h6 M14 10l6-6 M10 20v-6H4 M10 14l-6 6 M14 20v-6h6 M14 14l6 6",
        "export": "M12 15V3 M7.5 7.5L12 3l4.5 4.5 M5 13v7h14v-7",
        "settings": "M4 7h10 M18 7h2 M16 5v4 M4 17h3 M11 17h9 M9 15v4 M4 12h5 M13 12h7 M11 10v4",
        "smudge": "M9 3.5c1.7 0 2.8 1.3 2.8 3V12 M11.8 9.5V5.8a1.5 1.5 0 0 1 3 0V12 M14.8 9.5a1.5 1.5 0 0 1 3 0v4.2a7 7 0 0 1-7 7H10a4.5 4.5 0 0 1-4.5-4.5V8.5 M3 21c3-1 5-1 8 0",
        "eyedropper": "M14.5 4.5a2.1 2.1 0 0 1 3 0l2 2a2.1 2.1 0 0 1 0 3L17 12l-5-5z M12.5 7.5L5 15v4h4l7.5-7.5",
        "brushes": "M20 4l-7.5 7.5 M12.5 11.5l1 1 M10.5 12.5c-2 0-3.5 1.5-3.5 3.5 0 1.5-1 2.5-3 3 3 1.2 7 .8 8.3-1.6.9-1.7.2-3.7-1.8-4.9z",
        "star": "M12 3.5l2.6 5.3 5.9.9-4.3 4.1 1 5.8L12 16.8l-5.2 2.8 1-5.8-4.3-4.1 5.9-.9z",
        "palette": "M12 3a9 9 0 0 0 0 18c1.2 0 1.8-.8 1.8-1.7 0-1.2-1-1.6-1-2.6 0-.9.7-1.5 1.7-1.5H17a4 4 0 0 0 4-4C21 6.5 17 3 12 3z M7.5 11.5h.01 M10 7.5h.01 M14.5 7.5h.01",
        "import": "M12 3v12 M7.5 10.5L12 15l4.5-4.5 M5 13v7h14v-7",
        "restore": "M4 12a8 8 0 1 0 2.4-5.7 M4 4v4.5h4.5",
        "copy": "M9 9h10v11H9z M5 15V4h10",
        "cut": "M6.5 18.5a2.5 2.5 0 1 0 0-.01 M17.5 18.5a2.5 2.5 0 1 0 0-.01 M8.5 16.5L18 4 M15.5 16.5L6 4",
        "paste": "M8 5H6v15h12V5h-2 M9 3h6v4H9z M9 12h6 M9 16h4",
        "flipH": "M12 3v18 M9 7L4 17h5z M15 7l5 10h-5z",
        "flipV": "M3 12h18 M7 9L17 4v5z M7 15l10 5v-5z",
        "eraseAll": "M5 5l14 14 M19 5L5 19",
        "oneshot": "M4 12h12 M12 7l5 5-5 5 M20 5v14",
        "loop": "M17 4l3 3-3 3 M20 7H9a5 5 0 0 0-5 5 M7 20l-3-3 3-3 M4 17h11a5 5 0 0 0 5-5",
        "pingpong": "M4 9h16 M16 5l4 4-4 4 M20 15H4 M8 11l-4 4 4 4",
        "select": "M5 5h3 M11 5h2 M16 5h3v3 M19 11v2 M19 16v3h-3 M13 19h-2 M8 19H5v-3 M5 13v-2 M5 8V5",
        "target": "M12 3v4 M12 17v4 M3 12h4 M17 12h4 M12 8a4 4 0 1 0 0 8 4 4 0 1 0 0-8",
        "merge": "M6 4v5a6 6 0 0 0 6 6 6 6 0 0 0 6-6V4 M12 15v6 M9 18l3 3 3-3",
        "clock": "M12 3a9 9 0 1 0 0 18 9 9 0 1 0 0-18 M12 7v5l3 2",
        "wand": "M4 20L15 9 M13 7l4 4 M18 3v4 M16 5h4 M20 11v2 M19 12h2 M9 3v2 M8 4h2",
        "lasso": "M12 5c4.4 0 8 2 8 4.5S16.4 14 12 14 4 12 4 9.5 7.6 5 12 5z M7 13c-1 1.5-.5 3.5 1.5 4 M8.5 17c0 1.8-1 3-2.5 3.5",
        "ellipse": "M12 5c4.4 0 8 3.1 8 7s-3.6 7-8 7-8-3.1-8-7 3.6-7 8-7z",
        "transform": "M4 4h3v3H4z M17 4h3v3h-3z M4 17h3v3H4z M17 17h3v3h-3z M7 5.5h10 M7 18.5h10 M5.5 7v10 M18.5 7v10",
        "filter": "M11 3l1.8 4.7 4.7 1.8-4.7 1.8L11 16l-1.8-4.7L4.5 9.5l4.7-1.8z M18 14l.9 2.1 2.1.9-2.1.9-.9 2.1-.9-2.1-2.1-.9 2.1-.9z",
        "invert": "M12 3a9 9 0 1 0 0 18 9 9 0 1 0 0-18z M12 3v18 M12 7h4 M12 11h6 M12 15h5",
        "rotateLeft": "M5 12a7 7 0 1 0 2-4.9 M5 4v4h4",
        "rotateRight": "M19 12a7 7 0 1 1-2-4.9 M19 4v4h-4",
        "check": "M5 12.5l4.5 4.5L19 7.5",
        "magnet": "M6 4v8a6 6 0 0 0 12 0V4 M6 8h3 M15 8h3 M9 4v8a3 3 0 0 0 6 0V4",
        "ratio": "M4 7h10v10H4z M14 12h6 M17 9l3 3-3 3",
        "alignLeft": "M4 3v18 M8 7h10v4H8z M8 14h6v4H8z",
        "alignHCenter": "M12 3v18 M7 7h10v4H7z M9 14h6v4H9z",
        "alignRight": "M20 3v18 M6 7h10v4H6z M10 14h6v4h-6z",
        "alignTop": "M3 4h18 M7 8v10h4V8z M14 8v6h4V8z",
        "alignVCenter": "M3 12h18 M7 7v10h4V7z M14 9v6h4V9z",
        "alignBottom": "M3 20h18 M7 6v10h4V6z M14 10v6h4v-6z",
        "alignCenter": "M12 3v4 M12 17v4 M3 12h4 M17 12h4 M8 8h8v8H8z",
        "frames": "M3 6h5v12H3z M10 6h5v12h-5z M17 6h4v12h-4z",
        "replay": "M5 5v14 M9.5 5.5v13L20 12z",
        "rowsMore": "M4 5h16v6H4z M4 14h16v6H4z M12 2v2 M12 20v2",
        "rowsLess": "M4 8h16v3H4z M4 13h16v3H4z M12 4v3 M12 17v3",
        "keyboard": "M3 7h18v11H3z M6 10h1 M9 10h1 M12 10h1 M15 10h1 M18 10h1 M6 14h1 M8.5 14h7 M18 14h1",
        "book": "M4 5c3-1 6-1 8 1v13c-2-2-5-2-8-1z M20 5c-3-1-6-1-8 1v13c2-2 5-2 8-1z"
        ,"text": "M5 5.5h14 M12 5.5V19 M9 19h6",
        "audio": "M9 17.5V5.5l10-2v12 M9 17.5a2.8 2.8 0 1 1-5.6 0a2.8 2.8 0 1 1 5.6 0z M19 15.5a2.8 2.8 0 1 1-5.6 0a2.8 2.8 0 1 1 5.6 0z",
        "mic": "M9 5a3 3 0 0 1 6 0v6a3 3 0 0 1-6 0z M5.5 11a6.5 6.5 0 0 0 13 0 M12 17.5V21 M8.5 21h7",
        "image": "M3 5h18v14H3z M3 16l5-5 4 4 3-3 6 6 M16 8.5a1.5 1.5 0 1 0 0.01 0",
        "file": "M6 3h8l4 4v14H6z M14 3v4h4",
        "bold": "M7 4.5h6a3.6 3.6 0 0 1 0 7.2H7z M7 11.7h7.2a3.7 3.7 0 0 1 0 7.4H7z",
        "italic": "M10 4.5h8 M6 19.5h8 M14 4.5l-4 15",
        "gif": "M3 6h18v12H3z M8.5 10h-2v4h2v-2 M12 10v4 M18 10h-2.5v4 M15.5 12h2",
        "theater": "M3 4h18 M4 4v16 M20 4v16 M4 4c0 6 3 9 7 9 M20 4c0 6-3 9-7 9 M4 20h16 M9 20v-3 M15 20v-3",
        "search": "M10.5 4a6.5 6.5 0 1 1 0 13a6.5 6.5 0 1 1 0-13z M15.5 15.5L20.5 20.5",
        "more": "M6 12h.01 M12 12h.01 M18 12h.01",
        "folderPlus": "M3 7h6l2 2h10v10H3z M12 11.5v5 M9.5 14h5",
        "rename": "M4 20h4l10-10-4-4L4 16z M13.5 6.5l4 4 M14 20h6",
        "arrowLeft": "M19 12H5 M11 6l-6 6 6 6",
        "sort": "M7 4v16 M4 7l3-3 3 3 M17 20V4 M14 17l3 3 3-3",
        "sparkle": "M12 3l1.8 5.2L19 10l-5.2 1.8L12 17l-1.8-5.2L5 10l5.2-1.8z"
    })
    readonly property var solid: ({
        "play": "M7 4.5l13 7.5-13 7.5z",
        "pause": "M6 4h4.5v16H6z M13.5 4H18v16h-4.5z",
        "rewind": "M5 5h3v14H5z M20 5.5v13L9.5 12z",
        "starFilled": "M12 3.5l2.6 5.3 5.9.9-4.3 4.1 1 5.8L12 16.8l-5.2 2.8 1-5.8-4.3-4.1 5.9-.9z",
        "record": "M12 5.5a6.5 6.5 0 1 0 0.01 0z",
        "stop": "M6.5 6.5h11v11h-11z"
    })

    Shape {
        width: 24
        height: 24
        scale: root.size / 24
        transformOrigin: Item.TopLeft
        ShapePath { // segunda passada do lápis: mais fina, clara e um pouco fora do traço principal
            strokeColor: root.outline[root.name] !== undefined && root.size >= 18 ? Qt.rgba(root.color.r, root.color.g, root.color.b, 0.28) : "transparent"
            strokeWidth: 1.1
            fillColor: "transparent"
            capStyle: ShapePath.RoundCap
            joinStyle: ShapePath.RoundJoin
            PathSvg { path: root.outline[root.name] !== undefined && root.size >= 18 ? Atelier.sketch(root.name, root.outline[root.name], 1) : "M0 0" }
        }
        ShapePath {
            strokeColor: root.outline[root.name] !== undefined ? root.color : "transparent"
            strokeWidth: 2.2
            fillColor: "transparent"
            capStyle: ShapePath.RoundCap
            joinStyle: ShapePath.RoundJoin
            PathSvg { path: root.outline[root.name] !== undefined ? Atelier.sketch(root.name, root.outline[root.name]) : "M0 0" }
        }
        ShapePath {
            strokeColor: "transparent"
            fillColor: root.solid[root.name] !== undefined ? root.color : "transparent"
            PathSvg { path: root.solid[root.name] !== undefined ? Atelier.sketch(root.name, root.solid[root.name]) : "M0 0" }
        }
    }
}
