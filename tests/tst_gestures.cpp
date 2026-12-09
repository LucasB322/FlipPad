// Gestos do canvas (V.3 fase 6), sem interface: o reconhecedor (um dedo = ferramenta, dois ou mais = pan/pinça/rotação,
// toques de desfazer/refazer, pinça rápida = ajustar), os conflitos com a caneta e entre dedos, as preferências, e a
// matemática da vista girada.
#include <QtTest>

#include <cmath>

#include "stage/CanvasGestures.h"
#include "stage/StageView.h"

// π sem M_PI (não existe no MSVC) e sem <numbers> (o moc do Qt 6.4 não consegue ler esse cabeçalho)
constexpr double kPi = 3.14159265358979323846;

using namespace flippad;
using P = CanvasGestures::Point;
using Role = CanvasGestures::Role;

namespace {
// dois dedos a partir de um centro, com distância e ângulo
QList<P> two(QPointF c, double dist, double deg, int a = 1, int b = 2)
{
    const double r = deg * kPi / 180.0;
    const QPointF h(std::cos(r) * dist / 2, std::sin(r) * dist / 2);
    return {{a, c - h}, {b, c + h}};
}

bool close(double a, double b, double eps = 1e-6) { return std::abs(a - b) <= eps; }
} // namespace

class TstGestures : public QObject {
    Q_OBJECT
private slots:
    // ------------------------------------------------------------------------------------------ um dedo
    void oneFingerUsesTheToolRightAway()
    {
        CanvasGestures g;
        auto s = g.update({{7, {100, 100}}}, 0);
        QCOMPARE(s.role, Role::Tool);
        QVERIFY(s.toolBegin); // sem esperar: o traço começa no primeiro contato
        QCOMPARE(s.toolId, 7);
        s = g.update({{7, {130, 100}}}, 30);
        QVERIFY(s.toolMove);
        QCOMPARE(s.toolPos, QPointF(130, 100));
        QVERIFY(!s.view);
        s = g.update({}, 60);
        QVERIFY(s.toolEnd && s.toolCommit);
        QCOMPARE(s.role, Role::None);
    }

    void oneFingerPansWhenDrawingIsStylusOnly()
    {
        CanvasGestures g;
        GestureSettings set;
        set.fingerDraws = false;
        g.setSettings(set);
        auto s = g.update({{1, {100, 100}}}, 0);
        QCOMPARE(s.role, Role::Pan);
        QVERIFY(!s.toolBegin);
        s = g.update({{1, {105, 100}}}, 10);
        QVERIFY(!s.view); // dentro da folga: nada
        s = g.update({{1, {140, 120}}}, 20);
        QVERIFY(s.view);
        QCOMPARE(s.pan, QPointF(40, 20)); // o arraste inteiro, desde o toque
        s = g.update({{1, {150, 120}}}, 30);
        QCOMPARE(s.pan, QPointF(10, 0));
    }

    // ------------------------------------------------------------------------------------------ dois dedos
    void twoFingersTogetherCancelTheStrokeAndBecomeAGesture()
    {
        CanvasGestures g;
        g.update({{1, {100, 100}}}, 0);
        auto s = g.update(two({120, 100}, 80, 0), 80); // o segundo dedo chegou em 80 ms
        QCOMPARE(s.role, Role::Gesture);
        QVERIFY(s.toolEnd);
        QVERIFY(!s.toolCommit); // o "traço" do primeiro dedo é descartado
    }

    void aLateFingerWhileDrawingIsIgnored()
    {
        CanvasGestures g;
        g.update({{1, {100, 100}}}, 0);
        g.update({{1, {160, 100}}}, 100); // já desenhando
        auto s = g.update({{1, {170, 100}}, {2, {400, 300}}}, 600); // palma/dedo extra muito depois
        QCOMPARE(s.role, Role::Tool);
        QVERIFY(!s.toolEnd);
        QVERIFY(s.toolMove); // o traço continua
        QCOMPARE(s.toolPos, QPointF(170, 100));
        QVERIFY(!s.view);
        s = g.update({{2, {400, 300}}}, 700); // o dedo da ferramenta saiu, o extra ficou
        QVERIFY(s.toolEnd && s.toolCommit);
        QCOMPARE(s.role, Role::Ignored);
        s = g.update({{2, {500, 300}}}, 800);
        QVERIFY(!s.view && !s.toolBegin); // o que sobrou não desenha nem mexe na vista
    }

