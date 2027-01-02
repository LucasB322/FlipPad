// A ABERTURA 3D: a maquete do FlipPad montada na mesa. O que se confere:
//  - a cena é tridimensional de verdade (perspectiva, dobras presas pela aresta, espessura, sombras que andam com a peça,
//    paralaxe quando a câmera se mexe) e cabe em qualquer tela;
//  - ela nunca segura nem esconde nada: espera a peça e perdoa engasgos só até um limite, o final só começa com o
//    aplicativo pronto, tocar pula, o erro aparece, e o progresso é o de verdade;
//  - termina em cima da logo do Teatro, que já está pronto embaixo dela.
// Roda duas vezes no ctest: com o desenho por software e com a cena gráfica da placa de vídeo (sem placa: QRhi "null").
#include <QPainter>
#include <QSignalSpy>

#include <cmath>
#include <map>
#include <set>

#include "Diorama.h"
#include "DioramaArt.h"
#include "DioramaItem.h"
#include "DioramaStudio.h"
#include "Rig.h"
#include "app/QmlTypes.h"

using namespace flippad;
using namespace flippad::papercraft;
using namespace flippad::papercraft::testing;
using namespace flippad::papercraft::diorama;
namespace art = flippad::papercraft::diorama::art;

namespace {

const Element* find(const std::vector<Element>& frame, int image)
{
    for (const Element& e : frame)
        if (e.image == image)
            return &e;
    return nullptr;
}

QPolygonF outline(const Element& e)
{
    const QRectF r = imageRect(e.image);
    QPolygonF p;
    for (const QPointF& c : {r.topLeft(), r.topRight(), r.bottomRight(), r.bottomLeft()})
        p << e.map.map(c);
    return p;
}

double far(QPointF a, QPointF b) { return std::hypot(a.x() - b.x(), a.y() - b.y()); }

bool softwareScene(QQuickWindow* w) { return w->rendererInterface()->graphicsApi() == QSGRendererInterface::Software; }

const std::vector<QSizeF> kScreens = {{1180, 720},  {1920, 1080}, {2560, 1440}, {3440, 1440}, {1366, 768}, {1024, 768}, {768, 1024},
                                      {820, 1180},  {390, 844},   {360, 640},   {412, 915},   {320, 568},  {844, 390},  {640, 360},
                                      {1000, 1000}, {360, 360}};

} // namespace

class TstAbertura : public QObject {
    Q_OBJECT
private slots:
    void initTestCase()
    {
        registerQmlTypes();
        qunsetenv("FLIPPAD_SEM_MONTAGEM");
    }

    // ---------------------------------------------------------------- a cena
    void theModelIsSeenInPerspective()
    {
        const Layout l = layoutFor(QSizeF(1180, 720));
        const std::vector<Element> f = frame(l, kIntro + 0.5, -1, 0);
        const Element* top = find(f, art::ImgSlabTop);
        QVERIFY(top);
        QVERIFY(top->map.type() == QTransform::TxProject); // não é uma imagem esticada: é um plano no espaço
        const double back = far(top->map.map(QPointF(0, 0)), top->map.map(QPointF(art::kSlabW, 0)));
        const double front = far(top->map.map(QPointF(0, art::kSlabD)), top->map.map(QPointF(art::kSlabW, art::kSlabD)));
        QVERIFY2(front > back * 1.12, qPrintable(QStringLiteral("frente %1, fundo %2").arg(front).arg(back)));
        // a espessura da placa aparece, e a frente da caixa está de pé (mais baixa na tela que o tampo, sem se misturar)
        const Element* edge = find(f, art::ImgSlabFront);
        QVERIFY(edge);
        QVERIFY(outline(*edge).boundingRect().height() > 8);
        const Element* deck = find(f, art::ImgBoxTop);
        const Element* face = find(f, art::ImgBoxFront);
        QVERIFY(deck && face);
        QVERIFY(outline(*face).boundingRect().center().y() > outline(*deck).boundingRect().bottom());
        // cada letra e o caderno têm laterais: a mesma silhueta repetida um pouco mais atrás
        int slices = 0;
        for (const Element& e : f)
            slices += e.image == art::ImgLetterEdge0;
        QVERIFY(slices >= 3);
    }

