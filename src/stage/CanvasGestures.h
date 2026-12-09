#pragma once
#include <QList>
#include <QPointF>
#include <QString>
#include <QStringList>

namespace flippad {

// Preferências dos gestos (V.3 fase 6). Só valores: quem grava é o app, quem usa é o reconhecedor e a vista.
struct GestureSettings {
    // Stage
    bool twoFingerPan = true;       // arrastar a vista com dois dedos
    bool pinchZoom = true;          // pinça = zoom
    bool rotate = true;             // girar a vista com dois dedos
    bool quickFit = true;           // pinça rápida para dentro = ajustar o Stage à tela (e endireitar)
    QString undoGesture = QStringLiteral("tap2");  // "none", "tap2", "tap3", "doubletap2"
    QString redoGesture = QStringLiteral("tap3");
    bool fingerDraws = true;        // um dedo usa a ferramenta; desligado = um dedo move a vista (desenho só com a caneta)
    bool palmRejection = true;      // caneta encostada (ou que acabou de sair): toques não desenham
    bool rotateSnap = true;         // ao soltar perto de 0/90/180/270°, encaixa
    double zoomSensitivity = 1.0;   // 0,5..2 (expoente do fator da pinça e da roda)
    double rotateThreshold = 15.0;  // graus de giro até a rotação "destravar" (evita girar sem querer ao dar zoom)
    // timeline e folhear
    double timelineZoomSensitivity = 1.0; // 0,5..2
    double flipSensitivity = 1.0;         // 0,5..3: quadros por arraste na tira de folhear
    bool followPlayhead = true;           // a timeline centraliza o playhead durante a reprodução
    // acessibilidade
    bool reduceMotion = false;            // sem animações de "quique"

    static constexpr int kStylusGuardMs = 600; // depois de levantar a caneta, um dedo sozinho não desenha
    static QStringList tapGestures() { return {QStringLiteral("none"), QStringLiteral("tap2"), QStringLiteral("tap3"), QStringLiteral("doubletap2")}; }
    bool operator==(const GestureSettings&) const = default;
};

// Reconhecedor dos gestos de toque do canvas (sem Qt Quick, testável com pontos e tempos sintéticos).
//
// Papéis de um toque:
//   Tool ...... um dedo usa a ferramenta atual (desenhar, selecionar, mover...) — começa NA HORA, sem esperar;
//   Pan ....... um dedo arrasta a vista (preferência "desenho só com a caneta");
//   Gesture ... dois ou mais dedos: pan + pinça + rotação; toque rápido sem mover = desfazer/refazer (configurável);
//               pinça rápida para dentro = ajustar à tela;
//   Ignored ... palma: a caneta está encostada (ou acabou de sair, para um dedo sozinho), ou dedos extras que chegam
//               tarde enquanto um dedo já desenha.
// Conflitos resolvidos aqui (e testados):
//   - segundo dedo em até kJoinMs depois do primeiro (ou com o primeiro ainda parado) = gesto, e o traço do primeiro é
//     DESCARTADO; depois disso, um dedo extra é ignorado e o traço continua (uma palma não apaga o que se desenhou);
//   - caneta encostando durante um gesto: o gesto termina e os dedos ficam ignorados até saírem da tela;
//   - nada de pan/zoom antes de algum dedo andar kSlop: toques rápidos não mexem na vista;
//   - a rotação só começa depois de kRotate graus acumulados (dar zoom não gira sem querer).
class CanvasGestures {
public:
    enum class Role { None, Tool, Pan, Gesture, Ignored };
    struct Point {
        int id = 0;
        QPointF pos;
    };
    // O que fazer depois de um evento.
    struct Step {
        Role role = Role::None;
        bool toolBegin = false;   // começar a ferramenta no ponto `toolPos` (dedo `toolId`)
        bool toolMove = false;
        bool toolEnd = false;     // terminar a ferramenta...
        bool toolCommit = false;  // ...gravando (true) ou descartando (false)
        int toolId = -1;
        QPointF toolPos;
        // vista (aplicar nesta ordem): zoom e rotação em torno de `pivot`, depois arrastar `pan` (pixels da vista)
        bool view = false;
        QPointF pivot;
        double scale = 1.0;
        double rotation = 0.0;
        QPointF pan;
        bool snapRotation = false; // fim de um gesto que girou: encaixar em 0/90/180/270 se perto
        QString action;            // "undo", "redo" ou "fit" (fim do gesto)
    };

    static constexpr qint64 kJoinMs = 250;   // dois dedos "juntos"
    static constexpr qint64 kTapMs = 300;    // duração máxima de um toque de 2/3 dedos
    static constexpr qint64 kDoubleTapMs = 350;
    static constexpr qint64 kQuickFitMs = 450;
    static constexpr double kQuickFitScale = 0.6; // pinçou para menos de 60% da distância inicial
    static constexpr double kSlop = 10.0;    // pixels da tela

    void setSettings(const GestureSettings& settings) { settings_ = settings; }
    const GestureSettings& settings() const { return settings_; }

    // Caneta (rejeição de palma). `t` em ms de um relógio monotônico.
    Step stylusDown(qint64 t);
    void stylusUp(qint64 t);
    bool isStylusDown() const { return stylusDown_; }

    // A cada evento de toque: TODOS os dedos que continuam na tela (sem os que saíram), e o tempo.
    Step update(const QList<Point>& active, qint64 t);
    // Toque cancelado pelo sistema: termina tudo descartando.
    Step cancel();
    // Ações adiadas (toque de dois dedos esperando para ver se vira duplo toque): chamar quando o tempo passar.
    QString poll(qint64 t);
    qint64 pendingDeadline() const { return pendingTap_ ? pendingTapAt_ + kDoubleTapMs : -1; }

    Role role() const { return role_; }

private:
    QString actionForTap(int fingers, qint64 t);
    void baseline(const QList<Point>& active);

    GestureSettings settings_;
    Role role_ = Role::None;
    bool stylusDown_ = false;
    qint64 stylusUpAt_ = -1'000'000;
    // dedo da ferramenta
    int toolId_ = -1;
    qint64 firstDownAt_ = 0;
    bool softIgnore_ = false; // ignorado só por ser logo depois da caneta: dois dedos juntos ainda viram gesto
    QPointF firstDownPos_;
    bool firstMoved_ = false;
    // gesto
    qint64 gestureStart_ = 0;
    int maxFingers_ = 0;
    bool moved_ = false;
    QList<int> ids_;          // dedos acompanhados (os dois primeiros definem escala e ângulo)
    QPointF lastCentroid_;
    double lastDistance_ = 0;
    double lastAngle_ = 0;
    double startDistance_ = 0;
    QList<QPointF> startPos_;
    double totalScale_ = 1.0;
    double pendingRotation_ = 0.0; // giro acumulado antes de destravar
    bool rotating_ = false;
    bool rotated_ = false;
    // duplo toque
    bool pendingTap_ = false;
    qint64 pendingTapAt_ = 0;
};

} // namespace flippad