    void aStillFirstFingerStillJoinsAGestureLater()
    {
        CanvasGestures g;
        g.update({{1, {100, 100}}}, 0);
        g.update({{1, {103, 101}}}, 400); // parado (dentro da folga)
        auto s = g.update(two({100, 100}, 60, 0), 500);
        QCOMPARE(s.role, Role::Gesture);
        QVERIFY(s.toolEnd && !s.toolCommit);
    }

    void panPinchAndRotation()
    {
        CanvasGestures g;
        g.update(two({200, 200}, 100, 0), 0);
        auto s = g.update(two({204, 200}, 100, 0), 10);
        QVERIFY(!s.view); // dentro da folga: um toque não mexe na vista
        // pan: o centro anda 30 px
        s = g.update(two({230, 200}, 100, 0), 20);
        QVERIFY(s.view);
        QCOMPARE(s.pivot, QPointF(200, 200));
        QCOMPARE(s.pan, QPointF(30, 0));
        QVERIFY(close(s.scale, 1.0));
        // pinça: a distância dobra
        s = g.update(two({230, 200}, 200, 0), 30);
        QVERIFY(close(s.scale, 2.0));
        QCOMPARE(s.pivot, QPointF(230, 200));
        // rotação: 10° ainda não destravam (limite 15)...
        s = g.update(two({230, 200}, 200, 10), 40);
        QCOMPARE(s.rotation, 0.0);
        s = g.update(two({230, 200}, 200, 18), 50); // ...18° destravam
        QCOMPARE(s.rotation, 0.0);                  // a partir daqui gira junto, sem saltar o que passou
        s = g.update(two({230, 200}, 200, 30), 60);
        QVERIFY(close(s.rotation, 12.0, 1e-9));
        s = g.update({}, 70);
        QVERIFY(s.snapRotation);
        QVERIFY(s.action.isEmpty());
    }

    void zoomSensitivityAndDisabledParts()
    {
        CanvasGestures g;
        GestureSettings set;
        set.zoomSensitivity = 0.5;
        set.rotate = false;
        set.twoFingerPan = false;
        g.setSettings(set);
        g.update(two({200, 200}, 100, 0), 0);
        auto s = g.update(two({240, 200}, 400, 40), 10);
        QVERIFY(close(s.scale, 2.0)); // 4x na distância, sensibilidade 0,5 -> 2x
        QCOMPARE(s.rotation, 0.0);
        QCOMPARE(s.pan, QPointF(0, 0));
        // tudo desligado: dois dedos não viram gesto (o traço do primeiro continua)
        GestureSettings off;
        off.twoFingerPan = off.pinchZoom = off.rotate = false;
        off.undoGesture = off.redoGesture = QStringLiteral("none");
        g.setSettings(off);
        g.update({}, 20);
        g.update({{1, {10, 10}}}, 100);
        s = g.update({{1, {10, 10}}, {2, {50, 50}}}, 120);
        QCOMPARE(s.role, Role::Tool);
        QVERIFY(!s.toolEnd);
    }

    void fingerCountChangesDoNotJump()
    {
        CanvasGestures g;
        g.update(two({200, 200}, 100, 0), 0);
        g.update(two({240, 200}, 100, 0), 10);
        // um terceiro dedo entra longe: recomeça a medida, sem salto
        QList<P> three = two({240, 200}, 100, 0);
        three << P{3, {600, 500}};
        auto s = g.update(three, 20);
        QVERIFY(!s.view);
        three[2].pos += QPointF(30, 0);
        three[0].pos += QPointF(30, 0);
        three[1].pos += QPointF(30, 0);
        s = g.update(three, 30);
        QCOMPARE(s.pan, QPointF(30, 0));
        QVERIFY(close(s.scale, 1.0));
    }