    // As abas são presas pela dobra: em qualquer instante da montagem, a aresta da aba é a aresta do tampo.
    void theBoxFoldsAlongItsEdges()
    {
        const Layout l = layoutFor(QSizeF(1180, 720));
        double flat = 0, folded = 1e9;
        for (double t = 0.32; t < kIntro; t += 0.03) {
            const std::vector<Element> f = frame(l, t, -1, 0);
            const Element* top = find(f, art::ImgBoxTop);
            QVERIFY2(top, qPrintable(QString::number(t)));
            const auto hinge = [&](int image, QPointF a, QPointF b, QPointF c, QPointF d) {
                const Element* flap = find(f, image);
                return !flap || (far(flap->map.map(a), top->map.map(c)) < 0.6 && far(flap->map.map(b), top->map.map(d)) < 0.6);
            };
            QVERIFY2(hinge(art::ImgBoxFront, {0, 0}, {art::kBoxW, 0}, {0, art::kBoxD}, {art::kBoxW, art::kBoxD}), qPrintable(QString::number(t)));
            const Element* front = find(f, art::ImgBoxFront);
            QVERIFY(front);
            const double height = far(front->map.map(QPointF(art::kBoxW / 2, 0)), front->map.map(QPointF(art::kBoxW / 2, art::kBoxH)));
            if (t < 0.5)
                flat = std::max(flat, height);
            folded = std::min(folded, height);
        }
        QVERIFY2(folded < flat * 0.9, qPrintable(QStringLiteral("aberta %1, dobrada %2").arg(flat).arg(folded)));
    }

    // A sombra é projetada na superfície de baixo: longe quando a peça está alta, junto dela quando pousa.
    void theShadowsFollowThePieces()
    {
        const Layout l = layoutFor(QSizeF(1180, 720));
        const auto apart = [&](double t) {
            const std::vector<Element> f = frame(l, t, -1, 0);
            const Element* piece = find(f, art::ImgPageFront);
            const Element* shadow = nullptr;
            for (int level = 0; level < 4 && !shadow; ++level)
                shadow = find(f, art::shadowOf(art::ImgPageFront, level));
            if (!piece || !shadow)
                return -1.0;
            const QPointF middle = imageRect(art::ImgPageFront).center();
            const QPointF by = shadow->map.map(middle) - piece->map.map(middle);
            return by.x() > 0 && by.y() > 0 ? std::hypot(by.x(), by.y()) : -2.0; // para a direita e para baixo: a luz vem do alto à esquerda
        };
        const double high = apart(1.80), low = apart(1.95), landed = apart(2.4);
        QVERIFY2(high > low && low > landed && landed >= 0 && landed < high / 5,
                 qPrintable(QStringLiteral("%1 > %2 > %3").arg(high).arg(low).arg(landed)));
        // e a claridade de cada face sai da luz: o que está deitado recebe mais que o que está de pé, e o de costas, quase nada
        QVERIFY(brightness({0, 1, 0}) > brightness({0, 0, 1}));
        QVERIFY(brightness({0, 0, 1}) > brightness({1, 0, 0}));
    }

    // Esperando, a câmera respira: o que está perto anda mais na tela do que o que está longe (paralaxe).
    void theIdleCameraShowsTheDepth()
    {
        const Layout l = layoutFor(QSizeF(1180, 720));
        const std::vector<Element> a = frame(l, kIntro + 3.0, -1, 0), b = frame(l, kIntro + 7.0, -1, 0);
        const auto moved = [&](int image, QPointF p) { return find(b, image)->map.map(p).x() - find(a, image)->map.map(p).x(); };
        const double nearMove = moved(art::ImgSlabTop, {art::kSlabW / 2, art::kSlabD}), farMove = moved(art::ImgSlabTop, {art::kSlabW / 2, 0});
        QVERIFY2(std::abs(nearMove - farMove) > 6, qPrintable(QStringLiteral("perto %1, longe %2").arg(nearMove).arg(farMove)));
    }

