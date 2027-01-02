import QtQuick
import PaperCraft 1.0

// UMA PEÇA NA MONTAGEM DO ATELIÊ: erguida por alguém, ela desliza um pouco sobre a mesa enquanto desce e encaixa no
// lugar; a sombra fica na mesa, longe e macia no começo, e se junta à peça quando ela encosta. `progress` vem do relógio
// da montagem (AssemblyClock): a peça não tem animação própria.
//
// Antes da sua vez a peça está invisível, mas já no lugar (um toque nela funciona). Fora da montagem nada aqui existe: o
// deslocamento é zero e a sombra é descartada.
Item {
    id: placed
    property Item target: null
    property bool active: false      // a montagem está acontecendo
    property real progress: 1
    property real fromX: 0           // de onde vem, sobre a mesa (px)
    property real fromY: 0
    property real height3d: 34       // de que altura desce (px)
    property real shadowRadius: 18
    property bool casts: true        // conjuntos soltos (botões, etiquetas) não têm uma sombra só
    property Item caster: null       // quem faz a sombra, dentro do alvo (vazio: o alvo inteiro)
    property bool attach: true       // false: quem usa aplica `dx` e `dy` (o alvo já tem um deslocamento próprio)
    readonly property bool moving: active && progress > 0 && progress < 1
    readonly property real above: moving ? height3d * (1 - progress) : 0
    visible: false

    // a câmera vê a peça erguida mais acima (e um pouco à esquerda): a mesma convenção das paredes
    readonly property real dx: placed.moving ? placed.fromX * (1 - placed.progress) - 0.30 * placed.above : 0
    readonly property real dy: placed.moving ? placed.fromY * (1 - placed.progress) - 0.85 * placed.above : 0
    Translate { id: shift; x: placed.dx; y: placed.dy }
    Component.onCompleted: if (placed.target && placed.attach) placed.target.transform = [shift]
    // o mínimo de 0,4% (nem um nível de cor: não se vê) mantém a peça pintada e pronta enquanto espera a vez
    Binding { target: placed.target; property: "opacity"; value: Math.max(0.004, Math.min(1, placed.progress * 3.6)); when: placed.target !== null && placed.active }

    Loader {
        parent: placed.target
        active: placed.active && placed.casts && placed.target !== null
        z: -5
        sourceComponent: Component {
            CraftSurface {
                shadowOnly: true
                elevation: 24
                radius: placed.shadowRadius
                readonly property Item shape: placed.caster ? placed.caster : placed.target
                width: shape ? shape.width : 0
                height: shape ? shape.height : 0
                visible: placed.moving
                // só depois que a peça ficou opaca: antes disso a sombra apareceria através dela, escurecendo tudo por um quadro
                opacity: Math.min(1, placed.above / 9) * Math.max(0, Math.min(1, (placed.progress * 3.6 - 0.7) / 0.3))
                x: (placed.caster ? placed.caster.x : 0) + 0.60 * placed.above
                y: (placed.caster ? placed.caster.y : 0) + 1.30 * placed.above
            }
        }
    }
}