    // ------------------------------------------------------------------------------------------ toques e ajuste
    void tapsUndoAndRedo()
    {
        CanvasGestures g;
        g.update(two({200, 200}, 100, 0), 0);
        auto s = g.update({}, 120);
        QCOMPARE(s.action, QStringLiteral("undo")); // dois dedos = desfazer (padrão)
        QList<P> three = two({200, 200}, 100, 0);
        three << P{3, {260, 260}};
        g.update(three, 1000);
        s = g.update({}, 1150);
        QCOMPARE(s.action, QStringLiteral("redo")); // três dedos = refazer (padrão)
        // dedos chegando um a um, rápido: ainda conta como toque de 3
        g.update({{1, {100, 100}}}, 2000);
        g.update(two({100, 100}, 60, 0), 2040);
        g.update(three, 2080);
        s = g.update(two({100, 100}, 60, 0), 2150);
        s = g.update({}, 2200);
        QCOMPARE(s.action, QStringLiteral("redo"));
        // demorado ou com movimento: não é toque
        g.update(two({200, 200}, 100, 0), 3000);
        s = g.update({}, 3400);
        QVERIFY(s.action.isEmpty());
        g.update(two({200, 200}, 100, 0), 4000);
        g.update(two({260, 200}, 100, 0), 4050);
        s = g.update({}, 4100);
        QVERIFY(s.action.isEmpty());
        // configurável: refazer com dois, desfazer desligado
        GestureSettings set;
        set.undoGesture = QStringLiteral("none");
        set.redoGesture = QStringLiteral("tap2");
        g.setSettings(set);
        g.update(two({200, 200}, 100, 0), 5000);
        QCOMPARE(g.update({}, 5100).action, QStringLiteral("redo"));
        g.update(three, 6000);
        QVERIFY(g.update({}, 6100).action.isEmpty());
    }

    void doubleTapWaitsToKnowIfItWasOneOrTwo()
    {
        CanvasGestures g;
        GestureSettings set;
        set.undoGesture = QStringLiteral("tap2");
        set.redoGesture = QStringLiteral("doubletap2");
        g.setSettings(set);
        g.update(two({200, 200}, 100, 0), 0);
        QVERIFY(g.update({}, 100).action.isEmpty()); // ainda não sabe
        QCOMPARE(g.pendingDeadline(), qint64(100 + CanvasGestures::kDoubleTapMs));
        g.update(two({200, 200}, 100, 0), 250);
        QCOMPARE(g.update({}, 330).action, QStringLiteral("redo")); // dois toques = refazer
        QCOMPARE(g.pendingDeadline(), qint64(-1));
        g.update(two({200, 200}, 100, 0), 1000);
        QVERIFY(g.update({}, 1100).action.isEmpty());
        QVERIFY(g.poll(1200).isEmpty());                         // ainda na janela
        QCOMPARE(g.poll(1100 + CanvasGestures::kDoubleTapMs + 1), QStringLiteral("undo")); // passou: era um só
    }

    void quickPinchInFitsTheStage()
    {
        CanvasGestures g;
        g.update(two({200, 200}, 300, 0), 0);
        g.update(two({200, 200}, 200, 0), 100);
        g.update(two({200, 200}, 120, 0), 200);
        QCOMPARE(g.update({}, 260).action, QStringLiteral("fit"));
        // devagar: é só um zoom
        g.update(two({200, 200}, 300, 0), 1000);
        g.update(two({200, 200}, 120, 0), 1400);
        QVERIFY(g.update({}, 1700).action.isEmpty());
        // desligado
        GestureSettings set;
        set.quickFit = false;
        g.setSettings(set);
        g.update(two({200, 200}, 300, 0), 2000);
        g.update(two({200, 200}, 120, 0), 2100);
        QVERIFY(g.update({}, 2150).action.isEmpty());
    }

    // ------------------------------------------------------------------------------------------ caneta e palma
    void stylusRejectsThePalm()
    {
        CanvasGestures g;
        // a palma encosta primeiro e começa um traço; a caneta chega: o traço da palma é descartado
        g.update({{1, {300, 400}}}, 0);
        auto s = g.stylusDown(40);
        QVERIFY(s.toolEnd && !s.toolCommit);
        QCOMPARE(s.role, Role::Ignored);
        s = g.update({{1, {320, 410}}}, 60);
        QVERIFY(!s.toolMove && !s.view);
        // com a caneta encostada, nenhum toque faz nada (nem dois dedos)
        s = g.update(two({300, 300}, 100, 0), 80);
        QVERIFY(!s.view && !s.toolBegin);
        g.update({}, 100);
        s = g.update(two({300, 300}, 100, 0), 120);
        QCOMPARE(s.role, Role::Ignored);
        QVERIFY(g.update({}, 150).action.isEmpty()); // nem o toque de desfazer
        g.stylusUp(200);
        // logo depois da caneta: um dedo sozinho não desenha...
        s = g.update({{4, {10, 10}}}, 300);
        QCOMPARE(s.role, Role::Ignored);
        QVERIFY(!s.toolBegin);
        // ...mas dois dedos juntos ainda são gesto (zoom com a outra mão)
        s = g.update(two({10, 10}, 80, 0), 350);
        QCOMPARE(s.role, Role::Gesture);
        g.update({}, 400);
        // passou o tempo de guarda: o dedo volta a desenhar
        QVERIFY(g.update({{5, {10, 10}}}, 200 + GestureSettings::kStylusGuardMs + 10).toolBegin);
        g.update({}, 900);
        // rejeição desligada: o dedo desenha mesmo com a caneta recente, e o traço do dedo é gravado se a caneta chegar
        GestureSettings set;
        set.palmRejection = false;
        g.setSettings(set);
        g.stylusUp(1000);
        QVERIFY(g.update({{6, {10, 10}}}, 1050).toolBegin);
        s = g.stylusDown(1100);
        QVERIFY(s.toolEnd && s.toolCommit);
    }