    void theSameInstantIsAlwaysTheSameFrame()
    {
        const Layout l = layoutFor(QSizeF(900, 600));
        for (const double t : {0.4, 1.3, 2.2, 5.0}) {
            const std::vector<Element> a = frame(l, t, 0.4, 0.3), b = frame(l, t, 0.4, 0.3);
            QCOMPARE(a.size(), b.size());
            for (size_t i = 0; i < a.size(); ++i)
                QVERIFY(a[i].image == b[i].image && a[i].map == b[i].map && a[i].opacity == b[i].opacity && a[i].clip == b[i].clip);
        }
    }

    // As peças ficam prontas antes de a montagem precisar delas, com qualquer progresso e em qualquer tela.
    void everyPieceIsPlannedBeforeItIsNeeded()
    {
        const Plan& p = plan();
        QCOMPARE(p.order.size(), p.firstUse.size());
        QVERIFY(std::is_sorted(p.firstUse.begin(), p.firstUse.end()));
        std::map<int, double> first;
        for (size_t i = 0; i < p.order.size(); ++i)
            QVERIFY2(first.emplace(p.order[i], p.firstUse[i]).second, "a mesma peça duas vezes na lista");
        for (const QSizeF& size : {QSizeF(1180, 720), QSizeF(390, 844), QSizeF(844, 390)}) {
            const Layout l = layoutFor(size);
            const auto check = [&](double t, double progress, double finale) {
                for (const Element& e : frame(l, t, progress, finale)) {
                    const auto it = first.find(e.image);
                    if (it == first.end() || it->second > t)
                        return QStringLiteral("t=%1 progresso=%2 final=%3: a peça %4 %5").arg(t).arg(progress).arg(finale).arg(e.image)
                            .arg(it == first.end() ? QStringLiteral("não está na lista") : QStringLiteral("só fica pronta em %1").arg(it->second));
                }
                return QString();
            };
            for (double t = 0; t < kIntro + 6; t += 0.017)
                for (const double progress : {-1.0, 0.0, 0.5, 1.0})
                    QVERIFY2(check(t, progress, 0).isEmpty(), qPrintable(check(t, progress, 0)));
            for (double f = 0; f <= 1; f += 0.011)
                QVERIFY2(check(kIntro + 0.4, 1, f).isEmpty(), qPrintable(check(kIntro + 0.4, 1, f)));
        }
    }

    // Em qualquer tela, a maquete pronta e a legenda cabem inteiras, e a maquete não fica pequena à toa.
    void theModelFitsEveryScreen()
    {
        for (const QSizeF& size : kScreens) {
            const Layout l = layoutFor(size);
            const QRectF screen(QPointF(0, 0), size);
            const QString name = QStringLiteral("%1x%2").arg(size.width()).arg(size.height());
            QVERIFY2(screen.contains(l.stage), qPrintable(name));
            QVERIFY2(screen.contains(l.caption), qPrintable(name));
            QVERIFY2(l.caption.top() >= l.stage.bottom(), qPrintable(name));
            QVERIFY2(l.stage.width() > size.width() * 0.6 || l.stage.height() > size.height() * 0.6, qPrintable(name));
            for (double t = kIntro; t < kIntro + 11; t += 0.5) {
                for (const Element& e : frame(l, t, 0.5, 0)) {
                    if (e.image >= art::kPieces || e.image == art::ImgGlow)
                        continue; // sombras e luz podem passar da borda
                    QVERIFY2(screen.adjusted(-3, -3, 3, 3).contains(outline(e).boundingRect()),
                             qPrintable(QStringLiteral("%1, t=%2: a peça %3 sai da tela").arg(name).arg(t).arg(e.image)));
                }
            }
        }
    }

