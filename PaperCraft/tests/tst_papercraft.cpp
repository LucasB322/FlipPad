// Testes do que é PRÓPRIO da PaperCraft: as peças de papelão (moldes), os estados das janelas e painéis, a divisa entre o
// Stage e o caderno, a montagem do ateliê e a ligação das telas novas com o motor. A interface inteira do FlipPad é
// testada pelos testes do projeto atual (tst_ui), que rodam com estas telas sem mudança.
#include <QAnimationDriver>
#include <QMouseEvent>
#include <QPainter>
#include <QQmlComponent>
#include <QSignalSpy>

#include <cmath>
#include <functional>
#include <thread>
#include <vector>

#include "CraftSkins.h"
#include "CraftSurface.h"
#include "PanelMotion.h"
#include "Rig.h"
#include "app/QmlTypes.h"
#include "rendering/DrawingCanvasItem.h"

using namespace flippad;
using namespace flippad::papercraft;
using namespace flippad::papercraft::testing;

namespace {

// Um microfone que anota quem mexeu nele. `asked`: vezes em que perguntaram "você está aí?" (no Qt 6.5 para Android, é
// essa pergunta que pede a permissão e segura a interface); `started`: vezes em que mandaram gravar.
struct MicrophoneLog {
    int asked = 0, started = 0;
    bool running = false;
};
class LoggedMicrophone : public AudioInput {
public:
    explicit LoggedMicrophone(MicrophoneLog* log) : log_(log) {}
    bool available() const override { ++log_->asked; return true; }
    QString unavailableReason() const override { ++log_->asked; return QStringLiteral("motivo do microfone de verdade"); }
    bool start(QString*) override { ++log_->started; return log_->running = true; }
    void stop() override { log_->running = false; }
    bool running() const override { return log_->running; }
    media::PcmAudio take() override { return {}; }
    qint64 recordedUs() const override { return 0; }
    float level() const override { return 0; }

private:
    MicrophoneLog* log_;
};

QImage paint(const SlabStyle& style, QSize face, double scale = 1.0, double press = 0)
{
    CraftSurface item;
    item.setMaterial(style.material == Material::Kraft   ? QStringLiteral("papelao")
                     : style.material == Material::Sheet ? QStringLiteral("folha")
                     : style.material == Material::Wood  ? QStringLiteral("madeira")
                                                         : QStringLiteral("cartolina"));
    item.setColor(style.face);
    item.setFloorColor(style.floor);
    item.setThickness(style.thickness);
    item.setRadius(style.radius);
    item.setRecess(style.recess);
    item.setRim(style.rim);
    item.setPress(press);
    item.setSize(face);
    QRectF area;
    return item.render(scale, &area);
}

} // namespace