    void stylusDuringAGestureEndsIt()
    {
        CanvasGestures g;
        g.update(two({200, 200}, 100, 0), 0);
        g.update(two({240, 200}, 100, 0), 20);
        g.stylusDown(40);
        auto s = g.update(two({300, 200}, 100, 0), 60);
        QVERIFY(!s.view); // os dedos ficaram ignorados
        QVERIFY(g.update({}, 80).action.isEmpty());
    }

    void cancelDiscardsTheStroke()
    {
        CanvasGestures g;
        g.update({{1, {0, 0}}}, 0);
        auto s = g.cancel();
        QVERIFY(s.toolEnd && !s.toolCommit);
        QCOMPARE(g.role(), Role::None);
    }

    // ------------------------------------------------------------------------------------------ vista girada
    void rotatedViewMapsBothWaysAndKeepsThePivot()
    {
        StageView v;
        v.setStageSize(QSize(960, 540));
        v.setWorkspace(QRect(-960, -540, 2880, 1620));
        v.setViewportSize(QSizeF(800, 600));
        v.fit();
        const QPointF pivot(300, 200);
        const QPointF under = v.toStage(pivot);
        v.rotateAt(30, pivot);
        QCOMPARE(v.rotation(), 30.0);
        QVERIFY(QLineF(v.toStage(pivot), under).length() < 1e-9); // o ponto sob os dedos não se move
        for (const QPointF& p : {QPointF(0, 0), QPointF(123.5, 456.25), QPointF(-300, 900)})
            QVERIFY(QLineF(v.toStage(v.toViewport(p)), p).length() < 1e-9);
        QVERIFY(QLineF(v.stageToViewport().map(QPointF(100, 50)), v.toViewport(QPointF(100, 50))).length() < 1e-9);
        // zoom e pan continuam no referencial da tela
        const QPointF before = v.toStage(QPointF(400, 300));
        v.panBy(QPointF(50, 0));
        QVERIFY(QLineF(v.toViewport(before), QPointF(450, 300)).length() < 1e-9);
        v.zoomAt(2.0, pivot);
        QVERIFY(QLineF(v.toStage(pivot), v.toStage(pivot)).length() < 1e-9);
        // o retângulo visível cobre os 4 cantos da tela
        const QRectF vis = v.visibleStageRect();
        for (const QPointF& c : {QPointF(0, 0), QPointF(800, 0), QPointF(800, 600), QPointF(0, 600)})
            QVERIFY(vis.adjusted(-1e-6, -1e-6, 1e-6, 1e-6).contains(v.toStage(c)));
        QCOMPARE(v.stagePolygonInViewport().size(), 4);
        // ajustar endireita
        v.fit();
        QCOMPARE(v.rotation(), 0.0);
        // encaixe ao soltar: 86° vira 90°; 60° fica
        v.rotateAt(86, QPointF(400, 300));
        QVERIFY(v.snapRotation(8));
        QCOMPARE(v.rotation(), 90.0);
        v.rotateAt(-30, QPointF(400, 300));
        QVERIFY(!v.snapRotation(8));
        QVERIFY(close(v.rotation(), 60.0, 1e-9));
        // volta inteira normaliza
        v.rotateAt(300, QPointF(400, 300));
        QVERIFY(close(v.rotation(), 0.0, 1e-9));
    }
};

QTEST_MAIN(TstGestures)
#include "tst_gestures.moc"