    // No fim, o caderno da maquete é o símbolo da logo, e as letras são o nome dela, nos pontos em que o Teatro as desenha.
    void theModelBecomesTheLogo()
    {
        for (const QSizeF& size : {QSizeF(1180, 720), QSizeF(390, 844)}) {
            const Layout l = layoutFor(size);
            const Landing goal = Landing::inTheater(size);
            const std::vector<Element> f = frame(l, kIntro + 0.2, 1, 1, goal);
            const double k = goal.symbol.width() / 512;
            const Element* page = find(f, art::ImgPageFront);
            QVERIFY(page);
            for (const QPointF& p : {QPointF(art::kPageLeft, art::kPageTop), QPointF(art::kPageRight, art::kPageBottom), QPointF(art::kStarX, art::kStarY)}) {
                const QPointF there = page->map.map(p), here = goal.symbol.topLeft() + p * k;
                QVERIFY2(far(there, here) < 1.0, qPrintable(QStringLiteral("a %1 px do lugar").arg(far(there, here))));
            }
            QCOMPARE(find(f, art::ImgBoxTop), nullptr); // a caixa ficou para trás
            for (int k2 = 0; k2 < art::letterCount(); ++k2) {
                const Element* letter = find(f, art::ImgLetter0 + k2);
                QCOMPARE(letter != nullptr, goal.named);
                if (!letter)
                    continue;
                const QPointF c = art::letterBox(k2).center();
                QVERIFY(far(letter->map.map(c), goal.nameMap().map(c)) < 0.5);
            }
        }
    }

    // ---------------------------------------------------------------- quem pinta
    void theStudioPaintsEverythingInOrderAndStopsWhenAsked()
    {
        {
            Studio studio(0.3);
            studio.wait();
            QVERIFY(studio.done());
            QVERIFY(studio.paintedUpTo() > 1e8);
            QCOMPARE(studio.painted(), int(plan().order.size()));
            for (const int image : plan().order) {
                const Skin s = studio.skin(image);
                QVERIFY2(!s.image.isNull(), qPrintable(QString::number(image)));
                QVERIFY(s.rect.contains(imageRect(image)));
                if (image != art::ImgGlow) // a margem transparente que alisa as bordas
                    QCOMPARE(qAlpha(s.image.pixel(0, s.image.height() / 2)), 0);
            }
        }
        QElapsedTimer clock;
        clock.start();
        {
            Studio studio(1.2); // mandado embora no começo: sai depois da peça que está na mão, não de todas
            studio.cancel();
        }
        QVERIFY2(clock.elapsed() < 2000, qPrintable(QString::number(clock.elapsed())));
    }

    // ---------------------------------------------------------------- o relógio
    void theClockWaitsForPiecesAndForgivesStallsButNotForever()
    {
        QQuickWindow window;
        window.resize(500, 400);
        DioramaItem item;
        item.setSize(QSizeF(500, 400));
        item.setParentItem(window.contentItem());
        QVERIFY(item.holdsPieces());
        int now = 0;
        item.advance(now); // o primeiro aviso acerta o relógio
        for (int k = 0; k < 5; ++k)
            item.advance(now += 1);
        QCOMPARE(item.time(), 0.0); // as peças do começo ainda estão sendo pintadas
        QTRY_VERIFY(item.everythingPainted());
        item.restart();
        item.advance(now);
        item.advance(now += 16);
        QVERIFY(std::abs(item.time() - 0.016 * kPace) < 1e-9);
        // a linha principal some por meio segundo: a maquete continua de onde estava
        item.advance(now += 500);
        QVERIFY2(item.time() < 0.12, qPrintable(QString::number(item.time())));
        // num aparelho que só engasga, a paciência acaba e a abertura passa a andar no tempo de verdade
        double before = 0;
        for (int k = 0; k < 6; ++k) {
            before = item.time();
            item.advance(now += 500);
        }
        QVERIFY2(item.time() - before > 0.5 || item.isAssembled(), qPrintable(QString::number(item.time() - before)));
    }