class TstPaperCraft : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() { registerQmlTypes(); }

    // ---------------------------------------------------------------- a abertura não pede nada
    // Android, dez/2026: a Área de Áudio pergunta pelo microfone ao ser criada, na abertura, e no Qt 6.5 isso pedia a
    // permissão ali mesmo, com a interface parada (e derrubava o aplicativo se o pedido acabasse sem resposta). O microfone
    // de verdade só pode ser procurado quando a pessoa toca em Gravar.
    void theMicrophoneIsLeftAloneUntilRecording()
    {
        MicrophoneLog log;
        int questions = 0;
        AudioBackend audio = createPlatformAudioBackend();
        audio.input = quietMicrophone(std::make_unique<LoggedMicrophone>(&log), [&questions] { ++questions; return true; });
        Rig rig(false, QSize(1180, 720), false, std::move(audio));
        QVERIFY(rig.window);
        QVERIFY(rig.click("addButton"));
        QTRY_VERIFY(rig.item("add_audio"));
        QVERIFY(rig.click("add_audio"));
        QTRY_VERIFY(rig.item("audioAreaRecord")); // há microfone: o botão de gravar aparece
        QCOMPARE(questions, 1);                   // o sistema foi consultado uma vez só
        QCOMPARE(log.asked, 0);
        QCOMPARE(log.started, 0);
        QTest::qWait(250); // a área termina de chegar
        QVERIFY(rig.click("audioAreaRecord"));
        QTRY_COMPARE(log.started, 1);
        QCOMPARE(log.asked, 0);
        QVERIFY(rig.audioTrack.recording());
        rig.audioTrack.cancelRecording();
        QVERIFY(!log.running);
    }

    void withoutAMicrophoneThereIsNoRecordButtonAndTheReasonIsTold()
    {
        MicrophoneLog log;
        AudioBackend audio = createPlatformAudioBackend();
        audio.input = quietMicrophone(std::make_unique<LoggedMicrophone>(&log), [] { return false; });
        Rig rig(false, QSize(1180, 720), false, std::move(audio));
        QVERIFY(rig.window);
        QVERIFY(rig.click("addButton"));
        QTRY_VERIFY(rig.item("add_audio"));
        QVERIFY(rig.click("add_audio"));
        QTRY_VERIFY(rig.item("audioAreaImport"));
        QVERIFY(!rig.item("audioAreaRecord"));
        QVERIFY(!rig.audioTrack.startRecording(false));
        QCOMPARE(rig.audioTrack.status(), QStringLiteral("nenhum microfone encontrado"));
        QCOMPARE(log.asked + log.started, 0);
    }

    // ---------------------------------------------------------------- Onion skin e a divisa da timeline
    // Dez/2026: a ficha do Onion skin morava dentro do caderno e crescia por cima da divisa, que é vizinha do caderno e vem
    // acima dele: o trilho e o puxador cobriam os controles e ficavam com os toques. Agora ela mora na camada das janelas,
    // apoiada acima da divisa. O que se confere: em nenhum tamanho de tela, em nenhuma altura da divisa, uma toca a outra,
    // e cada controle responde ao mouse e ao dedo.
    static QRectF sceneRect(QQuickItem* i) { return i->mapRectToScene(QRectF(0, 0, i->width(), i->height())); }
    static QRectF dividerZone(const Rig& rig) // o trilho com o puxador e o botão de dobra, e a folga em que o arrasto pega
    {
        return sceneRect(rig.item("stageDivider")).adjusted(0, -6, 0, 6) | sceneRect(rig.item("timelinePullTab"))
               | sceneRect(rig.item("timelineFoldButton"));
    }
    static void dragAcross(QQuickWindow* window, QPointingDevice* finger, QPoint from, QPoint to)
    {
        const auto at = [&](int k) { return from + (to - from) * k / 6; };
        if (finger) {
            QTest::touchEvent(window, finger).press(0, from, window);
            for (int k = 1; k <= 6; ++k)
                QTest::touchEvent(window, finger).move(0, at(k), window);
            QTest::touchEvent(window, finger).release(0, to, window);
        } else {
            QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, from);
            for (int k = 1; k <= 6; ++k)
                QTest::mouseMove(window, at(k), 5);
            QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, to);
        }
        QTest::qWait(10);
    }

    void theOnionPanelIsNeverUnderTheDivider_data()
    {
        QTest::addColumn<QSize>("size");
        QTest::addColumn<double>("ratio"); // a parte do Stage (fora dos limites, o StageController segura no mínimo)
        QTest::addColumn<bool>("touch");
        const std::initializer_list<std::pair<const char*, QSize>> screens = {
            {"1920x1080", {1920, 1080}}, {"notebook 1366x768", {1366, 768}}, {"janela 1180x720", {1180, 720}},
            {"janela baixa 1000x560", {1000, 560}}, {"tablet 1024x768", {1024, 768}}, {"tablet em pé 800x1280", {800, 1280}},
            {"celular 412x915", {412, 915}}, {"celular 390x844", {390, 844}}, {"celular pequeno 360x640", {360, 640}},
            {"celular 320x568", {320, 568}}, {"deitado 844x390", {844, 390}}, {"deitado 640x360", {640, 360}}};
        for (const auto& [name, size] : screens) {
            const bool phone = std::min(size.width(), size.height()) < 800;
            QTest::addRow("%s, Stage no mínimo", name) << size << 0.02 << phone;
            QTest::addRow("%s, metade", name) << size << 0.5 << phone;
            QTest::addRow("%s, Stage no máximo", name) << size << 0.98 << phone;
        }
    }
    void theOnionPanelIsNeverUnderTheDivider()
    {
        QFETCH(QSize, size);
        QFETCH(double, ratio);
        QFETCH(bool, touch);
        Rig rig(false, size);
        QVERIFY(rig.window);
        static QPointingDevice* device = QTest::createTouchDevice();
        QPointingDevice* finger = touch ? device : nullptr;
        rig.stage.setDividerRatio(ratio);
        rig.item("timelinePanel")->setProperty("onionOpen", true);
        QTRY_VERIFY(rig.item("onionPanel"));
        QTRY_VERIFY(!rig.split()->isGliding());
        QTest::qWait(320); // a ficha termina de chegar
        QQuickItem* panel = rig.item("onionPanel");
        const QRectF window(QPointF(0, 0), QSizeF(rig.window->size()));
        const QRectF at = sceneRect(panel);
        const QString where = QStringLiteral("ficha %1,%2 %3x%4; divisa em %5")
                                  .arg(at.x()).arg(at.y()).arg(at.width()).arg(at.height()).arg(dividerZone(rig).y());
        QVERIFY2(window.contains(at), qPrintable(where));
        QVERIFY2(!at.intersects(dividerZone(rig)), qPrintable(where));
        QVERIFY2(!panel->property("scrolling").toBool(), qPrintable(where)); // tudo à vista, sem rolar

        // cada controle faz o que diz, com um toque no meio dele
        const auto tap = [&](const char* name) {
            QQuickItem* i = rig.item(name);
            if (!i)
                return false;
            if (finger) {
                QTest::touchEvent(rig.window, finger).press(0, Rig::center(i), rig.window);
                QTest::touchEvent(rig.window, finger).release(0, Rig::center(i), rig.window);
            } else {
                QTest::mouseClick(rig.window, Qt::LeftButton, Qt::NoModifier, Rig::center(i));
            }
            QTest::qWait(5);
            return window.contains(sceneRect(i));
        };
        const double height = rig.stage.stageHeight();
        rig.timeline.setOnionBefore(2);
        rig.timeline.setOnionAfter(2);
        const bool tint = rig.timeline.onionTint();
        QVERIFY(tap("onionEnableButton"));
        QVERIFY(rig.editor.onionSkin());
        QVERIFY(tap("onionBeforePlus"));
        QCOMPARE(rig.timeline.onionBefore(), 3);
        QVERIFY(tap("onionAfterMinus"));
        QCOMPARE(rig.timeline.onionAfter(), 1);
        QVERIFY(tap(panel->property("wide").toBool() ? "onionTintWide" : "onionTintButton"));
        QCOMPARE(rig.timeline.onionTint(), !tint);
        QQuickItem* slider = rig.item("onionOpacitySlider");
        const QRectF rail = sceneRect(slider);
        const int y = int(rail.bottom() - 13);
        dragAcross(rig.window, finger, QPoint(int(rail.left() + rail.width() * 0.2), y), QPoint(int(rail.left() + rail.width() * 0.9), y));
        QVERIFY2(rig.timeline.onionOpacity() > 0.75, qPrintable(QString::number(rig.timeline.onionOpacity())));
        QCOMPARE(rig.stage.stageHeight(), height); // arrastar na ficha nunca puxa a divisa
        QVERIFY(tap("onionCloseButton"));
        QVERIFY(!rig.item("timelinePanel")->property("onionOpen").toBool());
        QTRY_VERIFY(!rig.item("onionPanel"));
    }

    // Aberta, a ficha acompanha a divisa (arrastada, recolhida, aberta de novo), e a divisa continua funcionando.
    void theOnionPanelFollowsTheDivider_data()
    {
        QTest::addColumn<QSize>("size");
        QTest::newRow("computador") << QSize(1366, 768);
        QTest::newRow("celular") << QSize(390, 844);
        QTest::newRow("celular deitado") << QSize(844, 390);
    }
    void theOnionPanelFollowsTheDivider()
    {
        QFETCH(QSize, size);
        Rig rig(false, size);
        QVERIFY(rig.window);
        QVERIFY(rig.item("timelinePanel")->setProperty("onionOpen", true));
        QTRY_VERIFY(rig.item("onionPanel"));
        QTest::qWait(320);
        QQuickItem* panel = rig.item("onionPanel");
        const auto apart = [&] { return !sceneRect(panel).intersects(dividerZone(rig)) && sceneRect(panel).top() >= 0; };
        QVERIFY(apart());
        const double before = rig.stage.stageHeight();
        const QPoint grip = Rig::center(rig.item("timelinePullTab"));
        QTest::mousePress(rig.window, Qt::LeftButton, Qt::NoModifier, grip);
        for (int k = 1; k <= 8; ++k) { // para cima e de volta para baixo do ponto de partida
            QTest::mouseMove(rig.window, grip + QPoint(0, k <= 4 ? -9 * k : -36 + 18 * (k - 4)), 5);
            QTest::qWait(12);
            QVERIFY2(apart(), qPrintable(QStringLiteral("passo %1").arg(k)));
        }
        QVERIFY(rig.stage.isDraggingDivider());
        QTest::mouseRelease(rig.window, Qt::LeftButton, Qt::NoModifier, grip + QPoint(0, 36));
        QTRY_VERIFY(!rig.split()->isGliding());
        if (size.height() > 520) // (no celular deitado os mínimos do Stage e da timeline quase não deixam folga)
            QVERIFY(rig.stage.stageHeight() != before);
        // recolher: a divisa desce, a ficha vai com ela e continua inteira na tela
        QVERIFY(rig.click("timelineFoldButton"));
        QVERIFY(rig.stage.isTimelineCollapsed());
        QTRY_VERIFY(!rig.split()->isGliding());
        QTRY_VERIFY(apart());
        QVERIFY(rig.item("onionPanel"));
        QVERIFY(rig.click("onionEnableButton"));
        QVERIFY(rig.editor.onionSkin());
        // e abrir de novo
        QVERIFY(rig.click("timelineFoldButton"));
        QTRY_VERIFY(!rig.split()->isGliding());
        QTRY_VERIFY(apart());
        // a janela muda de tamanho com a ficha aberta
        rig.window->resize(size.height(), size.width());
        QTest::qWait(120);
        QTRY_VERIFY(!rig.split()->isGliding());
        QTRY_VERIFY(apart());
        QVERIFY(QRectF(QPointF(0, 0), QSizeF(rig.window->size())).contains(sceneRect(panel)));
        // na tela cheia ela sai junto com a timeline
        rig.stage.setFullscreen(true);
        QTRY_VERIFY(!rig.item("onionPanel"));
    }

    // A ficha de Vista tinha o mesmo problema: agora divide a camada e as regras com a do Onion skin.
    void theViewPanelIsAboveTheDividerToo_data() { theOnionPanelFollowsTheDivider_data(); }
    void theViewPanelIsAboveTheDividerToo()
    {
        QFETCH(QSize, size);
        Rig rig(false, size);
        QVERIFY(rig.window);
        for (int i = 0; i < 20; ++i)
            rig.editor.addFrame();
        QQuickItem* timeline = rig.item("timelinePanel");
        QVERIFY(timeline->setProperty("viewOpen", true));
        QTRY_VERIFY(rig.item("timelineViewPanel"));
        QTest::qWait(320);
        const QRectF at = sceneRect(rig.item("timelineViewPanel"));
        QVERIFY(QRectF(QPointF(0, 0), QSizeF(rig.window->size())).contains(at));
        QVERIFY(!at.intersects(dividerZone(rig)));
        const double w = rig.timeline.cellWidth();
        QVERIFY(rig.click("timelineZoomInButton"));
        QVERIFY(rig.timeline.cellWidth() > w);
        QVERIFY(rig.click("rowsMoreButton"));
        QVERIFY(rig.timeline.rowHeight() > 0);
        QVERIFY(rig.click("rowsAutoButton"));
        QCOMPARE(rig.timeline.rowHeight(), 0.0);
        QVERIFY(rig.click("timelineFitButton"));
        QVERIFY(rig.click("centerPlayheadButton"));
        // sem a timeline à vista não há o que ajustar: a ficha sai
        rig.stage.setTimelineCollapsed(true);
        QTRY_VERIFY(!rig.item("timelineViewPanel"));
    }

    // Nenhuma região fica embaixo da divisa: nos celulares deitados com menos de 800 px de largura (780 x 360, 640 x 360) as
    // fileiras de ferramentas não cabiam na altura, e a divisa e a reprodução passavam por cima delas.
    void nothingHidesUnderTheDivider_data()
    {
        QTest::addColumn<QSize>("size");
        for (const QSize s : {QSize(1920, 1080), QSize(1366, 768), QSize(1024, 768), QSize(800, 1280), QSize(412, 915), QSize(390, 844),
                              QSize(360, 640), QSize(915, 412), QSize(844, 390), QSize(780, 360), QSize(720, 340), QSize(640, 360)})
            QTest::addRow("%dx%d", s.width(), s.height()) << s;
    }
    void nothingHidesUnderTheDivider()
    {
        QFETCH(QSize, size);
        Rig rig(false, size);
        QVERIFY(rig.window);
        const QRectF window(QPointF(0, 0), QSizeF(rig.window->size()));
        const QRectF rail = sceneRect(rig.item("stageDivider"));
        for (const char* name : {"stageView", "toolPanel", "brushPanel"}) {
            const QRectF r = sceneRect(rig.item(name));
            QVERIFY2(r.bottom() <= rail.top() + 1 && window.contains(r.adjusted(1, 1, -1, -1)),
                     qPrintable(QStringLiteral("%1: %2 a %3, divisa em %4").arg(QLatin1String(name)).arg(r.top()).arg(r.bottom()).arg(rail.top())));
        }
        for (const char* name : {"playback", "timelinePanel"})
            QVERIFY2(sceneRect(rig.item(name)).top() >= rail.bottom() - 1, name);
        for (const char* name : {"playButton", "previousFrameButton", "nextFrameButton", "playModeOneShot", "playModePingPong",
                                 "fpsMinusButton", "fpsPlusButton", "timelineFoldButton"})
            QVERIFY2(window.contains(sceneRect(rig.item(name))), name); // a reprodução inteira na tela
        QQuickItem* row = rig.item("timelineCells"); // e ao menos uma linha da timeline à vista
        QVERIFY(row && row->height() >= 17);
    }

    // ---------------------------------------------------------------- as peças
    // Nas telas reaproveitadas, todo cartão de papel é o cartão com volume, e nenhuma curva dá quique.
    void theReusedScreensGetTheVolumeAndTheCalmMotion()
    {
        const QDir dir(QStringLiteral(FLIPPAD_QML_DIR));
        const QStringList files = dir.entryList({QStringLiteral("*.qml")});
        QVERIFY(files.size() > 45);
        for (const QString& name : files) {
            QFile f(dir.filePath(name));
            QVERIFY(f.open(QIODevice::ReadOnly));
            const QString text = QString::fromUtf8(f.readAll());
            QVERIFY2(!text.contains(QStringLiteral("PaperCard {")), qPrintable(name));
            QVERIFY2(!text.contains(QStringLiteral("layer.enabled")), qPrintable(name));
            for (const char* bounce : {"Easing.OutBack", "Easing.InOutBack", "OutElastic", "OutBounce", "SpringAnimation", "overshoot"})
                QVERIFY2(!text.contains(QLatin1String(bounce)), qPrintable(name + QStringLiteral(": ") + QLatin1String(bounce)));
        }
        Rig rig;
        rig.shell.showTheater();
        QTest::qWait(60);
        QList<QQuickItem*> all;
        rig.items(rig.window->contentItem(), &all);
        const auto cards = std::count_if(all.begin(), all.end(), [](QQuickItem* i) { return qobject_cast<CraftCard*>(i) != nullptr; });
        QVERIFY2(cards > 3, qPrintable(QString::number(cards)));
    }

    // Um molde serve para qualquer tamanho grande: redimensionar uma janela não repinta papelão, só copia pedaços.
    void onePieceMouldServesEverySize()
    {
        clearSkins();
        SlabStyle kraft;
        kraft.material = Material::Kraft;
        kraft.thickness = 12;
        for (int w = 500; w <= 900; w += 13)
            QVERIFY(!paint(kraft, QSize(w, 400 + w / 7)).isNull());
        QCOMPARE(cachedSkins(), 1);
    }

    // Botões com texto, cada um de uma largura: um molde só (antes era um por largura, e a primeira entrada no editor
    // pintava centenas). E o molde dividido não aparece: a peça continua cheia, com cantos e bordas inteiros.
    void buttonsOfEveryWidthShareAMould()
    {
        SlabStyle button;
        button.thickness = 4.5;
        button.radius = 9;
        for (const double scale : {1.0, 3.0}) {
            clearSkins();
            for (int w = 74; w <= 230; w += 7) {
                const QImage img = paint(button, QSize(w, 30), scale);
                const int y = int((img.height() / scale / 2 - 2) * scale);
                int first = -1, last = -1;
                for (int x = 0; x < img.width(); ++x)
                    if (qAlpha(img.pixel(x, y)) > 250) {
                        first = first < 0 ? x : first;
                        last = x;
                    }
                QVERIFY2(std::abs((last - first) / scale - w - 4.5 * kWallX) < 2.5, qPrintable(QString::number(w)));
                for (int x = first; x <= last; ++x)
                    QVERIFY2(qAlpha(img.pixel(x, y)) > 250, qPrintable(QStringLiteral("largura %1: furo em %2").arg(w).arg(x)));
            }
            QCOMPARE(cachedSkins(), 1);
        }
    }

    // Os moldes podem ser pintados por várias linhas ao mesmo tempo (as que preparam em segundo plano e a do desenho):
    // o resultado é o mesmo, e cada molde é feito uma vez só.
    void mouldsArePaintedOnceEvenByManyThreads()
    {
        const auto styleOf = [](int i) {
            SlabStyle s;
            s.material = i % 3 == 0 ? Material::Kraft : (i % 3 == 1 ? Material::Card : Material::Sheet);
            s.thickness = 5 + i % 3;
            return s;
        };
        const auto draw = [&](int i) {
            QImage img(360, 260, QImage::Format_ARGB32_Premultiplied);
            img.fill(Qt::transparent);
            QPainter p(&img);
            paintSlab(&p, QRectF(20, 20, 300, 200), styleOf(i), 0, 1);
            return img;
        };
        clearSkins();
        QList<QImage> alone;
        for (int i = 0; i < 9; ++i)
            alone << draw(i);
        const int moulds = cachedSkins();
        clearSkins();
        QList<QImage> together(72);
        QImage* out = together.data();
        std::vector<std::thread> threads;
        for (int t = 0; t < 6; ++t)
            threads.emplace_back([&, t] {
                for (int i = t; i < 72; i += 6)
                    out[i] = draw(i % 9);
            });
        for (int i = 0; i < 9; ++i)
            warmSlab(QSizeF(300, 200), styleOf(i), 1);
        for (std::thread& t : threads)
            t.join();
        finishWarming();
        QCOMPARE(cachedSkins(), moulds);
        for (int i = 0; i < 72; ++i)
            QCOMPARE(together.at(i), alone.at(i % 9));
    }

    // Um painel fechado não é pintado, mas o molde dele fica pronto; ao abrir, aparece inteiro no primeiro quadro.
    void hiddenPiecesWaitWithTheirMouldsReady()
    {
        QQuickWindow window;
        window.setColor(Qt::white);
        window.resize(400, 300);
        CraftSurface piece;
        piece.setMaterial(QStringLiteral("papelao"));
        piece.setPosition(QPointF(40, 40));
        piece.setSize(QSizeF(300, 200));
        piece.setVisible(false);
        clearSkins();
        piece.setParentItem(window.contentItem());
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QTRY_COMPARE(cachedSkins(), 1); // preparado em segundo plano, sem a peça ter aparecido
        QCOMPARE(window.grabWindow().pixelColor(190, 140), QColor(Qt::white));
        piece.setVisible(true);
        QVERIFY(window.grabWindow().pixelColor(190, 140) != QColor(Qt::white));
        QCOMPARE(cachedSkins(), 1); // e nada precisou ser pintado de novo
    }

    // No aplicativo o editor é montado atrás da abertura e do Teatro: quando o projeto abre, os moldes já estão prontos.
    void enteringTheEditorFindsTheMouldsReady_data()
    {
        QTest::addColumn<QSize>("size");
        QTest::newRow("computador") << QSize(1180, 720);
        QTest::newRow("celular") << QSize(390, 844);
    }
    void enteringTheEditorFindsTheMouldsReady()
    {
        QFETCH(QSize, size);
        clearSkins();
        Rig rig(false, size, true);
        QVERIFY(rig.window);
        QCOMPARE(rig.shell.screen(), QStringLiteral("teatro"));
        QTest::qWait(300); // quem abre um projeto fica bem mais que isso no Teatro
        finishWarming();
        const int ready = cachedSkins();
        QVERIFY(!rig.shell.createProject(QVariantMap{{QStringLiteral("name"), QStringLiteral("Teste")}}).isEmpty());
        QElapsedTimer clock;
        clock.start();
        rig.window->grabWindow();
        const qint64 ms = clock.elapsed();
        QCOMPARE(rig.shell.screen(), QStringLiteral("editor"));
        const int late = cachedSkins() - ready;
        qInfo("moldes prontos antes: %d; pintados ao entrar: %d; primeiro quadro do editor: %lld ms", ready, late, static_cast<long long>(ms));
        QVERIFY2(late <= 6, qPrintable(QString::number(late)));
    }

    // Mudando de tamanho sem parar, a imagem pronta estica (os cantos ficam no lugar); parou, é a peça exata.
    void resizingStretchesAndSettlesOnTheExactPiece()
    {
        QQuickWindow window;
        window.setColor(Qt::white);
        window.resize(700, 700);
        CraftSurface piece;
        piece.setMaterial(QStringLiteral("cartolina"));
        piece.setThickness(8);
        piece.setPosition(QPointF(40, 40));
        piece.setSize(QSizeF(500, 300));
        piece.setParentItem(window.contentItem());
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        window.grabWindow();
        const auto edges = [&](const QImage& img, int height) { // a cartolina clara até embaixo e a mesa logo depois da sombra
            const QColor face = img.pixelColor(290, 40 + height - 6), middle = img.pixelColor(290, 40 + height / 2);
            return face != QColor(Qt::white) && qGray(face.rgb()) > 170 && qGray(middle.rgb()) > 200 && img.pixelColor(290, 40 + height + 45) == QColor(Qt::white);
        };
        for (int h = 304; h <= 520; h += 12) {
            piece.setHeight(h);
            const QImage now = window.grabWindow();
            QVERIFY2(edges(now, h), qPrintable(QString::number(h)));
        }
        const int last = int(piece.height());
        QTest::qWait(260); // assentou
        const QImage settled = window.grabWindow();
        CraftSurface fresh;
        fresh.setMaterial(QStringLiteral("cartolina"));
        fresh.setThickness(8);
        fresh.setPosition(QPointF(40, 40));
        fresh.setSize(QSizeF(500, last));
        piece.setVisible(false);
        fresh.setParentItem(window.contentItem());
        QCOMPARE(settled, window.grabWindow());
        fresh.setParentItem(nullptr);
    }

    // A borda não tem emenda: ao longo dos lados, colunas vizinhas da parede e da sombra nunca saltam (num corte de molde
    // malfeito, a sombra pula de escura para clara de um pixel para o outro).
    void theEdgesHaveNoSeams()
    {
        SlabStyle card;
        card.thickness = 10;
        card.radius = 14;
        for (const QSize size : {QSize(611, 480), QSize(700, 333), QSize(937, 512)}) {
            const QImage img = paint(card, size);
            const int x = img.width() - 9; // a sombra, à direita da peça
            int worst = 0;
            for (int y = 60; y < img.height() - 60; ++y)
                worst = std::max(worst, std::abs(qAlpha(img.pixel(x, y)) - qAlpha(img.pixel(x, y - 1))));
            QVERIFY2(worst <= 6, qPrintable(QStringLiteral("%1x%2: salto de %3").arg(size.width()).arg(size.height()).arg(worst)));
        }
    }

    // A moldura é vazada: pela abertura se vê o que está embaixo.
    void theFrameIsOpenInTheMiddle()
    {
        SlabStyle frame;
        frame.material = Material::Wood;
        frame.recess = 8;
        frame.rim = 14;
        for (const QSize size : {QSize(200, 150), QSize(700, 480)}) {
            const QImage img = paint(frame, size);
            QCOMPARE(qAlpha(img.pixel(img.width() / 2, img.height() / 2)), 0);
            QCOMPARE(qAlpha(img.pixel(img.width() / 3, img.height() * 2 / 3)), 0);
        }
    }

    // Apertar afunda a face; a base (onde a peça encosta na mesa) não sai do lugar.
    void pressingSinksTheFaceAndKeepsTheBase()
    {
        SlabStyle b;
        b.thickness = 8;
        const QImage up = paint(b, QSize(60, 50)), down = paint(b, QSize(60, 50), 1.0, 1.0);
        QCOMPARE(up.size(), down.size());
        const auto firstRow = [](const QImage& i) {
            for (int y = 0; y < i.height(); ++y)
                if (qAlpha(i.pixel(i.width() / 3, y)) > 250)
                    return y;
            return -1;
        };
        const auto lastRow = [](const QImage& i) {
            for (int y = i.height() - 1; y >= 0; --y)
                if (qAlpha(i.pixel(i.width() / 3, y)) > 250)
                    return y;
            return -1;
        };
        QVERIFY(firstRow(down) >= firstRow(up) + 4); // a face desceu
        QVERIFY(std::abs(lastRow(down) - lastRow(up)) <= 1); // a base ficou
    }

    // ---------------------------------------------------------------- estados das janelas e painéis
    void aPanelGoesThroughEveryStateAndStopsExactly()
    {
        PanelMotion m;
        QCOMPARE(m.state(), PanelMotion::Closed);
        QVERIFY(!m.isShown());
        QSignalSpy settled(&m, &PanelMotion::settled);
        m.setOpen(true);
        QCOMPARE(m.state(), PanelMotion::Opening);
        QVERIFY(m.isShown());
        QTRY_COMPARE(m.state(), PanelMotion::Open);
        QCOMPARE(m.progress(), 1.0);
        m.setHeld(true);
        QCOMPARE(m.state(), PanelMotion::Moving);
        QTRY_COMPARE(m.lift(), 1.0);
        m.setHeld(false);
        QCOMPARE(m.state(), PanelMotion::Open);
        QTRY_COMPARE(m.lift(), 0.0);
        m.setOpen(false);
        QCOMPARE(m.state(), PanelMotion::Closing);
        QVERIFY(m.isShown() && m.isClosing());
        QTRY_COMPARE(m.state(), PanelMotion::Closed);
        QCOMPARE(m.progress(), 0.0);
        QVERIFY(!m.isShown());
        QCOMPARE(settled.count(), 2);
    }

    // Abrir e fechar no meio do caminho: continua de onde está (nunca salta), leva só o tempo que falta e termina certo.
    void reversingInTheMiddleNeverJumpsAndNeverSticks()
    {
        PanelMotion m;
        double last = m.progress(), biggest = 0;
        connect(&m, &PanelMotion::progressChanged, this, [&] {
            biggest = std::max(biggest, std::abs(m.progress() - last));
            last = m.progress();
        });
        for (int i = 0; i < 24; ++i) {
            const double before = m.progress();
            m.setOpen(!m.isOpen());
            QCOMPARE(m.progress(), before); // inverter não mexe na posição
            QTest::qWait(7 + (i * 13) % 40);
        }
        m.setOpen(true);
        QTRY_COMPARE_WITH_TIMEOUT(m.state(), PanelMotion::Open, 600);
        QCOMPARE(m.progress(), 1.0);
        QVERIFY2(biggest < 0.62, qPrintable(QString::number(biggest))); // (a máquina ocupada pode pular quadros)
    }

    void reducingMotionOpensAndClosesAtOnce()
    {
        PanelMotion m;
        m.setAnimated(false);
        m.setOpen(true);
        QCOMPARE(m.state(), PanelMotion::Open);
        m.setHeld(true);
        QCOMPARE(m.lift(), 1.0);
        m.setHeld(false);
        m.setOpen(false);
        QCOMPARE(m.state(), PanelMotion::Closed);
        m.setAnimated(true);
        m.setOpen(true);
        QCOMPARE(m.state(), PanelMotion::Opening);
        m.setAnimated(false); // desligar no meio também termina na hora
        QCOMPARE(m.state(), PanelMotion::Open);
    }

    // Os tempos pedidos: interações 150 a 220 ms, painéis 180 a 260 ms, montagem 700 a 1200 ms.
    void theDurationsAreTheOnesAsked()
    {
        QVERIFY(PanelMotion::kOpenMs >= 180 && PanelMotion::kOpenMs <= 260);
        QVERIFY(PanelMotion::kCloseMs >= 180 && PanelMotion::kCloseMs <= 260);
        QVERIFY(PanelMotion::kLiftMs >= 150 && PanelMotion::kLiftMs <= 220);
        QVERIFY(SplitMotion::kGlideMs >= 180 && SplitMotion::kGlideMs <= 260);
        QVERIFY(AssemblyClock::kTotalMs >= 700 && AssemblyClock::kTotalMs <= 1200);
        // medido de verdade (com folga para a máquina de testes)
        PanelMotion m;
        QElapsedTimer t;
        t.start();
        m.setOpen(true);
        QTRY_COMPARE(m.state(), PanelMotion::Open);
        QVERIFY2(t.elapsed() >= PanelMotion::kOpenMs - 20 && t.elapsed() < 700, qPrintable(QString::number(t.elapsed())));
    }

    // ---------------------------------------------------------------- a montagem
    void theAssemblyPlacesThePiecesInOrder()
    {
        AssemblyClock a;
        QVERIFY(!a.isActive()); // só a entrada no editor desmonta
        QCOMPARE(a.base(), 1.0);
        a.pose(0);
        for (const double p : {a.base(), a.frame(), a.tools(), a.layers(), a.notebook(), a.accessories()})
            QCOMPARE(p, 0.0);
        // cada peça começa depois da anterior e nenhuma passa do ponto nem volta
        QList<double> starts(6, -1), last(6, 0.0);
        for (int ms = 0; ms <= AssemblyClock::kTotalMs; ms += 5) {
            a.pose(ms);
            const QList<double> now{a.base(), a.frame(), a.tools(), a.layers(), a.notebook(), a.accessories()};
            for (int i = 0; i < 6; ++i) {
                QVERIFY(now[i] >= last[i] - 1e-9 && now[i] <= 1.0);
                if (starts[i] < 0 && now[i] > 0)
                    starts[i] = ms;
            }
            last = now;
        }
        QVERIFY(std::is_sorted(starts.begin(), starts.end()));
        QVERIFY(starts.first() >= 0 && starts.last() > 600);
        for (const double p : last)
            QCOMPARE(p, 1.0);
    }

    // Só na primeira entrada; depois, o editor abre direto.
    // Nenhum instante da montagem pisca: a mesa nunca fica mais escura do que a peça já encaixada (a sombra de uma peça
    // ainda translúcida aparecia através dela por um quadro).
    void theAssemblyNeverFlashes()
    {
        Rig rig(false);
        AssemblyClock* clock = rig.assembly();
        QVERIFY(clock);
        const auto light = [&](const QPoint& p) {
            const QImage img = rig.window->grabWindow();
            double sum = 0;
            for (int y = -4; y <= 4; ++y) // a média de um pedacinho (o papelão tem grão)
                for (int x = -4; x <= 4; ++x)
                    sum += qGray(img.pixel(p + QPoint(x * 2, y * 2)));
            return sum / 81;
        };
        const QPoint bench(rig.window->width() / 2, rig.window->height() - 120); // só a base passa por aqui até o caderno
        clock->pose(0);
        const double table = light(bench);
        clock->pose(300);
        const double board = light(bench);
        for (int ms = 4; ms < 300; ms += 8) {
            clock->pose(ms);
            QVERIFY2(light(bench) > std::min(table, board) - 5, qPrintable(QStringLiteral("%1 ms: %2 (mesa %3, base %4)").arg(ms).arg(light(bench)).arg(table).arg(board)));
        }
        clock->finish();
    }

    void theAssemblyRunsOnceWhenTheEditorOpens()
    {
        Rig rig(true);
        QVERIFY(rig.window);
        AssemblyClock* a = rig.assembly();
        QVERIFY(a && a->isActive());
        QQuickItem* tools = rig.item("toolPanel");
        QVERIFY(tools);
        QElapsedTimer t;
        t.start();
        QTRY_VERIFY(a->isRunning());
        QTRY_VERIFY_WITH_TIMEOUT(!a->isActive(), 4000);
        QVERIFY2(t.elapsed() >= 600, qPrintable(QString::number(t.elapsed())));
        QTRY_COMPARE(tools->opacity(), 1.0);
        QCOMPARE(Rig::shift(tools), QPointF(0, 0));
        // sair para o Teatro e voltar não monta de novo
        rig.shell.showTheater();
        QTest::qWait(60);
        QVERIFY(rig.click("theaterClose") || true);
        const QString path = rig.library.createProject({{"nome", QStringLiteral("Outro")}});
        QVERIFY(rig.shell.openProject(path));
        QTRY_VERIFY(rig.item("editorView"));
        QVERIFY(!a->isActive());
    }

    // Um toque durante a montagem a termina e FAZ o que a pessoa pediu, no botão já no lugar.
    void aTouchDuringTheAssemblyFinishesItAndActsAtOnce()
    {
        Rig rig(true);
        AssemblyClock* a = rig.assembly();
        QVERIFY(a);
        QTRY_VERIFY(a->isRunning());
        QTRY_VERIFY(a->elapsed() > 380); // as ferramentas estão no ar
        QQuickItem* eraser = rig.item("eraserButton");
        QVERIFY(eraser);
        // o lugar final do botão (sem o deslocamento da montagem)
        const QPoint target = (Rig::center(eraser) - Rig::shift(rig.item("toolPanel"))).toPoint();
        QTest::mousePress(rig.window, Qt::LeftButton, Qt::NoModifier, target);
        QVERIFY(!a->isActive());
        QCOMPARE(Rig::shift(rig.item("toolPanel")), QPointF(0, 0));
        QTest::mouseRelease(rig.window, Qt::LeftButton, Qt::NoModifier, target);
        QTRY_COMPARE(rig.stage.tool(), QStringLiteral("eraser"));
    }

    // Antes da vez de cada peça, ela já está no lugar (invisível): desenhar no primeiro instante também funciona.
    void drawingInTheFirstInstantLandsWhereItShould()
    {
        Rig rig(true);
        AssemblyClock* a = rig.assembly();
        QVERIFY(a && a->isActive());
        auto* canvas = rig.window->findChild<DrawingCanvasItem*>();
        QVERIFY(canvas);
        const auto at = [&](double x, double y) { return canvas->mapToScene(canvas->toItem(QPointF(x, y))).toPoint(); };
        QTest::mousePress(rig.window, Qt::LeftButton, Qt::NoModifier, at(200, 270));
        QVERIFY(!a->isActive());
        QTest::mouseMove(rig.window, at(450, 270));
        QTest::mouseMove(rig.window, at(700, 270));
        QTest::mouseRelease(rig.window, Qt::LeftButton, Qt::NoModifier, at(700, 270));
        const CelPtr cel = rig.editor.document()->cel(rig.editor.currentFrameId(), rig.editor.currentLayerId());
        QVERIFY(cel);
        QVERIFY2(std::abs(cel->bounds().center().y() - 270) < 12, qPrintable(QString::number(cel->bounds().center().y())));
    }

    void theAssemblyCanBeTurnedOffAndRespectsReducedMotion()
    {
        Rig rig(false);
        QVERIFY(!rig.assembly()->isActive());
        QVERIFY(rig.click("settingsButton"));
        QVERIFY(rig.settingsAt("geral", "abertura"));
        QTRY_VERIFY(rig.item("toggleAssemblyButton"));
        QTest::qWait(260);
        QVERIFY(rig.click("toggleAssemblyButton"));
        QCOMPARE(rig.shell.settings()->value(QStringLiteral("papercraft/montagem")).toBool(), false);
        QVERIFY(rig.click("toggleAssemblyButton"));
        QCOMPARE(rig.shell.settings()->value(QStringLiteral("papercraft/montagem")).toBool(), true);
        // "Ver" a mostra de novo; "Reduzir animações" a termina na hora
        QVERIFY(rig.click("previewAssemblyButton"));
        QTRY_VERIFY(rig.assembly()->isActive());
        rig.gestures.setReduceMotion(true);
        QTRY_VERIFY(!rig.assembly()->isActive());
    }

    // ---------------------------------------------------------------- janelas na interface de verdade
    void windowsSurviveFastOpeningClosingAndMinimizing()
    {
        g_messages.clear();
        const QtMessageHandler previous = qInstallMessageHandler(collectMessages);
        {
            Rig rig;
            QObject* view = rig.item("editorView");
            QVERIFY(view);
            QQuickItem* panel = rig.item("settingsPanel", false);
            QVERIFY(panel);
            const int waits[] = {0, 16, 40, 90, 5, 130, 25, 60};
            for (int i = 0; i < 26; ++i) {
                if (i % 5 == 3 && view->property("settingsOpen").toBool())
                    rig.workspace.setMinimized(QStringLiteral("ajustes"), !rig.workspace.isMinimized(QStringLiteral("ajustes")),
                                               QStringLiteral("Ajustes"), QStringLiteral("settings"), Qt::white);
                else
                    view->setProperty("settingsOpen", !view->property("settingsOpen").toBool());
                QTest::qWait(waits[i % 8]);
            }
            rig.workspace.setMinimized(QStringLiteral("ajustes"), false);
            view->setProperty("settingsOpen", true);
            QTest::qWait(420);
            QVERIFY(panel->isVisible() && panel->isEnabled());
            QCOMPARE(panel->opacity(), 1.0);
            QCOMPARE(Rig::shift(panel), QPointF(0, 0)); // parou exatamente no lugar
            view->setProperty("settingsOpen", false);
            QTRY_VERIFY(!panel->isVisible());
        }
        qInstallMessageHandler(previous);
        QVERIFY2(g_messages.isEmpty(), qPrintable(g_messages.join('\n')));
    }

    // Em nenhum instante da abertura ou do fechamento uma janela passa da tela, nem no celular mais estreito.
    void windowsStayOnTheScreenInEveryInstant_data()
    {
        QTest::addColumn<QSize>("size");
        QTest::newRow("celular 360x640") << QSize(360, 640);
        QTest::newRow("celular deitado 844x390") << QSize(844, 390);
        QTest::newRow("computador 1180x720") << QSize(1180, 720);
    }
    void windowsStayOnTheScreenInEveryInstant()
    {
        QFETCH(QSize, size);
        Rig rig(false, size);
        QObject* view = rig.item("editorView");
        QVERIFY(view);
        const QRectF screen(QPointF(-1.5, -1.5), QSizeF(size) + QSizeF(3, 3));
        const std::pair<const char*, const char*> windows[] = {{"layersOpen", "overlayLayers"}, {"settingsOpen", "settingsPanel"},
            {"brushLibraryOpen", "brushLibraryPanel"}, {"colorPanelOpen", "colorPanel"}, {"filtersOpen", "filterPanel"}, {"inputOpen", "inputPanel"}};
        for (const auto& [property, name] : windows) {
            QQuickItem* panel = rig.item(name, false);
            QVERIFY2(panel, name);
            for (const bool open : {true, false}) {
                view->setProperty(property, open);
                int seen = 0;
                for (int i = 0; i < 40; ++i) {
                    if (panel->isVisible()) {
                        ++seen;
                        const QRectF r = panel->mapRectToScene(QRectF(0, 0, panel->width() + 1, panel->height()));
                        QVERIFY2(screen.contains(r), qPrintable(QStringLiteral("%1 %2: %3,%4 %5x%6").arg(QLatin1String(name), open ? QStringLiteral("abrindo") : QStringLiteral("fechando"))
                                                                    .arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height())));
                    }
                    QTest::qWait(8);
                }
                if (qstrcmp(name, "overlayLayers") != 0 || size.width() < 800) // no computador as camadas ficam encaixadas
                    QVERIFY2(!open || seen > 5, name);
            }
        }
    }

    // A decoração não toma o lugar do desenho: em cada tela, o Stage encaixado tem pelo menos 90% do tamanho que teria
    // no mesmo espaço sem moldura nem bandeja (a conta da versão anterior: o canvas inteiro, com 18 px de folga).
    void theDecorationLeavesRoomForTheDrawing_data()
    {
        QTest::addColumn<QSize>("size");
        QTest::addColumn<bool>("barClear"); // a barra do Stage fica fora do desenho
        QTest::newRow("celular 360x780") << QSize(360, 780) << true;
        QTest::newRow("celular 390x844") << QSize(390, 844) << true;
        QTest::newRow("celular deitado 844x390") << QSize(844, 390) << true;
        QTest::newRow("tablet em pe 800x1280") << QSize(800, 1280) << true;
        QTest::newRow("tablet 1024x768") << QSize(1024, 768) << true;
        QTest::newRow("computador 1180x720") << QSize(1180, 720) << false; // sem sobra de altura: como na versão anterior
        QTest::newRow("computador 1920x1080") << QSize(1920, 1080) << false;
    }
    void theDecorationLeavesRoomForTheDrawing()
    {
        QFETCH(QSize, size);
        QFETCH(bool, barClear);
        Rig rig(false, size);
        QTest::qWait(150);
        QQuickItem* view = rig.item("stageView");
        auto* canvas = rig.window->findChild<DrawingCanvasItem*>();
        QVERIFY(view && canvas);
        const QRectF drawing(canvas->mapToScene(canvas->toItem(QPointF(0, 0))), canvas->mapToScene(canvas->toItem(QPointF(960, 540))));
        const double bare = std::min((view->width() - 36) / 960, (view->height() - 36) / 540);
        QVERIFY2(drawing.width() / 960 >= bare * 0.9, qPrintable(QStringLiteral("%1 de %2").arg(drawing.width() / 960).arg(bare)));
        QVERIFY(view->mapRectToScene(QRectF(0, 0, view->width(), view->height())).contains(drawing));
        if (!barClear)
            return;
        for (const char* name : {"stageToolbar", "timecode"}) {
            QQuickItem* bar = rig.item(name);
            QVERIFY2(bar, name);
            const QRectF over = bar->mapRectToScene(QRectF(0, 0, bar->width(), bar->height())).intersected(drawing);
            QVERIFY2(over.isEmpty() || over.height() < 10, qPrintable(QStringLiteral("%1 cobre %2x%3 do desenho").arg(QLatin1String(name)).arg(over.width()).arg(over.height())));
        }
    }

    // Mover segue o cursor na hora (sem atraso), sem mudar o tamanho nem girar.
    void movingAWindowFollowsThePointerExactly()
    {
        Rig rig(false, QSize(1400, 1000)); // com espaço em volta da janela
        QVERIFY(rig.click("presetButton"));
        QTest::qWait(320);
        QQuickItem* panel = rig.item("brushLibraryPanel");
        QQuickItem* tab = rig.item("pinceisTab");
        QVERIFY(panel && tab);
        const QPointF start = Rig::layoutPos(panel);
        const QSizeF size(panel->width(), panel->height());
        const QPoint p = tab->mapToScene(QPointF(12, 12)).toPoint();
        QTest::mousePress(rig.window, Qt::LeftButton, Qt::NoModifier, p);
        QTest::mouseMove(rig.window, p + QPoint(20, 6));
        QTest::mouseMove(rig.window, p + QPoint(30, 10));
        const QPointF base = Rig::layoutPos(panel) - QPointF(30, 10);
        for (const QPoint d : {QPoint(60, 20), QPoint(140, 44), QPoint(90, 130), QPoint(210, 12)}) {
            QTest::mouseMove(rig.window, p + d);
            QCOMPARE(Rig::layoutPos(panel) - base, QPointF(d)); // no mesmo evento
            QCOMPARE(Rig::shift(panel), QPointF(0, 0));
            QCOMPARE(panel->rotation(), 0.0);
            QCOMPARE(QSizeF(panel->width(), panel->height()), size);
        }
        QTest::mouseRelease(rig.window, Qt::LeftButton, Qt::NoModifier, p + QPoint(210, 12));
        QVERIFY(Rig::layoutPos(panel) != start);
        QTest::qWait(250);
        QCOMPARE(QSizeF(panel->width(), panel->height()), size);
    }

    // Redimensionar (e mudar o tamanho da janela do aplicativo) no meio da abertura: a peça termina no lugar certo.
    void resizingDuringTheOpeningEndsInTheRightPlace()
    {
        Rig rig;
        QQuickItem* panel = rig.item("settingsPanel", false);
        QVERIFY(rig.click("settingsButton"));
        QTest::qWait(60);
        QVERIFY(panel->isVisible());
        rig.window->resize(1020, 700);
        QTest::qWait(40);
        rig.window->resize(1100, 740);
        QTest::qWait(500);
        QCOMPARE(panel->opacity(), 1.0);
        QCOMPARE(Rig::shift(panel), QPointF(0, 0));
        const QRectF r = panel->mapRectToScene(QRectF(0, 0, panel->width(), panel->height()));
        QVERIFY(QRectF(0, 0, 1100, 740).contains(r));
        QVERIFY(r.right() > 1100 - 40); // continua encostada à direita
    }

    // Recolher para a ficha e voltar, inclusive depois de mudar o tamanho da janela.
    void aResizedWindowMinimizesAndComesBack()
    {
        Rig rig;
        QVERIFY(rig.click("presetButton"));
        QTest::qWait(320);
        QQuickItem* panel = rig.item("brushLibraryPanel");
        QVERIFY(panel);
        const QPoint corner = Rig::center(rig.item("pinceisResize"));
        QTest::mousePress(rig.window, Qt::LeftButton, Qt::NoModifier, corner);
        for (int i = 1; i <= 8; ++i)
            QTest::mouseMove(rig.window, corner + QPoint(6 * i, -7 * i));
        QTest::mouseRelease(rig.window, Qt::LeftButton, Qt::NoModifier, corner + QPoint(48, -56));
        QTest::qWait(60);
        const QRectF before(panel->x(), panel->y(), panel->width(), panel->height());
        QVERIFY(rig.click("pinceisMinimize"));
        QTRY_VERIFY(rig.workspace.isMinimized(QStringLiteral("pinceis")));
        QTRY_VERIFY(!panel->isVisible());
        QTRY_VERIFY(rig.item("trayTab_pinceis"));
        QTest::qWait(220);
        QVERIFY(rig.click("trayTab_pinceis"));
        QTRY_VERIFY(panel->isVisible());
        QTest::qWait(300);
        QCOMPARE(QRectF(panel->x(), panel->y(), panel->width(), panel->height()), before);
        QCOMPARE(panel->opacity(), 1.0);
    }

    // O que está por cima é sólido: tocar numa janela (num botão ou num espaço vazio) não desenha no Stage nem mexe na
    // timeline embaixo dela. Vale para o mouse e para o dedo.
    void windowsAreSolid_data()
    {
        QTest::addColumn<bool>("touch");
        QTest::newRow("mouse") << false;
        QTest::newRow("dedo") << true;
    }
    void windowsAreSolid()
    {
        QFETCH(bool, touch);
        static QPointingDevice* finger = QTest::createTouchDevice();
        Rig rig(false, QSize(1344, 756));
        QObject* view = rig.item("editorView");
        QVERIFY(view);
        view->setProperty("colorPanelOpen", true);
        QTest::qWait(320);
        QQuickItem* panel = rig.item("colorPanel");
        auto* canvas = rig.window->findChild<DrawingCanvasItem*>();
        QQuickItem* cells = rig.item("timelineCells");
        QVERIFY(panel && canvas && cells);
        struct Presses : QObject {
            int count = 0;
            bool eventFilter(QObject*, QEvent* e) override
            {
                count += e->type() == QEvent::MouseButtonPress || e->type() == QEvent::TouchBegin;
                return false;
            }
        } presses;
        canvas->installEventFilter(&presses);
        const auto tap = [&](QPoint p) {
            if (touch) {
                QTest::touchEvent(rig.window, finger).press(0, p, rig.window);
                QTest::touchEvent(rig.window, finger).release(0, p, rig.window);
            } else {
                QTest::mouseClick(rig.window, Qt::LeftButton, Qt::NoModifier, p);
            }
            QCoreApplication::processEvents();
        };
        const auto sceneRect = [](QQuickItem* i) { return i->mapRectToScene(QRectF(0, 0, i->width(), i->height())); };
        // sem a janela, um toque nas células escolhe o quadro (a prova de que o teste sabe ver o vazamento)
        const QRectF grid = sceneRect(cells);
        const int before = rig.editor.currentIndex();
        QCOMPARE(before, 0);
        // as amostras de cor que ficam em cima das células
        QList<QQuickItem*> all;
        rig.items(panel, &all);
        int swatches = 0;
        for (QQuickItem* i : std::as_const(all)) {
            if (!i->isVisible() || !i->property("swatchColor").isValid())
                continue;
            const QPoint c = Rig::center(i);
            if (!grid.contains(c) || !sceneRect(panel).adjusted(4, 4, -4, -20).contains(c))
                continue;
            tap(c);
            ++swatches;
            QCOMPARE(rig.brushes.color(), i->property("swatchColor").value<QColor>()); // o toque valeu para a janela
            QCOMPARE(rig.editor.currentIndex(), before);                              // e só para ela
        }
        QVERIFY2(swatches >= 2, qPrintable(QString::number(swatches)));
        // a beirada do painel, sem botão nenhum: por cima do Stage e por cima da timeline
        const QRectF box = sceneRect(panel), stage = sceneRect(canvas);
        int empty = 0;
        for (double y = box.top() + 6; y < box.bottom() - 40; y += 12) {
            const QPoint p(int(box.left()) + 3, int(y));
            empty += stage.contains(p) || grid.contains(p);
            tap(p);
        }
        QVERIFY(empty > 3);
        QCOMPARE(presses.count, 0);
        QCOMPARE(rig.editor.currentIndex(), before);
        QVERIFY(!rig.editor.canUndo()); // nada foi desenhado
        // fechada a janela, o mesmo lugar volta a ser da timeline
        view->setProperty("colorPanelOpen", false);
        QTRY_VERIFY(!panel->isVisible());
        tap(QPoint(int(grid.left() + rig.timeline.cellWidth() * 1.5), int(grid.top() + 30)));
        QTRY_VERIFY(rig.editor.currentIndex() != before);
    }

    // Fechando, a janela já não segura ninguém: o toque vale para a timeline embaixo dela, o teclado volta para o editor, e
    // ela sai com a mesma aparência (os botões não apagam no caminho).
    void aClosingWindowLetsTheTouchThroughAndKeepsItsLook_data()
    {
        QTest::addColumn<bool>("touch");
        QTest::newRow("mouse") << false;
        QTest::newRow("dedo") << true;
    }
    void aClosingWindowLetsTheTouchThroughAndKeepsItsLook()
    {
        QFETCH(bool, touch);
        static QPointingDevice* finger = QTest::createTouchDevice();
        Rig rig(false, QSize(1344, 756));
        QObject* view = rig.item("editorView");
        QVERIFY(view && rig.click("presetButton"));
        QTest::qWait(320);
        QQuickItem* panel = rig.item("brushLibraryPanel");
        QQuickItem* cells = rig.item("timelineCells");
        QQuickItem* search = rig.item("brushSearch");
        QVERIFY(panel && cells && search);
        search->forceActiveFocus();
        QVERIFY(rig.window->activeFocusItem() && panel->isAncestorOf(rig.window->activeFocusItem()));
        QList<QQuickItem*> all, buttons;
        rig.items(panel, &all);
        for (QQuickItem* i : std::as_const(all))
            if (i->isVisible() && i->isEnabled() && QByteArray(i->metaObject()->className()).startsWith("FlipButton"))
                buttons.append(i);
        QVERIFY(buttons.size() > 3);
        // um ponto das células coberto pela janela, no segundo quadro ou depois
        const auto sceneRect = [](QQuickItem* i) { return i->mapRectToScene(QRectF(0, 0, i->width(), i->height())); };
        const QRectF both = sceneRect(cells).intersected(sceneRect(panel).adjusted(6, 6, -6, -6));
        QVERIFY(both.width() > 20 && both.height() > 20);
        const QPoint at = both.center().toPoint();
        QVERIFY(at.x() > sceneRect(cells).left() + rig.timeline.cellWidth());
        const int before = rig.editor.currentIndex();
        view->setProperty("brushLibraryOpen", false);
        QVERIFY(panel->isVisible()); // ainda saindo
        QVERIFY(!rig.window->activeFocusItem() || !panel->isAncestorOf(rig.window->activeFocusItem()));
        for (QQuickItem* b : std::as_const(buttons))
            QVERIFY(b->isEnabled() && b->opacity() == 1.0);
        if (touch) {
            QTest::touchEvent(rig.window, finger).press(0, at, rig.window);
            QTest::touchEvent(rig.window, finger).release(0, at, rig.window);
        } else {
            QTest::mouseClick(rig.window, Qt::LeftButton, Qt::NoModifier, at);
        }
        QVERIFY(panel->isEnabled());
        QCoreApplication::processEvents();
        QVERIFY(rig.editor.currentIndex() != before);
        QTRY_VERIFY(!panel->isVisible());
        // aberta de novo, volta a ser sólida
        const int now = rig.editor.currentIndex();
        view->setProperty("brushLibraryOpen", true);
        QTest::qWait(320);
        QTest::mouseClick(rig.window, Qt::LeftButton, Qt::NoModifier, QPoint(int(sceneRect(panel).left()) + 4, at.y()));
        QCOMPARE(rig.editor.currentIndex(), now);
    }

    // As camadas encaixadas ao lado do Stage entram e saem pela lateral, inteiras, e o Stage acompanha sem voltar atrás; mudar
    // de ideia no meio continua de onde está; e mudar o tamanho da janela do aplicativo não anima nada.
    void theDockedLayersSlideLikeADrawer_data()
    {
        QTest::addColumn<bool>("leftHanded");
        QTest::newRow("destro") << false;
        QTest::newRow("canhoto") << true;
    }
    void theDockedLayersSlideLikeADrawer()
    {
        QFETCH(bool, leftHanded);
        Rig rig(false, QSize(1344, 756));
        rig.shell.setLeftHanded(leftHanded);
        QTest::qWait(40);
        QQuickItem* side = rig.item("sideLayers");
        QQuickItem* stage = rig.item("stageView");
        QVERIFY(side && side->isVisible() && stage);
        const double docked = stage->width(), whole = side->width();
        const auto slide = [&](double sign) { // até parar: a largura do Stage só anda num sentido, e o painel não encolhe
            double last = stage->width();
            int moving = 0;
            for (int i = 0; i < 60; ++i) {
                QTest::qWait(8);
                const double now = stage->width();
                if ((now - last) * sign < -0.5)
                    return -1;
                moving += std::abs(now - last) > 0.5;
                last = now;
                if (side->width() != whole)
                    return -2;
            }
            return moving;
        };
        QVERIFY(rig.click("layersButton"));
        QVERIFY(side->isVisible()); // ainda saindo
        QVERIFY(slide(+1) >= 0);
        QVERIFY(!side->isVisible());
        const double open = stage->width();
        QVERIFY2(std::abs(open - docked - whole - 7) < 1, qPrintable(QStringLiteral("%1 %2 %3").arg(open).arg(docked).arg(whole)));
        QVERIFY(rig.click("layersButton"));
        QVERIFY(slide(-1) >= 0);
        QVERIFY(side->isVisible());
        QCOMPARE(stage->width(), docked);
        // no meio do caminho, volta de onde está
        QObject* view = rig.item("editorView");
        view->setProperty("layersOpen", false);
        QTest::qWait(90);
        view->setProperty("layersOpen", true);
        QTRY_COMPARE(stage->width(), docked);
        // a janela do aplicativo mudou de tamanho: na hora (baixa demais, as camadas viram janela; de volta, encaixam)
        rig.window->resize(1344, 640);
        QTest::qWait(30);
        QVERIFY(!side->isVisible());
        rig.window->resize(1344, 756);
        QTest::qWait(30);
        QVERIFY(side->isVisible());
        QCOMPARE(stage->width(), docked);
    }

    // Puxar a alça de uma janela que está em cima da timeline muda só o tamanho dela, e exatamente o que o dedo andou
    // (a seleção de quadros, embaixo, disputava o arraste, e a janela saltava para o tamanho máximo).
    void theResizeGripIsNotStolenByWhatLiesBeneath()
    {
        Rig rig(false, QSize(1344, 756));
        QVERIFY(rig.click("presetButton"));
        QTest::qWait(320);
        QQuickItem* panel = rig.item("brushLibraryPanel");
        QQuickItem* tab = rig.item("pinceisTab");
        QQuickItem* cells = rig.item("timelineCells");
        QVERIFY(panel && tab && cells);
        // leva a janela até o canto dela ficar sobre as células
        const QPoint t = tab->mapToScene(QPointF(12, 12)).toPoint();
        QTest::mousePress(rig.window, Qt::LeftButton, Qt::NoModifier, t);
        for (int i = 1; i <= 10; ++i)
            QTest::mouseMove(rig.window, t + QPoint(26 * i, 6 * i));
        QTest::mouseRelease(rig.window, Qt::LeftButton, Qt::NoModifier, t + QPoint(260, 60));
        QTest::qWait(60);
        const QPoint c = Rig::center(rig.item("pinceisResize"));
        QVERIFY(cells->mapRectToScene(QRectF(0, 0, cells->width(), cells->height())).contains(c));
        const QSizeF size(panel->width(), panel->height());
        QTest::mousePress(rig.window, Qt::LeftButton, Qt::NoModifier, c);
        for (int i = 1; i <= 12; ++i) {
            QTest::mouseMove(rig.window, c + QPoint(5 * i, -6 * i));
            QVERIFY2(panel->width() <= size.width() + 5 * i + 1 && panel->height() >= size.height() - 6 * i - 1,
                     qPrintable(QStringLiteral("passo %1: %2x%3").arg(i).arg(panel->width()).arg(panel->height())));
            QCOMPARE(rig.editor.currentIndex(), 0);
        }
        QTest::mouseRelease(rig.window, Qt::LeftButton, Qt::NoModifier, c + QPoint(60, -72));
        QCOMPARE(QSizeF(panel->width(), panel->height()), size + QSizeF(60, -72));
        QCOMPARE(rig.editor.currentIndex(), 0);
        QCOMPARE(rig.timeline.selectionCount(), 1);
    }

    // O caderno termina onde a mesa termina, em qualquer tela, recém-aberta ou virada (no Qt 6.5.3 a altura dele parava
    // de acompanhar a da gaveta quando o layout passava de compacto para largo, e o caderno saía da janela).
    void theNotebookEndsWhereTheTableEnds_data()
    {
        QTest::addColumn<QSize>("size");
        for (QSize s : {QSize(1180, 720), QSize(1920, 1080), QSize(800, 600), QSize(390, 844), QSize(844, 390), QSize(800, 1280)})
            QTest::addRow("%dx%d", s.width(), s.height()) << s;
    }
    void theNotebookEndsWhereTheTableEnds()
    {
        QFETCH(QSize, size);
        Rig rig(false, size);
        const auto check = [&](const char* when) {
            QTest::qWait(300);
            const auto bottom = [&](const char* name) {
                QQuickItem* it = rig.item(name);
                return it ? it->mapRectToScene(QRectF(0, 0, it->width(), it->height())).bottom() : -1;
            };
            QVERIFY2(std::abs(bottom("timelineNotebook") - bottom("workArea")) < 1
                         && std::abs(bottom("timelineRegion") - bottom("workArea")) < 1,
                     qPrintable(QStringLiteral("%1: caderno até %2, gaveta até %3, mesa até %4").arg(QLatin1String(when))
                                    .arg(bottom("timelineNotebook")).arg(bottom("timelineRegion")).arg(bottom("workArea"))));
        };
        check("aberta neste tamanho");
        rig.window->resize(size.transposed());
        check("virada");
        rig.window->resize(size);
        check("desvirada");
        rig.stage.setTimelineCollapsed(true);
        QTest::qWait(300);
        rig.stage.setTimelineCollapsed(false);
        check("reaberta");
        rig.stage.setFullscreen(true);
        QTest::qWait(60);
        rig.stage.setFullscreen(false);
        check("depois da tela cheia");
    }

    // Com lugar para poucas linhas (celular deitado), a que aparece na timeline é a da camada em que se desenha: ao abrir e
    // ao virar o aparelho.
    void theCurrentLayerRowIsAlwaysInSight()
    {
        const QSize low(844, 390), tall(844, 800);
        Rig rig(false, low);
        const auto check = [&](const char* when) {
            QTest::qWait(60);
            QQuickItem* header = rig.item("timelineLayerHeader");
            const QObject* panel = rig.item("timelinePanel");
            QVERIFY(header && panel);
            const double rowH = panel->property("rowH").toDouble(), y = panel->property("rowsY").toDouble();
            const double top = (rig.editor.layerCount() - 1 - rig.editor.currentLayerIndex()) * rowH - y;
            QVERIFY2(top > -0.5 && top + rowH < header->height() + 0.5,
                     qPrintable(QStringLiteral("%1, camada %2: linha em %3, à vista até %4").arg(QLatin1String(when))
                                    .arg(rig.editor.currentLayerIndex()).arg(top).arg(header->height())));
        };
        check("recém-aberta");
        for (int layer = 0; layer < rig.editor.layerCount(); ++layer) {
            rig.window->resize(tall);
            QTest::qWait(40);
            rig.editor.selectLayer(rig.editor.document()->layerAt(layer).id);
            check("alta");
            rig.window->resize(low);
            check("baixa");
        }
    }

    // Alargar uma janela até o limite: a cartolina acompanha (o conteúdo de algumas telas ficava preto ao crescer).
    void enlargingAWindowKeepsItsPaper()
    {
        Rig rig(false, QSize(1344, 756));
        QVERIFY(rig.click("presetButton"));
        QTest::qWait(320);
        QQuickItem* panel = rig.item("brushLibraryPanel");
        QVERIFY(panel);
        const QPoint c = Rig::center(rig.item("pinceisResize"));
        const double width = panel->width();
        QTest::mousePress(rig.window, Qt::LeftButton, Qt::NoModifier, c);
        for (int i = 1; i <= 8; ++i) {
            QTest::mouseMove(rig.window, c + QPoint(60 * i, 3 * i));
            const QImage img = rig.window->grabWindow();
            const QRect face = panel->mapRectToScene(QRectF(0, 0, panel->width(), panel->height())).toAlignedRect().adjusted(4, 4, -12, -12);
            int black = 0;
            for (int y = face.top(); y < std::min(face.bottom(), img.height()); y += 4)
                for (int x = face.left(); x < std::min(face.right(), img.width()); x += 4)
                    black += img.pixel(x, y) == qRgb(0, 0, 0);
            QVERIFY2(black < 20, qPrintable(QStringLiteral("largura %1: %2 pontos pretos").arg(panel->width()).arg(black)));
        }
        QTest::mouseRelease(rig.window, Qt::LeftButton, Qt::NoModifier, c + QPoint(480, 24));
        QVERIFY(panel->width() > width + 400);
    }

    // O roteiro do teste de mesmo assunto em tst_ui, com a janela de Ajustes fechada na hora de puxar a borda das camadas.
    void leftHandedModeAndResizableLayers()
    {
        Rig rig(false, QSize(1400, 860));
        const auto x = [&](const char* name) { return rig.item(name)->mapToScene(QPointF()).x(); };
        QVERIFY(rig.item("toolPanel") && rig.item("stageView") && rig.item("sideLayers"));
        QVERIFY(x("toolPanel") < x("stageView") && x("stageView") < x("sideLayers"));
        QVERIFY(rig.click("settingsButton"));
        QTRY_VERIFY(rig.item("leftHandButton"));
        QTest::qWait(260);
        QVERIFY(rig.click("leftHandButton"));
        QTRY_VERIFY(x("sideLayers") < x("stageView") && x("stageView") < x("toolPanel"));
        QVERIFY(rig.click("rightHandButton"));
        QTRY_VERIFY(x("toolPanel") < x("stageView"));
        QQuickItem* panel = rig.item("sideLayers");
        const double before = panel->width();
        const QPoint from = Rig::center(rig.item("layersResizeHandle"));
        const auto pull = [&] {
            QTest::mousePress(rig.window, Qt::LeftButton, Qt::NoModifier, from);
            QTest::mouseMove(rig.window, from - QPoint(40, 0));
            QTest::mouseMove(rig.window, from - QPoint(80, 0));
            QTest::mouseRelease(rig.window, Qt::LeftButton, Qt::NoModifier, from - QPoint(80, 0));
            QTest::qWait(30);
        };
        QVERIFY(rig.item("settingsPanel")->mapRectToScene(QRectF(QPointF(0, 0), rig.item("settingsPanel")->size())).contains(from)); // a janela está em cima
        pull();
        QCOMPARE(panel->width(), before); // e segura o arraste
        QVERIFY(rig.click("settingsButton"));
        QTRY_VERIFY(!rig.item("settingsPanel"));
        pull();
        QTRY_VERIFY(panel->width() > before + 50);
        QVERIFY(rig.shell.layersPanelWidth() > before + 50);
        rig.shell.setLayersPanelWidth(5000);
        QCOMPARE(rig.shell.layersPanelWidth(), AppShell::kMaxLayersWidth);
    }

    // As camadas soltam numa janela e encaixam de volta.
    void layersFloatInAWindowAndDockBack()
    {
        Rig rig;
        QVERIFY(rig.item("sideLayers"));
        QQuickItem* view = rig.item("stageView");
        const double before = view->width();
        QVERIFY(rig.click("modeButton"));
        QTRY_VERIFY(rig.item("layersWindowButton"));
        QTest::qWait(260);
        QVERIFY(rig.click("layersWindowButton"));
        QTRY_VERIFY(!rig.item("sideLayers"));
        QTRY_VERIFY(rig.item("overlayLayers"));
        QTRY_VERIFY(view->width() > before + 150);
        QVERIFY(rig.click("layersWindowButton"));
        QTRY_VERIFY(rig.item("sideLayers"));
        QTRY_VERIFY(!rig.item("overlayLayers"));
    }

    // ---------------------------------------------------------------- a divisa Stage / caderno
    void theDividerFollowsTheGestureAndGlidesOnlyWhenAsked()
    {
        Rig rig(false, QSize(1180, 900));
        SplitMotion* split = rig.split();
        QQuickItem* divider = rig.item("stageDivider");
        QQuickItem* drawer = rig.item("timelineRegion");
        QQuickItem* region = rig.item("stageRegion");
        QVERIFY(split && divider && drawer && region);
        QCOMPARE(split->value(), double(rig.stage.stageHeight()));
        // arrastando: no mesmo evento, tudo junto
        const QPoint p = divider->mapToScene(QPointF(120, divider->height() / 2)).toPoint();
        QTest::mousePress(rig.window, Qt::LeftButton, Qt::NoModifier, p);
        for (const int dy : {5, 14, 40, 64, 30, -20}) {
            QTest::mouseMove(rig.window, p + QPoint(0, dy));
            QCOMPARE(split->value(), double(rig.stage.stageHeight()));
            QVERIFY(!split->isGliding());
            QCOMPARE(divider->y(), split->value());
            QCOMPARE(region->height(), split->value());
            QCOMPARE(drawer->y(), split->value() + rig.stage.dividerThickness());
        }
        QTest::mouseRelease(rig.window, Qt::LeftButton, Qt::NoModifier, p + QPoint(0, -20));
        QTest::qWait(40);
        // recolher: o caderno desce INTEIRO (a altura não muda) e some só quando sai da mesa
        const double full = drawer->height();
        const int open = rig.stage.stageHeight();
        rig.stage.toggleTimeline();
        QVERIFY(split->isGliding());
        QTest::qWait(60);
        QCOMPARE(drawer->height(), full);
        QVERIFY(split->value() > open && split->value() < rig.stage.stageHeight());
        // mudar de ideia no meio: volta de onde está, sem saltar
        const double middle = split->value();
        rig.stage.toggleTimeline();
        QVERIFY(std::abs(split->value() - middle) < 1);
        QTRY_VERIFY(!split->isGliding());
        QCOMPARE(split->value(), double(open));
        for (int i = 0; i < 9; ++i) { // nervoso: termina recolhido e certo
            rig.stage.toggleTimeline();
            QTest::qWait(10 + 17 * (i % 3));
        }
        QTRY_VERIFY(!split->isGliding());
        QVERIFY(rig.stage.isTimelineCollapsed());
        QTRY_VERIFY(!rig.item("timelineRegion"));
        QCOMPARE(split->value(), double(rig.stage.stageHeight()));
        // redimensionar a janela do aplicativo: na hora, sem deslizar
        rig.stage.setTimelineCollapsed(false);
        QTRY_VERIFY(!split->isGliding());
        rig.window->resize(1180, 820);
        QTRY_COMPARE(split->value(), double(rig.stage.stageHeight()));
        QVERIFY(!split->isGliding());
    }

    // ---------------------------------------------------------------- o desenho continua intacto
    // A moldura fica toda fora do Stage: com ou sem ela, cada pixel do desenho na tela é o mesmo.
    void theFrameNeverTouchesTheDrawing()
    {
        Rig rig;
        auto* canvas = rig.window->findChild<DrawingCanvasItem*>();
        auto* frame = rig.window->findChild<StageFrame*>(QStringLiteral("stageFrame"));
        QVERIFY(canvas && frame);
        const auto stageRect = [&] {
            const QPointF a = canvas->mapToScene(canvas->toItem(QPointF(0, 0))), b = canvas->mapToScene(canvas->toItem(QPointF(960, 540)));
            const QRectF well = canvas->mapRectToScene(QRectF(0, 0, canvas->width(), canvas->height()));
            return QRectF(a, b).intersected(well.adjusted(8, 14, -2, -2)).adjusted(1, 1, -1, -1).toAlignedRect(); // sem a sombra da bandeja
        };
        QList<double> zooms{0.0, 0.3, 0.8, 2.0}; // ajustado, e depois vários, com a vista em posições quebradas
        for (int i = 0; i < 16; ++i)
            zooms.append(0.23 + i * 0.131);
        for (const double zoom : std::as_const(zooms)) {
            if (zoom > 0)
                rig.stage.viewport()->setView(zoom, QPointF(480 + std::fmod(zoom * 37, 5), 270 - std::fmod(zoom * 91, 7)));
            QTest::qWait(30);
            const QRect r = stageRect();
            QVERIFY(r.width() > 40 && r.height() > 40);
            QVERIFY(frame->isVisible());
            for (const char* extra : {"stageToolbar", "timecode", "frameCounter"}) // etiquetas por cima do Stage não contam
                if (QQuickItem* i = rig.item(extra))
                    i->setOpacity(0);
            const QImage with = rig.window->grabWindow().copy(r);
            frame->setVisible(false);
            const QImage without = rig.window->grabWindow().copy(r);
            frame->setVisible(true);
            QRect differing;
            for (int y = 0; y < with.height(); ++y)
                for (int x = 0; x < with.width(); ++x)
                    if (with.pixel(x, y) != without.pixel(x, y))
                        differing |= QRect(x, y, 1, 1);
            QVERIFY2(differing.isNull(), qPrintable(QStringLiteral("zoom %1: %2,%3 %4x%5 de %6x%7").arg(zoom).arg(differing.x()).arg(differing.y())
                                                        .arg(differing.width()).arg(differing.height()).arg(r.width()).arg(r.height())));
        }
    }

    // A moldura acompanha a vista: cada canto da abertura fica junto do canto do Stage, com zoom, arrasto e giro.
    void theFrameFollowsTheViewEvenTurned()
    {
        Rig rig;
        auto* canvas = rig.window->findChild<DrawingCanvasItem*>();
        auto* frame = rig.window->findChild<StageFrame*>(QStringLiteral("stageFrame"));
        QVERIFY(canvas && frame);
        const auto check = [&] {
            // o canto de baixo à direita do Stage, visto da moldura: a uma borda e uma folga fixas do canto dela
            const QPointF c = frame->mapFromItem(canvas, canvas->toItem(QPointF(960, 540)));
            const QPointF gap = QPointF(frame->width(), frame->height()) - c;
            return std::abs(gap.x() - gap.y()) < 0.6 && gap.x() > frame->rim() && gap.x() < frame->rim() + 6;
        };
        QVERIFY(check());
        rig.stage.viewport()->setView(0.7, QPointF(300, 200));
        QVERIFY(check());
        rig.stage.viewport()->rotateBy(33);
        QVERIFY(check());
        rig.stage.viewport()->fit();
        QVERIFY(check());
    }
};

QTEST_MAIN(TstPaperCraft)
#include "tst_papercraft.moc"