    void theFinaleWaitsForTheApplicationAndEndsOnce()
    {
        QQuickWindow window;
        window.resize(500, 400);
        DioramaItem item;
        item.setSize(QSizeF(500, 400));
        item.setParentItem(window.contentItem());
        QSignalSpy finished(&item, &DioramaItem::finished);
        QSignalSpy leaving(&item, &DioramaItem::leavingChanged);
        QTRY_VERIFY(item.everythingPainted());
        int now = 0;
        item.advance(now);
        while (now < 12000)
            item.advance(now += 16);
        QVERIFY(item.isAssembled());
        QCOMPARE(item.finale(), 0.0); // montada, à espera
        QVERIFY(finished.isEmpty());
        item.setReady(true);
        const int from = now;
        while (finished.isEmpty() && now < 20000)
            item.advance(now += 16);
        QVERIFY(std::abs((now - from) / 1000.0 - kFinale) < 0.05);
        QCOMPARE(leaving.size(), 1);
        for (int k = 0; k < 20; ++k)
            item.advance(now += 16);
        QCOMPARE(finished.size(), 1);
    }

    // ---------------------------------------------------------------- no aplicativo
    void theOpeningAssemblesShowsTheProgressAndUncoversTheTheater_data()
    {
        QTest::addColumn<QSize>("size");
        QTest::newRow("computador") << QSize(1180, 720);
        QTest::newRow("celular") << QSize(390, 844);
    }
    void theOpeningAssemblesShowsTheProgressAndUncoversTheTheater()
    {
        QFETCH(QSize, size);
        Rig rig(true, size, true);
        QVERIFY(rig.window);
        rig.shell.start();
        QCOMPARE(rig.shell.screen(), QStringLiteral("abertura"));
        auto* model = qobject_cast<DioramaItem*>(rig.item("splashModel"));
        QVERIFY(model);
        QVERIFY(!rig.item("splashScene")); // as de folha ficam guardadas
        QVERIFY(!rig.item("theaterView"));
        QTRY_VERIFY_WITH_TIMEOUT(model->isAssembled(), 15000);
        QCOMPARE(model->missingPieces(), 0);
        QVERIFY(model->elementCount() > 150);
        QCOMPARE(model->progress(), -1.0);
        QCOMPARE(rig.item("splashCaption")->property("text").toString(), QStringLiteral("Montando o ateliê…"));
        QTest::qWait(300);
        QCOMPARE(model->finale(), 0.0); // nada de "pronto" antes da hora
        QCOMPARE(rig.shell.screen(), QStringLiteral("abertura"));
        rig.shell.interfaceLoaded();
        QCOMPARE(model->progress(), 1.0);
        QCOMPARE(rig.item("splashCaption")->property("text").toString(), QStringLiteral("Tudo pronto!"));
        // o Teatro já está embaixo, coberto e sem a logo (que ainda é a maquete)
        QQuickItem* theater = rig.item("theaterView");
        QVERIFY(theater);
        QVERIFY(rig.item("splashTable"));
        auto* logo = qvariant_cast<QQuickItem*>(theater->property("logoItem"));
        QVERIFY(logo);
        QCOMPARE(logo->opacity(), 0.0);
        // o lugar do pouso é o da logo de verdade, e o de costume (sem o Teatro) é o mesmo
        const QRectF there = logo->mapRectToItem(theater, QRectF(0, 0, logo->width(), logo->height()));
        QVERIFY2(far(model->logo().topLeft(), there.topLeft()) < 0.5 && far(model->logo().bottomRight(), there.bottomRight()) < 0.5,
                 qPrintable(QStringLiteral("%1,%2").arg(model->logo().x()).arg(there.x())));
        const Landing usual = Landing::inTheater(QSizeF(size)), real = Landing::onLogo(there, model->logoNamed());
        QCOMPARE(usual.named, real.named);
        QVERIFY(far(usual.symbol.topLeft(), real.symbol.topLeft()) < 1 && std::abs(usual.symbol.width() - real.symbol.width()) < 1);
        // indo embora, a maquete descobre o Teatro; no fim ele é a tela
        QTRY_VERIFY(model->isLeaving());
        QVERIFY(!rig.item("splashTable"));
        QCOMPARE(rig.shell.screen(), QStringLiteral("abertura"));
        QTRY_COMPARE(rig.shell.screen(), QStringLiteral("teatro"));
        QCOMPARE(logo->opacity(), 1.0);
        QTRY_COMPARE(theater->opacity(), 1.0);
        QVERIFY(!rig.item("splashModel"));
        // e a memória das peças volta
        QTRY_VERIFY(!model->holdsPieces());
        QTRY_COMPARE(model->texturesHeld(), 0);
    }

    // Um toque pula a abertura e só: nada do que já está pronto embaixo dela sente o dedo.
    void aTapSkipsTheOpeningAndTouchesNothingBelow()
    {
        Rig rig(true, QSize(1180, 720), true);
        QVERIFY(rig.window);
        QQuickItem* create = rig.item("createNewButton");
        QVERIFY(create);
        const QPoint at = Rig::center(create);
        QQuickItem* theater = rig.item("theaterView");
        rig.shell.start();
        QTRY_VERIFY(rig.item("splashModel"));
        QTest::mouseClick(rig.window, Qt::LeftButton, Qt::NoModifier, at); // cedo demais: ainda não há para onde ir
        QTest::qWait(60);
        QCOMPARE(rig.shell.screen(), QStringLiteral("abertura"));
        rig.shell.start();
        rig.shell.interfaceLoaded();
        QTRY_VERIFY(rig.item("theaterView"));
        QTest::mouseMove(rig.window, at + QPoint(3, 0));
        QTest::mouseClick(rig.window, Qt::LeftButton, Qt::NoModifier, at);
        QTRY_COMPARE(rig.shell.screen(), QStringLiteral("teatro"));
        QCOMPARE(theater->property("newOpen").toBool(), false);
        // com o dedo
        rig.shell.start();
        rig.shell.interfaceLoaded();
        QTRY_VERIFY(rig.item("theaterView"));
        static QPointingDevice* finger = QTest::createTouchDevice();
        QTest::touchEvent(rig.window, finger).press(1, at, rig.window);
        QTest::qWait(40);
        QTest::touchEvent(rig.window, finger).release(1, at, rig.window);
        QTRY_COMPARE(rig.shell.screen(), QStringLiteral("teatro"));
        QCOMPARE(theater->property("newOpen").toBool(), false);
        // e no Teatro de verdade o mesmo toque vale
        QTest::qWait(300);
        QVERIFY(rig.click("createNewButton"));
        QTRY_VERIFY(theater->property("newOpen").toBool());
    }

    void reducedMotionShowsTheFinishedModelStill()
    {
        Rig rig(true, QSize(900, 640), true);
        QVERIFY(rig.window);
        rig.gestures.setReduceMotion(true);
        rig.shell.start();
        auto* model = qobject_cast<DioramaItem*>(rig.item("splashModel"));
        QVERIFY(model);
        QCOMPARE(model->time(), kIntro);
        QTRY_VERIFY(model->everythingPainted());
        QTRY_COMPARE(model->missingPieces(), 0);
        QTRY_VERIFY(model->elementCount() > 150);
        QTest::qWait(120);
        QCOMPARE(model->time(), kIntro); // parada
        QCOMPARE(rig.shell.screen(), QStringLiteral("abertura"));
        rig.shell.interfaceLoaded(); // e sai assim que dá
        QTRY_COMPARE(rig.shell.screen(), QStringLiteral("teatro"));
    }

    // O erro da montagem aparece por cima da maquete, com o que fazer; a abertura não vai embora fingindo que deu certo.
    void aFailureIsShownOverTheModel()
    {
        for (const QSize& size : {QSize(1180, 720), QSize(390, 844), QSize(844, 390)}) {
            Rig rig(true, size, true);
            QVERIFY(rig.window);
            rig.shell.start();
            QTRY_VERIFY(rig.item("splashModel"));
            rig.shell.interfaceFailed();
            QTRY_VERIFY(rig.item("splashErrorNote"));
            QQuickItem* note = rig.item("splashErrorNote");
            const QRectF box = note->mapRectToScene(QRectF(0, 0, note->width(), note->height()));
            QVERIFY2(box.left() >= 0 && box.right() <= size.width() && box.top() >= 0 && box.bottom() <= size.height(),
                     qPrintable(QStringLiteral("%1x%2").arg(size.width()).arg(size.height())));
            QVERIFY(rig.item("splashErrorText") && rig.item("splashCopyLog"));
            QVERIFY(!rig.item("splashCaption"));
            QTest::mouseClick(rig.window, Qt::LeftButton, Qt::NoModifier, QPoint(5, 5));
            QTest::qWait(100);
            QCOMPARE(rig.shell.screen(), QStringLiteral("abertura"));
            QVERIFY(rig.click("splashRetry")); // monta outra vez, agora sem defeito
            QTRY_VERIFY_WITH_TIMEOUT(rig.shell.interfaceReady(), 20000);
            QTRY_COMPARE_WITH_TIMEOUT(rig.shell.screen(), QStringLiteral("teatro"), 15000);
        }
    }

    // Ajustes: a maquete (de fábrica) ou uma das de folha, que continuam todas lá. A escolha fica gravada.
    void theOpeningIsChosenInSettings()
    {
        Rig rig(true, QSize(1180, 720), true);
        QVERIFY(rig.window);
        rig.shell.interfaceLoaded();
        QVariantMap spec;
        spec.insert(QStringLiteral("name"), QStringLiteral("Teste"));
        QVERIFY(!rig.shell.createProject(spec).isEmpty());
        QTRY_COMPARE(rig.shell.screen(), QStringLiteral("editor"));
        rig.assembly()->finish();
        QTest::qWait(60);
        QVERIFY(rig.click("settingsButton"));
        QVERIFY(rig.settingsAt("geral", "abertura"));
        QTRY_VERIFY(rig.item("splashStyleMaquete"));
        QTest::qWait(350);
        QVERIFY(rig.item("splashStyleMaquete")->property("active").toBool());
        QVERIFY(!rig.item("splashStyleBrilho")->property("active").toBool());
        QVERIFY(rig.click("splashStyleCapa"));
        QTRY_VERIFY(!rig.item("splashStyleMaquete")->property("active").toBool());
        QVERIFY(rig.item("splashStyleCapa")->property("active").toBool());
        QCOMPARE(rig.shell.settings()->value(QStringLiteral("papercraft/maquete")).toBool(), false);
        QVERIFY(rig.click("splashStyleMaquete"));
        QTRY_VERIFY(rig.item("splashStyleMaquete")->property("active").toBool());
        QCOMPARE(rig.shell.settings()->value(QStringLiteral("papercraft/maquete")).toBool(), true);
        // "Ver": mostra a maquete e volta para o editor, saindo pelo canto da mesa (lá não há logo onde pousar)
        QVERIFY(rig.click("previewSplashButton"));
        QTRY_VERIFY(rig.item("splashModel"));
        auto* model = qobject_cast<DioramaItem*>(rig.item("splashModel"));
        QVERIFY(model->logo().right() < 0 && model->logo().bottom() < 0);
        QVERIFY(!rig.item("theaterView"));
        QTRY_COMPARE_WITH_TIMEOUT(rig.shell.screen(), QStringLiteral("editor"), 15000);
    }

    // Mudar o tamanho da janela no meio da montagem: a cena acompanha e nenhuma peça some.
    void resizingInTheMiddleKeepsEveryPiece()
    {
        Rig rig(true, QSize(900, 640), true);
        QVERIFY(rig.window);
        rig.shell.start();
        auto* model = qobject_cast<DioramaItem*>(rig.item("splashModel"));
        QVERIFY(model);
        QTRY_VERIFY_WITH_TIMEOUT(model->time() > 1.2, 15000);
        for (const QSize& size : {QSize(1500, 900), QSize(420, 800), QSize(1180, 720)}) {
            rig.window->resize(size);
            QTest::qWait(60);
            QCOMPARE(model->stageRect(), layoutFor(QSizeF(size)).stage);
        }
        QTRY_VERIFY_WITH_TIMEOUT(model->isAssembled(), 15000);
        QTRY_VERIFY(model->everythingPainted());
        QTRY_COMPARE(model->missingPieces(), 0);
        QVERIFY(model->elementCount() > 150);
    }

    // A tela mostra mesmo a maquete: o papelão, a estrela amarela, o nome em tinta, sobre a mesa laranja.
    void theWindowShowsTheModel()
    {
        Rig rig(true, QSize(900, 640), true);
        QVERIFY(rig.window);
        rig.gestures.setReduceMotion(true);
        rig.shell.start();
        auto* model = qobject_cast<DioramaItem*>(rig.item("splashModel"));
        QVERIFY(model);
        QTRY_VERIFY(model->everythingPainted());
        QTRY_COMPARE(model->missingPieces(), 0);
        if (!softwareScene(rig.window))
            QSKIP("sem placa de vídeo, só o desenho por software dá para olhar");
        QTest::qWait(80);
        const QImage shot = rig.window->grabWindow();
        const Layout l = layoutFor(QSizeF(900, 640));
        const std::vector<Element> f = frame(l, kIntro, -1, 0);
        const auto at = [&](int image, QPointF p) { return shot.pixelColor(find(f, image)->map.map(p).toPoint()); };
        const QColor table = shot.pixelColor(20, 400), box = at(art::ImgBoxTop, {60, art::kBoxD - 30}), sky = at(art::ImgSky, {90, 230});
        QVERIFY2(table.red() > 190 && table.blue() < 120, qPrintable(table.name()));
        QVERIFY2(box.red() > 170 && box.blue() > 90, qPrintable(box.name()));
        QVERIFY2(sky.blue() > sky.red() + 60, qPrintable(sky.name()));
        int yellow = 0;
        const QRectF star = QRectF(find(f, art::ImgPageFront)->map.map(QPointF(200, 200)), find(f, art::ImgPageFront)->map.map(QPointF(330, 340)));
        for (int y = int(star.top()); y < int(star.bottom()); ++y)
            for (int x = int(star.left()); x < int(star.right()); ++x) {
                const QColor c = shot.pixelColor(x, y);
                yellow += c.red() > 200 && c.green() > 140 && c.blue() < 110;
            }
        QVERIFY2(yellow > star.width() * star.height() * 0.25, qPrintable(QString::number(yellow)));
    }

    void theOpeningHasNoQmlWarnings()
    {
        g_messages.clear();
        const QtMessageHandler previous = qInstallMessageHandler(collectMessages);
        {
            Rig rig(true, QSize(1180, 720), true);
            QVERIFY(rig.window);
            rig.shell.start();
            QTest::qWait(300);
            rig.shell.interfaceLoaded();
            QTRY_COMPARE_WITH_TIMEOUT(rig.shell.screen(), QStringLiteral("teatro"), 15000);
        }
        qInstallMessageHandler(previous);
        QVERIFY2(g_messages.isEmpty(), qPrintable(g_messages.join(u'\n')));
    }
};

QTEST_MAIN(TstAbertura)
#include "tst_abertura.moc"
