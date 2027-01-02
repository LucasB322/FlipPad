// As Configurações e tudo o que elas ligam: a engrenagem do Teatro e a janela do editor, os sons, a acessibilidade (tamanhos, temas,
// botões no lugar de arrastar), o teclado, o que o leitor de tela recebe e o Tutorial com as lições em projeto de demonstração.
//
// O que estes testes NÃO provam: que o TalkBack, o VoiceOver, o Narrador, o NVDA e o Orca leem bem a interface. Eles conferem o que o
// aplicativo entrega a esses programas (nomes, papéis, estados, ações e avisos); a leitura de verdade está em docs/ACESSIBILIDADE.md.
#include "Rig.h"

#include <QAccessible>
#include <QCryptographicHash>
#include <QQmlExpression>
#include <QtQml>

#include <atomic>
#include <cmath>
#include <functional>

#include "AccessService.h"
#include "Announcer.h"
#include "AtelierSounds.h"
#include "FocusGuide.h"
#include "LanguageService.h"
#include "SceneReader.h"
#include "Theme.h"
#include "TutorialService.h"
#include "app/QmlTypes.h"
#include "domain/AnimationDocument.h"

using namespace flippad;
using namespace flippad::papercraft;
using namespace flippad::papercraft::testing;

namespace {

// Uma saída de som de mentira: puxa as amostras quando o teste manda e guarda o que tocaria.
struct FakeOutput : AudioOutput {
    static inline QList<FakeOutput*> all;
    static FakeOutput* music() // a da música é a de reserva grande (a dos efeitos tem de soar junto com o toque)
    {
        for (FakeOutput* o : std::as_const(all))
            if (o->bufferUs > 200'000 && o->running())
                return o;
        return nullptr;
    }
    const qint64 bufferUs;
    media::AudioMixer* mixer = nullptr;
    qint64 played = 0;
    int starts = 0;
    float peak = 0;
    explicit FakeOutput(qint64 us) : bufferUs(us) { all << this; }
    ~FakeOutput() override { all.removeAll(this); }
    bool available() const override { return true; }
    QString unavailableReason() const override { return {}; }
    bool start(media::AudioMixer* m) override
    {
        mixer = m;
        m->setOutputFormat(48000, 2);
        played = 0;
        ++starts;
        return true;
    }
    void stop() override { mixer = nullptr; }
    bool running() const override { return mixer != nullptr; }
    qint64 playedUs() const override { return played; }
    int sampleRate() const override { return 48000; }
    int channels() const override { return 2; }
    // `us` microssegundos de som; devolve o pico (0..1)
    float pull(qint64 us)
    {
        peak = 0;
        QVector<qint16> block(2 * 480);
        for (qint64 t = 0; t < us && mixer; t += 10'000) {
            mixer->render(block.data(), 480);
            for (qint16 v : std::as_const(block))
                peak = std::max(peak, std::abs(int(v)) / 32768.f);
            played += 10'000;
        }
        return peak;
    }
};

double luminance(const QColor& c)
{
    const auto part = [](double v) { return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
    return 0.2126 * part(c.redF()) + 0.7152 * part(c.greenF()) + 0.0722 * part(c.blueF());
}
double contrast(const QColor& a, const QColor& b)
{
    const double x = luminance(a), y = luminance(b);
    return (std::max(x, y) + 0.05) / (std::min(x, y) + 0.05);
}

template <class T>
T* singleton(Rig& rig, const char* name)
{
    return rig.engine.singletonInstance<T*>(qmlTypeId("PaperCraft", 1, 0, name));
}

QVariant js(Rig& rig, const QString& code)
{
    QQmlExpression e(qmlContext(rig.window), rig.window, code);
    const QVariant v = e.evaluate();
    if (e.hasError())
        qWarning().noquote() << e.error().toString();
    return v;
}

QString spoken(QQuickItem* item)
{
    QAccessibleInterface* a = QAccessible::queryAccessibleInterface(item);
    return a ? a->text(QAccessible::Name) : QString();
}

// rola a lista em volta, se preciso, e toca
bool tap(Rig& rig, const char* name)
{
    singleton<FocusGuide>(rig, "Guide")->whereIs(QString::fromUtf8(name), true);
    QTest::qWait(20);
    return rig.click(name);
}

QByteArray hashOf(const QString& path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QCryptographicHash::hash(f.readAll(), QCryptographicHash::Sha256) : QByteArray();
}

} // namespace

class TstConfiguracoes : public QObject {
    Q_OBJECT

    static void openSettings(Rig& rig, const char* page, const char* section = nullptr)
    {
        if (!rig.item("settingsBook"))
            QVERIFY(rig.click(rig.item("theaterSettingsButton") ? "theaterSettingsButton" : "settingsButton"));
        QTRY_VERIFY(rig.item("settingsBook"));
        QVERIFY(rig.click((QByteArray("settingsTab_") + page).constData()));
        if (section)
            QVERIFY(tap(rig, (QByteArray("settingsSection_") + section).constData()));
        QTest::qWait(30);
    }

private slots:
    void initTestCase()
    {
        qInstallMessageHandler(collectMessages);
        registerQmlTypes();
    }
    void init()
    {
        g_messages.clear();
        AtelierSounds::outputMaker() = [](qint64 us) -> std::unique_ptr<AudioOutput> { return std::make_unique<FakeOutput>(us); };
    }
    void cleanup()
    {
        LanguageService::apply(QStringLiteral("pt_BR"));
        Theme::setLook(QStringLiteral("papel"), 1.0);
        Theme::setReduceMotion(false);
        QVERIFY2(g_messages.isEmpty(), qPrintable(g_messages.join('\n')));
    }

    // ================================================================== o painel
    void theGearOpensAndClosesTheSettings()
    {
        Rig rig(false, QSize(1180, 720), true);
        QVERIFY(rig.window);
        QVERIFY(rig.item("theaterSettingsButton"));
        QVERIFY(!rig.item("settingsPiece")); // só existe depois da primeira vez
        QVERIFY(rig.click("theaterSettingsButton"));
        QTRY_VERIFY(rig.item("settingsPiece"));
        for (const char* page : {"idioma", "audio", "acesso", "geral", "tutorial"}) {
            QVERIFY2(rig.click((QByteArray("settingsTab_") + page).constData()), page);
            QTRY_VERIFY(!rig.item("settingsHeading")->property("text").toString().isEmpty());
            QTRY_VERIFY(rig.item("settingsPage")->property("item").value<QQuickItem*>());
        }
        QVERIFY(rig.click("settingsCloseButton"));
        QTRY_VERIFY(!rig.item("settingsPiece"));
        // Esc e o toque fora também fecham
        QVERIFY(rig.click("theaterSettingsButton"));
        QTRY_VERIFY(rig.item("settingsPiece"));
        QTest::qWait(250);
        QTest::keyClick(rig.window, Qt::Key_Escape);
        QTRY_VERIFY(!rig.item("settingsPiece"));
        QVERIFY(rig.click("theaterSettingsButton"));
        QTRY_VERIFY(rig.item("settingsPiece"));
        QTest::qWait(250);
        QTest::mouseClick(rig.window, Qt::LeftButton, Qt::NoModifier, QPoint(6, 700));
        QTRY_VERIFY(!rig.item("settingsPiece"));
        QCOMPARE(rig.shell.screen(), QStringLiteral("teatro"));
    }

    // Ao fechar uma janela, a tela de trás responde na hora: o fundo escuro ainda está sumindo, mas já não segura os toques.
    void whatIsBehindAnswersWhileAWindowCloses()
    {
        {
            Rig rig(false, QSize(1180, 720), true);
            QVERIFY(rig.click("theaterSettingsButton"));
            QTRY_VERIFY(rig.item("settingsPiece"));
            QTest::qWait(250);
            QVERIFY(rig.click("settingsCloseButton"));
            QVERIFY(rig.click("createNewButton"));
            QTRY_VERIFY(rig.item("newProjectSheet"));
        }
        Rig rig;
        QVERIFY(rig.click("exportButton"));
        QTRY_VERIFY(rig.item("exportPanel"));
        QTest::qWait(250);
        js(rig, QStringLiteral("screens.item.editorScreen.exportOpen = false"));
        QVERIFY(rig.click("eraserButton"));
        QCOMPARE(rig.stage.tool(), QStringLiteral("eraser"));
    }

    void theSettingsAreInTheEditorToo()
    {
        Rig rig;
        QVERIFY(rig.click("settingsButton"));
        QTRY_VERIFY(rig.item("settingsPanel"));
        for (const char* page : {"idioma", "audio", "acesso", "geral", "tutorial"})
            QVERIFY2(rig.item((QByteArray("settingsTab_") + page).constData()), page);
        QVERIFY(rig.click("settingsCloseButton"));
        QTRY_VERIFY(!rig.item("settingsPanel"));
    }

    // Celular em pé, celular deitado, tablet e computador: as abas e o conteúdo cabem, e o que passa rola.
    void theSettingsFitEveryScreen_data()
    {
        QTest::addColumn<QSize>("size");
        QTest::newRow("celular") << QSize(360, 640);
        QTest::newRow("deitado") << QSize(780, 360);
        QTest::newRow("tablet") << QSize(800, 1180);
        QTest::newRow("computador") << QSize(1500, 900);
    }
    void theSettingsFitEveryScreen()
    {
        QFETCH(QSize, size);
        Rig rig(false, size, true);
        QVERIFY(rig.click("theaterSettingsButton"));
        QTRY_VERIFY(rig.item("settingsPiece"));
        QTest::qWait(300);
        const QRectF window(QPointF(0, 0), QSizeF(size));
        QVERIFY(window.contains(rig.item("settingsPiece")->mapRectToScene(QRectF(0, 0, 1, 1))));
        for (const char* page : {"idioma", "audio", "acesso", "geral", "tutorial"}) {
            const QByteArray tab = QByteArray("settingsTab_") + page;
            QQuickItem* t = rig.item(tab.constData());
            QVERIFY2(t, page);
            QVERIFY2(window.contains(t->mapRectToScene(QRectF(0, 0, t->width(), t->height()))), page);
            QVERIFY(rig.click(tab.constData()));
            QTest::qWait(60);
            QQuickItem* flick = rig.item("settingsFlick");
            QVERIFY(flick->height() > 100);
            QVERIFY2(rig.item("settingsPage")->width() <= flick->width() + 1, page);
        }
    }

    // Tudo o que se escolhe continua escolhido quando o aplicativo abre de novo.
    void everyChoiceSurvivesARestart()
    {
        QTemporaryDir dir;
        const QString ini = dir.filePath(QStringLiteral("papercraft.ini"));
        {
            QSettings s(ini, QSettings::IniFormat);
            AccessService a(&s);
            QVERIFY(!a.customized());
            a.setUiScale(1.3);
            a.setTextScale(1.4);
            a.setTheme(QStringLiteral("claro"));
            a.setOutlines(true);
            a.setPlain(true);
            a.setIconLabels(true);
            a.setAnnounce(false);
            a.setSpeak(true);
            a.setBigTargets(true);
            a.setSpacious(true);
            a.setStepButtons(true);
            a.setAssistBar(true);
            a.setAssistSide(QStringLiteral("embaixo"));
            a.setRepeatGuard(600);
            a.setHelpButtons(false);
            a.setConfirmDeletes(true);
            QVERIFY(a.customized());
            AtelierSounds m(&s);
            m.setMusicOn(false);
            m.setMusicVolume(0.25);
            m.setEffectsVolume(0.4);
            m.setMuted(true);
            TutorialService t(&s, nullptr, nullptr, nullptr);
            t.visit(QStringLiteral("onion"), 1);
            t.setDone(QStringLiteral("criar"), true);
            LanguageService l(&s);
            s.sync();
        }
        QSettings s(ini, QSettings::IniFormat);
        AccessService a(&s);
        QCOMPARE(a.uiScale(), 1.3);
        QCOMPARE(a.textScale(), 1.4);
        QCOMPARE(a.theme(), QStringLiteral("claro"));
        QVERIFY(a.outlines() && a.plain() && a.iconLabels() && !a.announce() && a.speak() && a.bigTargets() && a.spacious() && a.stepButtons() && a.assistBar());
        QCOMPARE(a.assistSide(), QStringLiteral("embaixo"));
        QCOMPARE(a.repeatGuard(), 600);
        QVERIFY(!a.helpButtons() && a.confirmDeletes());
        AtelierSounds m(&s);
        QVERIFY(!m.musicOn() && m.effectsOn() && m.muted());
        QCOMPARE(m.musicVolume(), 0.25);
        QCOMPARE(m.effectsVolume(), 0.4);
        TutorialService t(&s, nullptr, nullptr, nullptr);
        QCOMPARE(t.stateOf(QStringLiteral("onion")), QStringLiteral("andamento"));
        QCOMPARE(t.partOf(QStringLiteral("onion")), 1);
        QCOMPARE(t.lastId(), QStringLiteral("onion"));
        QCOMPARE(t.stateOf(QStringLiteral("criar")), QStringLiteral("feito"));
        a.restoreDefaults();
        QVERIFY(!a.customized());
    }

    // ================================================================== sons
    void theMusicPlaysOnlyWhereProjectsAreCreated()
    {
        Rig rig(false, QSize(1180, 720), true);
        auto* sounds = singleton<AtelierSounds>(rig, "Sounds");
        QVERIFY(sounds && sounds->available());
        QTest::qWait(150);
        QVERIFY(!sounds->musicRoom() && !sounds->musicPlaying()); // no Teatro, silêncio
        QVERIFY(rig.click("createNewButton"));
        QVERIFY(sounds->musicRoom());
        QTRY_VERIFY_WITH_TIMEOUT(sounds->musicPlaying(), 15000); // (a música é lida do arquivo em segundo plano)
        QCOMPARE(sounds->musicVoices(), 1);
        FakeOutput* out = FakeOutput::music();
        QVERIFY(out);
        QVERIFY(out->pull(50'000) < 0.02f); // entra devagar
        out->pull(1'600'000);
        QVERIFY(out->pull(4'000'000) > 0.02f); // e soa
        QCOMPARE(out->starts, 1);
        // fechar e abrir depressa: continua a mesma música, com uma voz só
        for (int i = 0; i < 6; ++i) {
            QVERIFY(rig.click("newProjectCloseButton"));
            QTest::qWait(30);
            QVERIFY(!sounds->musicRoom());
            QVERIFY(js(rig, QStringLiteral("screens.item.theater.newOpen = true")).toBool());
            QTest::qWait(30);
        }
        QVERIFY(sounds->musicPlaying());
        QVERIFY(sounds->musicVoices() <= 1);
        QCOMPARE(out->starts, 1);
        // sair: some em menos de um segundo e para de verdade
        QVERIFY(rig.click("newProjectCloseButton"));
        QTRY_VERIFY_WITH_TIMEOUT((out->pull(100'000), !sounds->musicPlaying()), 5000);
        QVERIFY(!out->running());
        // no editor também não toca
        QVERIFY(rig.click("createNewButton"));
        QTRY_VERIFY(sounds->musicPlaying());
        rig.shell.createProject({{QStringLiteral("nome"), QStringLiteral("Som")}});
        QCOMPARE(rig.shell.screen(), QStringLiteral("editor"));
        QVERIFY(!sounds->musicRoom());
        out = FakeOutput::music();
        QVERIFY(out);
        QTRY_VERIFY_WITH_TIMEOUT((out->pull(100'000), !sounds->musicPlaying()), 5000);
    }

    // Duas voltas inteiras: nunca mais de duas vozes (na virada), nunca um buraco, e o volume igual dos dois lados da emenda.
    void theLoopHasNoGap()
    {
        AtelierSounds sounds(nullptr);
        sounds.setMusicRoom(true);
        QTRY_VERIFY_WITH_TIMEOUT(sounds.musicPlaying(), 15000);
        FakeOutput* out = FakeOutput::music();
        QVERIFY(out);
        float quietest = 10;
        int voices = 0;
        for (int s = 0; s < 2 * 141; ++s) { // meio segundo por vez, 141 s
            const float peak = out->pull(500'000);
            QTest::qWait(s % 4 == 0 ? 110 : 0); // o relógio que agenda a próxima volta
            voices = std::max(voices, sounds.musicVoices());
            if (s > 4)
                quietest = std::min(quietest, peak);
        }
        QVERIFY(sounds.musicPlaying());
        QVERIFY2(voices <= 2, qPrintable(QString::number(voices)));
        QVERIFY2(quietest > 0.01f, qPrintable(QString::number(quietest)));
        QCOMPARE(out->starts, 1);
    }

    void theSoundControlsAreIndependent()
    {
        Rig rig;
        auto* sounds = singleton<AtelierSounds>(rig, "Sounds");
        QSignalSpy played(sounds, &AtelierSounds::played);
        openSettings(rig, "audio");
        played.clear();
        QVERIFY(tap(rig, "musicSwitch"));
        QVERIFY(!sounds->musicOn() && sounds->effectsOn() && !sounds->muted());
        QVERIFY(tap(rig, "effectsSwitch"));
        QVERIFY(!sounds->effectsOn() && !sounds->musicOn());
        played.clear();
        QVERIFY(tap(rig, "effectsVolumeMinus")); // desligado: nem o botão nem o som
        QCOMPARE(sounds->effectsVolume(), 0.7);
        QCOMPARE(played.size(), 0);
        QVERIFY(tap(rig, "effectsSwitch"));
        QVERIFY(sounds->effectsOn() && !sounds->musicOn());
        QVERIFY(tap(rig, "effectsVolumeMinus"));
        QCOMPARE(sounds->effectsVolume(), 0.6);
        QCOMPARE(sounds->musicVolume(), 0.6);
        QVERIFY(tap(rig, "musicSwitch"));
        QVERIFY(tap(rig, "musicVolumePlus"));
        QCOMPARE(sounds->musicVolume(), 0.7);
        QCOMPARE(sounds->effectsVolume(), 0.6);
        // silenciar tudo não muda as escolhas: ao voltar, está tudo como antes
        QVERIFY(tap(rig, "muteAll"));
        QVERIFY(sounds->muted() && sounds->musicOn() && sounds->effectsOn());
        played.clear();
        sounds->play(QStringLiteral("rascunho"));
        sounds->play(QStringLiteral("chocalho"));
        QCOMPARE(played.size(), 0);
        QVERIFY(tap(rig, "muteAll"));
        sounds->play(QStringLiteral("rascunho"));
        QCOMPARE(played.size(), 1);
    }

    void buttonsScratchAndOnlyConfirmedDeletionsRattle()
    {
        Rig rig(false, QSize(1180, 720), true);
        auto* sounds = singleton<AtelierSounds>(rig, "Sounds");
        const QString path = rig.library.createProject({{QStringLiteral("nome"), QStringLiteral("Vai embora")}});
        QVERIFY(!path.isEmpty());
        QTest::qWait(60);
        QStringList heard;
        connect(sounds, &AtelierSounds::played, this, [&heard](const QString& name) { heard << name; });
        // cancelar: nada de chocalho
        QTRY_VERIFY(rig.item("projectMenuButton"));
        QVERIFY(rig.click("projectMenuButton"));
        QTRY_VERIFY(rig.item("menuDelete"));
        QVERIFY(rig.click("menuDelete"));
        QTest::qWait(30);
        QVERIFY(rig.click("dialogCancel"));
        QVERIFY(QFile::exists(path));
        QVERIFY(!heard.contains(QStringLiteral("chocalho")));
        QVERIFY(heard.contains(QStringLiteral("rascunho"))); // os botões riscam
        // confirmar: só depois de o projeto sair
        QTest::qWait(250);
        QVERIFY(rig.click("projectMenuButton"));
        QTRY_VERIFY(rig.item("menuDelete"));
        QVERIFY(rig.click("menuDelete"));
        QTest::qWait(30);
        QCOMPARE(heard.count(QStringLiteral("chocalho")), 0);
        QVERIFY(rig.click("dialogConfirm"));
        QVERIFY(!QFile::exists(path));
        QCOMPARE(heard.count(QStringLiteral("chocalho")), 1);
        QCOMPARE(heard.last(), QStringLiteral("chocalho"));
        disconnect(sounds, nullptr, this, nullptr);
    }

    // Tirar um som da biblioteca apaga o arquivo: a pergunta vem antes, e o chocalho, só se ele se foi mesmo.
    void aSoundAsksBeforeItsFileGoes()
    {
        Rig rig;
        QVERIFY(rig.window);
        rig.item("editorView")->setProperty("audioOpen", true);
        QTRY_VERIFY(rig.item("soundLibraryPanel"));
        QVERIFY(rig.click("soundCategory_foley")); // os filtros da biblioteca
        QTRY_COMPARE(rig.sounds.category(), QStringLiteral("foley"));
        QVERIFY(rig.click("soundCategory_all"));
        QTRY_COMPARE(rig.sounds.category(), QString());
        QStringList heard;
        auto* effects = singleton<AtelierSounds>(rig, "Sounds");
        connect(effects, &AtelierSounds::played, this, [&heard](const QString& name) { heard << name; });
        const int total = rig.sounds.total();
        QVERIFY(total > 1);
        const QModelIndex first = rig.sounds.index(0);
        const QString id = first.data(AudioLibrary::IdRole).toString(), name = first.data(AudioLibrary::NameRole).toString();
        const auto ask = [&] {
            QMetaObject::invokeMethod(rig.item("soundLibraryPanel"), "removeSound", Q_ARG(QString, id), Q_ARG(QString, name));
            QTRY_VERIFY(rig.item("confirmNo"));
            QCOMPARE(rig.sounds.total(), total); // por enquanto, só a pergunta
        };
        ask();
        QTest::qWait(250);
        QVERIFY(rig.click("confirmNo"));
        QTRY_VERIFY(!rig.item("confirmNo"));
        QCOMPARE(rig.sounds.total(), total);
        QCOMPARE(heard.count(QStringLiteral("chocalho")), 0);
        ask();
        QTest::qWait(250);
        QVERIFY(rig.click("confirmYes"));
        QTRY_COMPARE(rig.sounds.total(), total - 1);
        QCOMPARE(heard.count(QStringLiteral("chocalho")), 1);
        rig.sounds.restoreBuiltins();
        disconnect(effects, nullptr, this, nullptr);
    }

    // Acrescentar um efeito é pôr os arquivos e uma linha na tabela: os dois de hoje têm todas as variações no pacote.
    void everyEffectHasItsFiles()
    {
        AtelierSounds sounds(nullptr);
        QCOMPARE(AtelierSounds::effectNames(), (QStringList{QStringLiteral("rascunho"), QStringLiteral("chocalho")}));
        QSignalSpy played(&sounds, &AtelierSounds::played);
        for (int i = 0; i < 9; ++i)
            sounds.play(QStringLiteral("rascunho"));
        sounds.play(QStringLiteral("chocalho"));
        sounds.play(QStringLiteral("papel-virado")); // ainda não existe: não toca nem reclama
        QCOMPARE(played.size(), 10);
        QVERIFY(FakeOutput::all.size() >= 1);
        float loud = 0;
        for (FakeOutput* o : std::as_const(FakeOutput::all))
            loud = std::max(loud, o->pull(300'000));
        QVERIFY(loud > 0.01f && loud < 0.9f);
    }

    // ================================================================== acessibilidade: visão
    void theWholeInterfaceGrowsAndStillAnswersInTheRightPlace()
    {
        Rig rig(false, QSize(1500, 1000));
        auto* access = singleton<AccessService>(rig, "Access");
        for (const double scale : {1.0, 1.15, 1.3, 1.5}) {
            access->setUiScale(scale);
            QTest::qWait(120);
            QCOMPARE(access->scale(), scale);
            QCOMPARE(rig.item("room")->scale(), scale);
            QQuickItem* save = rig.item("saveButton");
            QVERIFY(std::abs(save->mapRectToScene(QRectF(0, 0, save->width(), save->height())).width() - save->width() * scale) < 0.01);
            const int frames = rig.editor.frameCount();
            QVERIFY(tap(rig, "addFrameButton"));
            QCOMPARE(rig.editor.frameCount(), frames + 1);
            // desenhar: o traço cai onde o ponteiro está
            QQuickItem* canvas = rig.item("stageCanvas");
            const QPoint at = Rig::center(canvas);
            const auto strokes = singleton<SceneReader>(rig, "Reader")->strokes();
            QTest::mousePress(rig.window, Qt::LeftButton, Qt::NoModifier, at);
            QTest::mouseMove(rig.window, at + QPoint(30, 0));
            QTest::mouseRelease(rig.window, Qt::LeftButton, Qt::NoModifier, at + QPoint(30, 0));
            QCOMPARE(singleton<SceneReader>(rig, "Reader")->strokes(), strokes + 1);
            const CelPtr cel = rig.editor.document()->cel(rig.editor.document()->currentFrameId(), rig.editor.document()->currentLayerId());
            const QPointF middle(rig.editor.canvasWidth() / 2.0, rig.editor.canvasHeight() / 2.0);
            const QPointF drawn = QRectF(cel->bounds()).center();
            QVERIFY2(QLineF(middle, drawn).length() < rig.editor.canvasWidth() * 0.1, qPrintable(QStringLiteral("%1: %2 %3").arg(scale).arg(drawn.x()).arg(drawn.y())));
        }
        // numa janela pequena a ampliação vai só até onde as telas cabem
        rig.window->resize(400, 640);
        QTest::qWait(150);
        QVERIFY(access->scale() < 1.5 && access->scale() >= 1.0);
        QVERIFY(rig.item("room")->width() >= 329);
    }

    void textsGrowAndThePiecesFollow()
    {
        Rig rig;
        auto* access = singleton<AccessService>(rig, "Access");
        openSettings(rig, "acesso", "visao");
        const auto size = [&rig] { return rig.item("settingsHeading")->property("font").value<QFont>().pixelSize(); };
        const int before = size();
        QVERIFY(tap(rig, "textScale140"));
        QCOMPARE(access->textScale(), 1.4);
        QCOMPARE(size(), qRound(before * 1.4));
        QVERIFY(tap(rig, "textScale100"));
        QCOMPARE(size(), before);
    }

    void biggerControlsHaveBiggerTargets()
    {
        Rig rig;
        auto* access = singleton<AccessService>(rig, "Access");
        QQuickItem* save = rig.item("saveButton");
        const double side = save->width();
        const auto pressAt = [&rig](QQuickItem* i, double outside) { // um toque um pouco fora da borda
            QTest::mouseClick(rig.window, Qt::LeftButton, Qt::NoModifier, i->mapToScene(QPointF(i->width() / 2, i->height() + outside)).toPoint());
            QTest::qWait(10);
        };
        const bool grid = rig.editor.gridVisible();
        pressAt(rig.item("gridButton"), 6);
        QCOMPARE(rig.editor.gridVisible(), grid);
        access->setBigTargets(true);
        QTest::qWait(60);
        QVERIFY(rig.item("saveButton")->width() >= side * 1.19);
        pressAt(rig.item("gridButton"), 6);
        QCOMPARE(rig.editor.gridVisible(), !grid);
        // os alvos do editor têm, então, pelo menos 41 px (44 na barra de cima)
        for (const char* name : {"brushButton", "eraserButton", "addFrameButton", "saveButton", "undoButton"}) {
            QQuickItem* i = rig.item(name);
            QVERIFY2(i && i->width() + 2 * access->touchMargin() >= 44, name);
        }
    }

    void iconsCanShowTheirNames()
    {
        Rig rig;
        singleton<AccessService>(rig, "Access")->setIconLabels(true);
        QTest::qWait(80);
        for (const char* name : {"saveButton", "brushButton", "eraserButton", "playButton", "deleteFrameButton", "addLayerButton"}) {
            QQuickItem* b = rig.item(name);
            QVERIFY2(b, name);
            QList<QQuickItem*> all;
            rig.items(b, &all);
            const bool written = std::any_of(all.cbegin(), all.cend(), [](QQuickItem* i) {
                return i->isVisible() && i->inherits("QQuickText") && i->property("text").toString().size() > 2;
            });
            QVERIFY2(written, name);
        }
    }

    // WCAG 2.1: 4,5:1 para textos (AA); nos temas de alto contraste, 7:1 (AAA).
    void everyThemeIsReadable_data()
    {
        QTest::addColumn<QString>("look");
        QTest::addColumn<double>("least");
        QTest::newRow("papel") << QStringLiteral("papel") << 4.5;
        QTest::newRow("claro") << QStringLiteral("claro") << 4.5;
        QTest::newRow("contraste") << QStringLiteral("contraste") << 7.0;
        QTest::newRow("noite") << QStringLiteral("noite") << 7.0;
    }
    void everyThemeIsReadable()
    {
        QFETCH(QString, look);
        QFETCH(double, least);
        const std::tuple<const char*, Theme::Color, Theme::Color> pairs[] = {
            {"texto na folha", Theme::Ink, Theme::Cream}, {"texto no painel", Theme::Ink, Theme::Panel}, {"texto no botão", Theme::Ink, Theme::Paper},
            {"texto no caderno", Theme::Ink, Theme::Page}, {"texto no botão ligado", Theme::Ink, Theme::BlueSoft}, {"secundário na folha", Theme::InkSoft, Theme::Cream},
            {"secundário no cartão", Theme::InkSoft, Theme::Paper}, {"secundário no painel", Theme::InkSoft, Theme::Panel}, {"azul no azul-claro", Theme::BlueDark, Theme::BlueSoft},
            {"erro no papel", Theme::Danger, Theme::Paper}, {"texto no Teatro", Theme::TextOnOrange, Theme::OrangePaper}, {"verde no papel", Theme::IconGreen, Theme::Paper}};
        QStringList low;
        for (const auto& [what, ink, paper] : pairs) {
            const double c = contrast(Theme::colorIn(look, ink), Theme::colorIn(look, paper));
            // ícones e estados (não texto corrido) pedem 3:1
            const double need = ink == Theme::IconGreen ? 3.0 : (ink == Theme::Danger && least > 6) ? 4.5 : least;
            if (c < need)
                low << QStringLiteral("%1: %2 (precisa de %3)").arg(QString::fromUtf8(what)).arg(c, 0, 'f', 2).arg(need);
        }
        const double action = contrast(Qt::white, Theme::colorIn(look, Theme::Action));
        if (action < 4.5)
            low << QStringLiteral("branco na ação principal: %1").arg(action, 0, 'f', 2);
        QVERIFY2(low.isEmpty(), qPrintable(look + QStringLiteral(": ") + low.join(QStringLiteral("; "))));
    }

    // ================================================================== acessibilidade: mobilidade
    void theTimelineResizesWithoutDragging()
    {
        Rig rig(false, QSize(1280, 900));
        auto* access = singleton<AccessService>(rig, "Access");
        QVERIFY(!rig.item("timelineTaller"));
        access->setStepButtons(true);
        QTest::qWait(40);
        const int before = rig.stage.timelineHeight();
        QVERIFY(rig.click("timelineTaller"));
        QTRY_VERIFY(rig.stage.timelineHeight() > before);
        QVERIFY(rig.click("timelineShorter"));
        QTRY_COMPARE(rig.stage.timelineHeight(), before);
        QTest::keyClick(rig.window, Qt::Key_Up, Qt::ControlModifier); // e pelo teclado
        QTRY_VERIFY(rig.stage.timelineHeight() > before);
        for (int i = 0; i < 12 && !rig.stage.isTimelineCollapsed(); ++i)
            QTest::keyClick(rig.window, Qt::Key_Down, Qt::ControlModifier);
        QVERIFY(rig.stage.isTimelineCollapsed());
        QTest::keyClick(rig.window, Qt::Key_Up, Qt::ControlModifier);
        QVERIFY(!rig.stage.isTimelineCollapsed());
    }

    void windowsMoveAndResizeWithoutDragging()
    {
        Rig rig(false, QSize(1400, 900));
        singleton<AccessService>(rig, "Access")->setStepButtons(true);
        QVERIFY(rig.click("presetButton"));
        QTRY_VERIFY(rig.item("pinceisCorner"));
        QTest::qWait(300);
        QQuickItem* panel = rig.item("brushLibraryPanel");
        QSet<QPair<int, int>> places;
        for (int i = 0; i < 4; ++i) {
            QVERIFY(rig.click("pinceisCorner"));
            QTest::qWait(20);
            places.insert({qRound(panel->x()), qRound(panel->y())});
        }
        QCOMPARE(places.size(), 4); // os quatro cantos da mesa
        QTest::qWait(20);
        const QSizeF before = panel->size();
        QVERIFY(rig.click("pinceisSmaller"));
        QTRY_VERIFY(panel->width() < before.width());
        QVERIFY(rig.click("pinceisBigger"));
        QTRY_COMPARE(panel->size(), before);
    }

    void theAssistBarDoesWhatItSays()
    {
        Rig rig(false, QSize(1280, 800));
        auto* access = singleton<AccessService>(rig, "Access");
        QVERIFY(!rig.item("assistBar"));
        QQuickItem* stage = rig.item("stageView");
        const double wide = stage->width();
        access->setAssistBar(true);
        QTest::qWait(60);
        QVERIFY(rig.item("assistBar"));
        QVERIFY(stage->width() < wide); // tem o lugar dela: não cobre o desenho
        QVERIFY(!rig.item("assistBar")->mapRectToScene(QRectF(QPointF(0, 0), rig.item("assistBar")->size())).intersects(stage->mapRectToScene(QRectF(QPointF(0, 0), stage->size()))));
        const int frames = rig.editor.frameCount();
        QVERIFY(rig.click("assist_add"));
        QCOMPARE(rig.editor.frameCount(), frames + 1);
        const int at = rig.editor.currentIndex();
        QVERIFY(rig.click("assist_previous"));
        QCOMPARE(rig.editor.currentIndex(), at - 1);
        QVERIFY(rig.click("assist_next"));
        QCOMPARE(rig.editor.currentIndex(), at);
        QVERIFY(rig.click("assist_undo"));
        QCOMPARE(rig.editor.frameCount(), frames);
        QVERIFY(rig.click("assist_swap"));
        QCOMPARE(rig.stage.tool(), QStringLiteral("eraser"));
        QVERIFY(rig.click("assist_describe"));
        QTRY_VERIFY(rig.item("spokenNote"));
        for (const char* side : {"esquerda", "embaixo", "direita"}) {
            access->setAssistSide(QString::fromLatin1(side));
            QTest::qWait(60);
            QQuickItem* bar = rig.item("assistBar");
            QVERIFY2(QRectF(0, 0, 1280, 800).contains(bar->mapRectToScene(QRectF(QPointF(0, 0), bar->size()))), side);
            QVERIFY2(!bar->mapRectToScene(QRectF(QPointF(0, 0), bar->size())).intersects(stage->mapRectToScene(QRectF(QPointF(0, 0), stage->size()))), side);
        }
    }

    void aShakyHandDoesNotPressTwice()
    {
        Rig rig;
        singleton<AccessService>(rig, "Access")->setRepeatGuard(600);
        const int frames = rig.editor.frameCount();
        for (int i = 0; i < 4; ++i)
            QVERIFY(rig.click("addFrameButton"));
        QCOMPARE(rig.editor.frameCount(), frames + 1);
        QTest::qWait(650);
        QVERIFY(rig.click("addFrameButton"));
        QCOMPARE(rig.editor.frameCount(), frames + 2);
    }

    void deletingAsksFirstWhenThePersonWants()
    {
        Rig rig;
        auto* access = singleton<AccessService>(rig, "Access");
        const int frames = rig.editor.frameCount();
        QVERIFY(rig.click("deleteFrameButton")); // de fábrica, na hora (desfazer traz de volta)
        QCOMPARE(rig.editor.frameCount(), frames - 1);
        access->setConfirmDeletes(true);
        QVERIFY(rig.click("deleteFrameButton"));
        QTRY_VERIFY(rig.item("confirmCard"));
        QCOMPARE(rig.editor.frameCount(), frames - 1);
        QTest::qWait(250);
        QVERIFY(rig.click("confirmNo"));
        QTRY_VERIFY(!rig.item("confirmCard"));
        QCOMPARE(rig.editor.frameCount(), frames - 1);
        QTest::keyClick(rig.window, Qt::Key_Delete); // e pelo teclado
        QTRY_VERIFY(rig.item("confirmCard"));
        QTest::qWait(250);
        QTest::keyClick(rig.window, Qt::Key_Escape);
        QTRY_VERIFY(!rig.item("confirmCard"));
        QCOMPARE(rig.editor.frameCount(), frames - 1);
        const int layers = rig.editor.layerCount();
        QVERIFY(rig.click("deleteLayerButton"));
        QTRY_VERIFY(rig.item("confirmCard"));
        QTest::qWait(250);
        QVERIFY(rig.click("confirmYes"));
        QCOMPARE(rig.editor.layerCount(), layers - 1);
    }

    // ================================================================== teclado
    void theKeyboardReachesEverything()
    {
        Rig rig;
        auto* guide = singleton<FocusGuide>(rig, "Guide");
        QVERIFY(!guide->navigating());
        QVERIFY(!rig.item("focusRing"));
        // Tab: um depois do outro, sem repetir, até voltar ao começo
        const QList<QQuickItem*> stops = FocusGuide::stops(FocusGuide::scopeOf(rig.window));
        QVERIFY2(stops.size() > 50, qPrintable(QString::number(stops.size())));
        QStringList nameless;
        for (QQuickItem* s : stops)
            if (spoken(s).trimmed().isEmpty())
                nameless << QStringLiteral("%1 (%2)").arg(s->objectName(), QString::fromLatin1(s->metaObject()->className()));
        QVERIFY2(nameless.isEmpty(), qPrintable(nameless.join(QStringLiteral(", "))));
        QTest::keyClick(rig.window, Qt::Key_Tab);
        QVERIFY(guide->navigating());
        QTRY_VERIFY(rig.item("focusRing"));
        QQuickItem* first = rig.window->activeFocusItem();
        QCOMPARE(first, stops.first());
        for (int i = 1; i < stops.size(); ++i) {
            QTest::keyClick(rig.window, Qt::Key_Tab);
            QCOMPARE(rig.window->activeFocusItem(), stops[i]);
        }
        QTest::keyClick(rig.window, Qt::Key_Tab);
        QCOMPARE(rig.window->activeFocusItem(), first);
        QTest::keyClick(rig.window, Qt::Key_Tab, Qt::ShiftModifier);
        QCOMPARE(rig.window->activeFocusItem(), stops.last());
        // F6: as regiões da tela
        QStringList regions;
        for (int i = 0; i < 6; ++i) {
            QTest::keyClick(rig.window, Qt::Key_F6);
            regions << guide->focusRegion();
        }
        for (const char* r : {"topbar", "tools", "brushes", "stage", "layers", "timeline"})
            QVERIFY2(regions.contains(QString::fromLatin1(r)), qPrintable(regions.join(u' ')));
        // um clique devolve as teclas ao editor
        QTest::mouseClick(rig.window, Qt::LeftButton, Qt::NoModifier, QPoint(600, 30));
        QVERIFY(!guide->navigating());
        QTest::keyClick(rig.window, Qt::Key_Space);
        QVERIFY(rig.editor.isPlaying());
        QTest::keyClick(rig.window, Qt::Key_Space);
    }

    // Trazer à vista o que está em foco não pode esconder o resto: a lista de camadas cresce de baixo para cima.
    void theFocusNeverScrollsAListAway()
    {
        Rig rig;
        QVERIFY(rig.window);
        auto* guide = rig.engine.singletonInstance<FocusGuide*>(qmlTypeId("PaperCraft", 1, 0, "Guide"));
        QQuickItem* list = rig.item("layerList");
        QVERIFY(list);
        const auto seen = [&] {
            int n = 0;
            for (QQuickItem* i : list->property("contentItem").value<QQuickItem*>()->childItems())
                if (i->isVisible() && i->height() > 20 && QRectF(0, 0, list->width(), list->height()).contains(i->mapRectToItem(list, QRectF(0, 0, i->width(), i->height())).center()))
                    ++n;
            return n;
        };
        const auto walk = [&] { // de parada em parada, com o Tab: a que está em foco está à vista
            QTest::keyClick(rig.window, Qt::Key_Tab);
            const QList<QQuickItem*> stops = FocusGuide::stops(list);
            QVERIFY(!stops.isEmpty());
            guide->focusOn(stops.constFirst());
            for (int i = 0; i < 60; ++i) {
                QTest::qWait(10); // (a lista cria e desfaz as linhas conforme rola)
                const QQuickItem* now = rig.window->activeFocusItem();
                if (!now || !list->isAncestorOf(now))
                    break;
                const QPointF at = now->mapToItem(list, QPointF(now->width() / 2, now->height() / 2));
                QVERIFY2(QRectF(0, 0, list->width(), list->height()).contains(at), qPrintable(QStringLiteral("%1, y %2 de %3").arg(now->objectName()).arg(at.y()).arg(list->height())));
                QTest::keyClick(rig.window, Qt::Key_Tab);
            }
        };
        const int before = seen();
        QVERIFY2(before >= 3, qPrintable(QString::number(before)));
        walk();
        QCOMPARE(seen(), before);
        for (int i = 0; i < 12; ++i) // e uma lista que já não cabe inteira
            rig.editor.addLayer();
        QTest::qWait(150);
        walk();
        QVERIFY2(seen() >= 2, qPrintable(QString::number(seen())));
    }

    void theKeyboardPressesAndAdjusts()
    {
        Rig rig;
        auto* guide = singleton<FocusGuide>(rig, "Guide");
        guide->move(1); // o anel à mostra
        guide->focusOn(rig.item("addFrameButton"));
        const int frames = rig.editor.frameCount();
        QTest::keyClick(rig.window, Qt::Key_Space); // aperta o botão em foco, em vez de tocar a animação
        QCOMPARE(rig.editor.frameCount(), frames + 1);
        QVERIFY(!rig.editor.isPlaying());
        QTest::keyClick(rig.window, Qt::Key_Return);
        QCOMPARE(rig.editor.frameCount(), frames + 2);
        // num controle deslizante, as setas mudam o valor; na linha do tempo, o quadro
        QQuickItem* slider = rig.item("brushSizeSlider");
        QVERIFY(slider);
        guide->focusOn(slider);
        const QString before = spoken(slider);
        QTest::keyClick(rig.window, Qt::Key_Right);
        QVERIFY(spoken(slider) != before);
        QTest::keyClick(rig.window, Qt::Key_Left);
        QCOMPARE(spoken(slider), before);
        guide->focusOn(rig.item("timelineRuler"));
        const int at = rig.editor.currentIndex();
        QTest::keyClick(rig.window, Qt::Key_Left);
        QCOMPARE(rig.editor.currentIndex(), at - 1);
        QTest::keyClick(rig.window, Qt::Key_Right);
        QCOMPARE(rig.editor.currentIndex(), at);
        // camadas com Alt + setas
        const int layer = rig.editor.currentLayerIndex();
        QTest::keyClick(rig.window, Qt::Key_Down, Qt::AltModifier);
        QCOMPARE(rig.editor.currentLayerIndex(), layer - 1);
        QTest::keyClick(rig.window, Qt::Key_Up, Qt::AltModifier);
        QCOMPARE(rig.editor.currentLayerIndex(), layer);
    }

    // Com um diálogo aberto, o teclado e o leitor de tela ficam dentro dele.
    void aDialogKeepsTheKeyboardInside()
    {
        Rig rig(false, QSize(1180, 720), true);
        QVERIFY(rig.click("theaterSettingsButton"));
        QTRY_VERIFY(rig.item("settingsPiece"));
        QTest::qWait(200);
        QQuickItem* piece = rig.item("settingsPiece");
        for (int i = 0; i < 40; ++i) {
            QTest::keyClick(rig.window, Qt::Key_Tab);
            QVERIFY2(piece->isAncestorOf(rig.window->activeFocusItem()), qPrintable(rig.window->activeFocusItem()->objectName()));
        }
        QVERIFY(!rig.item("createNewButton")->isEnabled()); // o que está atrás não atende nem o leitor
        QTest::keyClick(rig.window, Qt::Key_Escape);
        QTRY_VERIFY(!rig.item("settingsPiece"));
        QVERIFY(rig.item("createNewButton")->isEnabled());
    }

    // O que o teste com o Orca mostrou (dez/2026): sem estes cuidados, abrir um diálogo ou mudar de folha deixava o foco no que já
    // não estava à vista, e o leitor de tela ficava calado até o próximo Tab.
    void theFocusGoesWhereThingsHappen()
    {
        Rig rig(false, QSize(1180, 720), true);
        QVERIFY(rig.window);
        const auto focus = [&rig] { return rig.window->activeFocusItem() ? rig.window->activeFocusItem()->objectName() : QString(); };
        const auto key = [&rig](Qt::Key k, Qt::KeyboardModifiers m = Qt::NoModifier) { QTest::keyClick(rig.window, k, m); };
        key(Qt::Key_Tab);
        key(Qt::Key_Tab);
        QCOMPARE(focus(), QStringLiteral("createNewButton"));
        key(Qt::Key_Return); // Criar Novo: o foco entra e começa nos formatos
        QTRY_COMPARE(focus(), QStringLiteral("format_wide"));
        key(Qt::Key_Space); // escolheu: a segunda folha começa no nome
        QTRY_VERIFY2(rig.item("newProjectName")->isAncestorOf(rig.window->activeFocusItem()) || focus() == QLatin1String("newProjectName"), qPrintable(focus()));
        key(Qt::Key_Escape); // desistiu: de volta a quem abriu
        QTRY_VERIFY(!rig.item("newProjectName"));
        QTRY_COMPARE(focus(), QStringLiteral("createNewButton"));
        // as Configurações abrem na aba de agora; cada folha do Tutorial começa no que se faz primeiro nela
        key(Qt::Key_Tab);
        QCOMPARE(focus(), QStringLiteral("theaterSettingsButton"));
        key(Qt::Key_Return);
        QTRY_COMPARE(focus(), QStringLiteral("settingsTab_idioma"));
        for (int i = 0; i < 4; ++i)
            key(Qt::Key_Tab);
        QCOMPARE(focus(), QStringLiteral("settingsTab_tutorial"));
        key(Qt::Key_Return);
        QTRY_VERIFY(rig.item("tutorialModule_passos"));
        key(Qt::Key_Tab);
        key(Qt::Key_Tab);
        QCOMPARE(focus(), QStringLiteral("tutorialModule_passos"));
        key(Qt::Key_Return);
        QTRY_COMPARE(focus(), QStringLiteral("chapter_conhecendo"));
        QTRY_VERIFY2(Announcer::instance()->last().contains(QStringLiteral("Primeiros passos")), qPrintable(Announcer::instance()->last()));
        key(Qt::Key_Return);
        QTRY_COMPARE(focus(), QStringLiteral("tutorialNext"));
        QTest::qWait(400);
        QVERIFY2(Announcer::instance()->last().size() > 60, qPrintable(Announcer::instance()->last())); // o texto da folha
        key(Qt::Key_Escape);
        QTRY_VERIFY(!rig.item("settingsPiece"));
        QTRY_COMPARE(focus(), QStringLiteral("theaterSettingsButton"));
    }

    // No editor, quem abre uma janela pelo teclado entra nela; Esc fecha uma coisa por vez e devolve o foco ao botão.
    void theKeyboardEntersWindowsAndComesBack()
    {
        Rig rig;
        QVERIFY(rig.window);
        const auto focus = [&rig] { return rig.window->activeFocusItem() ? rig.window->activeFocusItem()->objectName() : QString(); };
        QQuickItem* view = rig.item("editorView");
        auto* guide = rig.engine.singletonInstance<FocusGuide*>(qmlTypeId("PaperCraft", 1, 0, "Guide"));
        const auto open = [&](const char* button, const char* flag) {
            QTest::keyClick(rig.window, Qt::Key_Tab); // a partir daqui, é o teclado que manda
            QVERIFY2(rig.item(button), button);
            guide->focusOn(rig.item(button));
            QTest::qWait(150);
            QTest::keyClick(rig.window, Qt::Key_Space);
            QTRY_VERIFY2(view->property(flag).toBool(), flag);
        };
        const auto insideOf = [&](const char* panel) { return rig.item(panel) && rig.window->activeFocusItem() && rig.item(panel)->isAncestorOf(rig.window->activeFocusItem()); };
        for (const auto& [button, flag, panel] : {std::tuple{"presetButton", "brushLibraryOpen", "brushLibraryPanel"}, std::tuple{"filtersButton", "filtersOpen", "filterPanel"},
                                                  std::tuple{"exportButton", "exportOpen", "exportPanel"}, std::tuple{"settingsButton", "settingsOpen", "settingsPanel"}}) {
            open(button, flag);
            if (QTest::currentTestFailed())
                return;
            QTRY_VERIFY2(insideOf(panel), qPrintable(QStringLiteral("%1: %2").arg(QLatin1String(panel), focus())));
            QTest::keyClick(rig.window, Qt::Key_Escape);
            QTRY_VERIFY2(!view->property(flag).toBool(), flag);
            QTRY_VERIFY2(focus() == QLatin1String(button), qPrintable(QStringLiteral("%1: %2").arg(QLatin1String(button), focus())));
        }
        // um bilhete (F2) esquecido na tela não rouba o Esc da janela aberta depois
        QTest::keyClick(rig.window, Qt::Key_F2);
        QTRY_VERIFY(rig.item("spokenNote"));
        open("presetButton", "brushLibraryOpen");
        QTRY_VERIFY(!rig.item("spokenNote"));
        QTRY_VERIFY(insideOf("brushLibraryPanel"));
        QTest::keyClick(rig.window, Qt::Key_Escape);
        QTRY_VERIFY(!view->property("brushLibraryOpen").toBool());
        QTRY_VERIFY2(focus() == QLatin1String("presetButton"), qPrintable(focus()));
        // duas janelas abertas: uma por vez
        view->setProperty("colorPanelOpen", true);
        view->setProperty("brushLibraryOpen", true);
        QTest::qWait(200);
        QTest::keyClick(rig.window, Qt::Key_Escape);
        QCOMPARE(int(view->property("colorPanelOpen").toBool()) + int(view->property("brushLibraryOpen").toBool()), 1);
        QTest::keyClick(rig.window, Qt::Key_Escape);
        QCOMPARE(int(view->property("colorPanelOpen").toBool()) + int(view->property("brushLibraryOpen").toBool()), 0);
    }

    // Quem usa o mouse ou o dedo não vê o foco andar sozinho, e "voltar" do Android fecha o que o Teatro abriu.
    void pointerUsersAreLeftAlone()
    {
        Rig rig(false, QSize(1180, 720), true);
        QVERIFY(rig.window);
        QVERIFY(rig.click("createNewButton"));
        QTRY_VERIFY(rig.item("format_wide"));
        QTest::qWait(400);
        auto* guide = rig.engine.singletonInstance<FocusGuide*>(qmlTypeId("PaperCraft", 1, 0, "Guide"));
        QVERIFY(!guide->navigating());
        QTest::keyClick(rig.window, Qt::Key_Back);
        QTRY_VERIFY(!rig.item("format_wide"));
    }

    // A pergunta antes de excluir é dita, e o que aconteceu também; sair do editor não despeja avisos dele.
    void theTheaterSpeaksItsQuestions()
    {
        Rig rig;
        QVERIFY(rig.window);
        rig.timeline.addFrame();
        rig.timeline.addFrame();
        QTest::qWait(400);
        rig.shell.showTheater();
        QTest::qWait(500);
        QVERIFY2(!Announcer::instance()->last().contains(QStringLiteral("Pausado")), qPrintable(Announcer::instance()->last()));
        rig.library.createProject({{QStringLiteral("nome"), QStringLiteral("Barco")}});
        QTRY_VERIFY(rig.item("projectMenuButton"));
        QVERIFY(rig.click("projectMenuButton"));
        QTRY_VERIFY(rig.item("menuDelete"));
        QVERIFY(rig.click("menuDelete"));
        QTRY_VERIFY2(Announcer::instance()->last().contains(QStringLiteral("Excluir \"Barco\"?")) && Announcer::instance()->last().contains(QStringLiteral("lixeira")),
                     qPrintable(Announcer::instance()->last()));
        QVERIFY(rig.click("dialogConfirm"));
        QTRY_VERIFY2(Announcer::instance()->last().contains(QStringLiteral("enviado para a lixeira")), qPrintable(Announcer::instance()->last()));
    }

    // ================================================================== leitor de tela
    // Em cada tela, tudo o que se aperta tem nome, papel e uma ação que funciona sem o mouse.
    void everyControlTellsItsName_data()
    {
        QTest::addColumn<bool>("theater");
        QTest::addColumn<QString>("open");
        QTest::newRow("teatro") << true << QString();
        QTest::newRow("criar novo") << true << QStringLiteral("screens.item.theater.newOpen = true");
        QTest::newRow("configurações: idioma") << true << QStringLiteral("settingsSheet.show('idioma')");
        QTest::newRow("configurações: áudio") << true << QStringLiteral("settingsSheet.show('audio')");
        for (const char* s : {"visao", "leitores", "mobilidade", "movimento", "apoio"})
            QTest::newRow(qPrintable(QStringLiteral("acessibilidade: %1").arg(QLatin1String(s)))) << true << QStringLiteral("settingsSheet.show('acesso', ''); settingsSheet.show('acesso', '%1')").arg(QLatin1String(s));
        QTest::newRow("tutorial: capa") << true << QStringLiteral("settingsSheet.show('tutorial')");
        QTest::newRow("tutorial: capítulo") << true << QStringLiteral("settingsSheet.show('tutorial'); settingsSheet.show('tutorial', 'onion')");
        QTest::newRow("editor") << false << QString();
        for (const char* p : {"brushLibraryOpen", "colorPanelOpen", "filtersOpen", "exportOpen", "audioOpen", "inputOpen", "addOpen", "settingsOpen"})
            QTest::newRow(p) << false << QStringLiteral("screens.item.editorScreen.%1 = true").arg(QLatin1String(p));
        QTest::newRow("tela cheia") << false << QStringLiteral("stage.setFullscreen(true)");
        QTest::newRow("texto") << false << QStringLiteral("stage.selectTool('text')");
    }
    void everyControlTellsItsName()
    {
        QFETCH(bool, theater);
        QFETCH(QString, open);
        Rig rig(false, QSize(1180, 720), theater);
        if (theater)
            rig.library.createProject({{QStringLiteral("nome"), QStringLiteral("Um projeto")}});
        if (!open.isEmpty())
            js(rig, open);
        QTest::qWait(350);
        QStringList problems;
        int count = 0;
        for (QQuickItem* i : FocusGuide::stops(FocusGuide::scopeOf(rig.window))) {
            QAccessibleInterface* a = QAccessible::queryAccessibleInterface(i);
            const QString id = i->objectName().isEmpty() ? QString::fromLatin1(i->metaObject()->className()) : i->objectName();
            ++count;
            if (a->text(QAccessible::Name).trimmed().isEmpty())
                problems << id + QStringLiteral(": sem nome");
            QAccessibleActionInterface* actions = a->actionInterface();
            const QAccessible::Role role = a->role();
            const QStringList can = actions ? actions->actionNames() : QStringList();
            const bool pressable = can.contains(QAccessibleActionInterface::pressAction()) || can.contains(QAccessibleActionInterface::toggleAction());
            if (role == QAccessible::Slider || role == QAccessible::SpinBox) {
                if (!can.contains(QAccessibleActionInterface::increaseAction()) || !can.contains(QAccessibleActionInterface::decreaseAction()))
                    problems << id + QStringLiteral(": não aumenta nem diminui");
            } else if (role != QAccessible::EditableText && !pressable) {
                problems << id + QStringLiteral(": não aperta");
            }
            if (role == QAccessible::CheckBox || role == QAccessible::RadioButton || role == QAccessible::PageTab)
                if (!a->state().checkable)
                    problems << id + QStringLiteral(": não diz se está ligado");
        }
        QVERIFY2(count > 3, qPrintable(QString::number(count)));
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join(QStringLiteral("; "))));
    }

    void whatHappensIsAnnounced()
    {
        Rig rig;
        Announcer* a = Announcer::instance();
        const auto heard = [a](const QString& part) {
            return QTest::qWaitFor([&] { return a->last().contains(part); }, 1500);
        };
        QTest::qWait(300);
        QVERIFY(rig.click("eraserButton"));
        QVERIFY2(heard(QStringLiteral("Borracha")), qPrintable(a->last()));
        rig.editor.selectFrame(1);
        QVERIFY2(heard(QStringLiteral("Quadro 2 de 3")), qPrintable(a->last()));
        QVERIFY(rig.click("addFrameButton"));
        QVERIFY2(heard(QStringLiteral("4 quadros")), qPrintable(a->last()));
        rig.editor.selectLayer(rig.editor.document()->layerAt(1).id);
        QVERIFY2(heard(QStringLiteral("Cenário")), qPrintable(a->last()));
        rig.editor.setLayerLocked(rig.editor.currentLayerId(), true);
        QVERIFY2(heard(QStringLiteral("bloqueada")), qPrintable(a->last()));
        rig.editor.setLayerLocked(rig.editor.currentLayerId(), false);
        rig.editor.undo();
        QVERIFY2(heard(QStringLiteral("Desfeito")), qPrintable(a->last()));
        QVERIFY(rig.click("presetButton"));
        QVERIFY2(heard(QStringLiteral("Pincéis: painel aberto")), qPrintable(a->last()));
        QTest::keyClick(rig.window, Qt::Key_Space);
        QVERIFY2(heard(QStringLiteral("Tocando")), qPrintable(a->last()));
        QTest::keyClick(rig.window, Qt::Key_Space);
        QVERIFY2(heard(QStringLiteral("Pausado")), qPrintable(a->last()));
    }

    // O Stage e a timeline em palavras: F2, F3 e F4.
    void theDrawingCanBeAskedInWords()
    {
        Rig rig;
        auto* reader = singleton<SceneReader>(rig, "Reader");
        QVERIFY(reader->frame().contains(QStringLiteral("Quadro 1 de 3")));
        QVERIFY(reader->frame().contains(QStringLiteral("vazia")));
        rig.brushes.setColor(QColor(0x2F, 0x6F, 0xE0));
        QQuickItem* canvas = rig.item("stageCanvas");
        const QRectF frame = canvas->mapRectToScene(QRectF(QPointF(0, 0), canvas->size()));
        const QPoint corner(int(frame.left() + frame.width() * 0.24), int(frame.top() + frame.height() * 0.3));
        QTest::mousePress(rig.window, Qt::LeftButton, Qt::NoModifier, corner);
        QTest::mouseMove(rig.window, corner + QPoint(24, 6));
        QTest::mouseRelease(rig.window, Qt::LeftButton, Qt::NoModifier, corner + QPoint(24, 6));
        const QString text = reader->frame();
        QVERIFY2(text.contains(QStringLiteral("1 traço")) && text.contains(QStringLiteral("em cima, à esquerda")) && text.contains(QStringLiteral("azul")), qPrintable(text));
        QVERIFY(spoken(canvas).contains(QStringLiteral("1 traço")));
        QTest::keyClick(rig.window, Qt::Key_F2);
        QTRY_VERIFY(rig.item("spokenNote"));
        QCOMPARE(Announcer::instance()->last(), text);
        QTest::keyClick(rig.window, Qt::Key_F3);
        QVERIFY(Announcer::instance()->last().contains(QStringLiteral("3 quadros a 12 por segundo")));
        QVERIFY(Announcer::instance()->last().contains(QStringLiteral("2, 3"))); // os vazios desta camada
        QTest::keyClick(rig.window, Qt::Key_F4);
        QVERIFY(Announcer::instance()->last().contains(QStringLiteral("Pincel")));
        QTest::keyClick(rig.window, Qt::Key_Escape);
        QTRY_VERIFY(!rig.item("spokenNote"));
        const std::pair<QColor, const char*> colors[] = {{QColor(Qt::black), "preto"}, {QColor(Qt::white), "branco"}, {QColor(Qt::red), "vermelho"}, {QColor(0x22, 0xAA, 0x33), "verde"},
                                                         {QColor(0xFF, 0xD6, 0x0A), "amarelo"}, {QColor(0x7A, 0x4A, 0x1E), "marrom"}, {QColor(0x80, 0x80, 0x80), "cinza"}, {QColor(0xFF, 0x8C, 0x1A), "laranja"}};
        for (const auto& [c, name] : colors)
            QCOMPARE(SceneReader::colorName(c), QString::fromUtf8(name));
    }

    // ================================================================== ajuda
    void theQuestionMarksExplainEachArea()
    {
        Rig rig(false, QSize(1280, 860));
        auto* tutorial = singleton<TutorialService>(rig, "Tutorial");
        for (const char* topic : {"stage", "timeline", "layers", "brushes"}) {
            QVERIFY2(rig.click((QByteArray("help_") + topic).constData()), topic);
            QCOMPARE(tutorial->helpTopic(), QString::fromLatin1(topic));
            QTRY_VERIFY(rig.item("helpCard"));
            QTRY_VERIFY(!rig.item("helpText")->property("text").toString().isEmpty());
            QTest::qWait(220);
            QVERIFY(QRectF(0, 0, 1280, 860).contains(rig.item("helpCard")->mapRectToScene(QRectF(QPointF(0, 0), rig.item("helpCard")->size()))));
            QVERIFY(rig.click("helpClose"));
            QTRY_VERIFY(!rig.item("helpCard"));
        }
        // o cartão não segura o editor: um traço com ele aberto sai (e o fecha)
        QVERIFY(rig.click("help_timeline"));
        QTRY_VERIFY(rig.item("helpCard"));
        QTest::qWait(220);
        const auto strokes = singleton<SceneReader>(rig, "Reader")->strokes();
        QQuickItem* canvas = rig.item("stageCanvas");
        const QRectF card = rig.item("helpCard")->mapRectToScene(QRectF(QPointF(0, 0), rig.item("helpCard")->size()));
        const QPoint at = canvas->mapToScene(QPointF(canvas->width() * 0.3, canvas->height() * 0.25)).toPoint();
        QVERIFY(!card.contains(at) && !card.contains(at + QPoint(20, 10))); // (o cartão deixa o desenho à vista)
        QTest::mousePress(rig.window, Qt::LeftButton, Qt::NoModifier, at);
        QTest::mouseMove(rig.window, at + QPoint(20, 10));
        QTest::mouseRelease(rig.window, Qt::LeftButton, Qt::NoModifier, at + QPoint(20, 10));
        QCOMPARE(singleton<SceneReader>(rig, "Reader")->strokes(), strokes + 1);
        QTRY_VERIFY(!rig.item("helpCard"));
        // F1 e o caminho para o capítulo
        QTest::keyClick(rig.window, Qt::Key_F1);
        QTRY_VERIFY(rig.item("helpCard"));
        QTest::qWait(220);
        QVERIFY(rig.click("helpMore"));
        QTRY_VERIFY(rig.item("tutorialText"));
        QVERIFY(rig.item("settingsPanel"));
        // desligados nas Configurações, somem
        singleton<AccessService>(rig, "Access")->setHelpButtons(false);
        QTRY_VERIFY(!rig.item("help_timeline"));
    }

    // ================================================================== tutorial
    void theTutorialKeepsItsPlace()
    {
        Rig rig(false, QSize(1180, 720), true);
        auto* tutorial = singleton<TutorialService>(rig, "Tutorial");
        openSettings(rig, "tutorial");
        QTRY_VERIFY(rig.item("tutorialModule_animacao"));
        QVERIFY(tap(rig, "tutorialModule_animacao"));
        QTRY_VERIFY(rig.item("chapter_velocidade"));
        QVERIFY(tap(rig, "chapter_velocidade"));
        QTRY_VERIFY(rig.item("tutorialText"));
        QCOMPARE(tutorial->stateOf(QStringLiteral("velocidade")), QStringLiteral("andamento"));
        const QString first = rig.item("tutorialText")->property("text").toString();
        QVERIFY(tap(rig, "tutorialNext"));
        QVERIFY(rig.item("tutorialText")->property("text").toString() != first);
        QVERIFY(tap(rig, "tutorialPrevious"));
        QCOMPARE(rig.item("tutorialText")->property("text").toString(), first);
        QVERIFY(tap(rig, "tutorialNext"));
        QCOMPARE(tutorial->partOf(QStringLiteral("velocidade")), 1);
        // sair no meio e voltar: continua dali
        QVERIFY(tap(rig, "tutorialBack"));
        QVERIFY(tap(rig, "tutorialBack"));
        QTRY_VERIFY(rig.item("tutorialResume"));
        QVERIFY(tap(rig, "tutorialResume"));
        QTRY_VERIFY(rig.item("tutorialText"));
        QVERIFY(rig.item("tutorialText")->property("text").toString() != first);
        QVERIFY(tap(rig, "tutorialNext")); // a última folha: conclui
        QCOMPARE(tutorial->stateOf(QStringLiteral("velocidade")), QStringLiteral("feito"));
        // marcar e desmarcar à mão, e repetir um concluído sem perder a marca
        tutorial->setDone(QStringLiteral("velocidade"), false);
        QCOMPARE(tutorial->stateOf(QStringLiteral("velocidade")), QString());
        tutorial->setDone(QStringLiteral("velocidade"), true);
        tutorial->visit(QStringLiteral("velocidade"), 1);
        QCOMPARE(tutorial->stateOf(QStringLiteral("velocidade")), QStringLiteral("feito"));
        tutorial->restart(QStringLiteral("velocidade"));
        QCOMPARE(tutorial->stateOf(QStringLiteral("velocidade")), QString());
        tutorial->restartAll();
        QCOMPARE(tutorial->lastId(), QString());
    }

    // O manual é coerente: ids únicos, cada capítulo com a sua cena e a sua lição, cada passo com um controle que existe no editor.
    void theBookPointsAtThingsThatExist()
    {
        Rig rig(false, QSize(1280, 860));
        QQmlComponent component(&rig.engine);
        component.setData("import QtQuick\nimport PaperCraft 1.0\nItem { property var book: TutorialBook {} property var scene: TutorialScene { width: 300; height: 150 } }",
                          QUrl::fromLocalFile(QStringLiteral(FLIPPAD_QML_DIR "/teste.qml")));
        std::unique_ptr<QObject> holder(component.create());
        QVERIFY2(holder, qPrintable(component.errorString()));
        QObject* book = holder->property("book").value<QObject*>();
        QObject* scene = holder->property("scene").value<QObject*>();
        const QVariantMap scenes = scene->property("table").value<QJSValue>().toVariant().toMap();
        const QVariantList modules = book->property("modules").value<QJSValue>().toVariant().toList();
        const QVariantList lessons = book->property("lessons").value<QJSValue>().toVariant().toList();
        const QVariantMap help = book->property("help").value<QJSValue>().toVariant().toMap();
        QCOMPARE(modules.size(), 6);
        QVERIFY(lessons.size() >= 4);
        QSet<QString> ids, lessonIds;
        for (const QVariant& l : lessons) {
            const QString id = l.toMap()[QStringLiteral("id")].toString();
            QVERIFY(!lessonIds.contains(id));
            lessonIds << id;
        }
        int chapters = 0;
        for (const QVariant& m : modules)
            for (const QVariant& c : m.toMap()[QStringLiteral("chapters")].toList()) {
                const QVariantMap chapter = c.toMap();
                const QString id = chapter[QStringLiteral("id")].toString();
                ++chapters;
                QVERIFY2(!ids.contains(id) && !lessonIds.contains(id), qPrintable(id));
                ids << id;
                QVERIFY2(scenes.contains(chapter[QStringLiteral("scene")].toString()), qPrintable(id));
                QVERIFY2(chapter[QStringLiteral("parts")].toList().size() >= 2, qPrintable(id));
                if (chapter.contains(QStringLiteral("lesson")))
                    QVERIFY2(lessonIds.contains(chapter[QStringLiteral("lesson")].toString()), qPrintable(id));
            }
        QCOMPARE(chapters, 32);
        for (const QVariant& h : help)
            QVERIFY2(ids.contains(h.toMap()[QStringLiteral("chapter")].toString()), qPrintable(h.toMap()[QStringLiteral("title")].toString()));
        // cada cena se monta e se desenha
        QQuickItem* sceneItem = qobject_cast<QQuickItem*>(scene);
        sceneItem->setParentItem(rig.window->contentItem());
        for (auto it = scenes.cbegin(); it != scenes.cend(); ++it) {
            scene->setProperty("scene", it.key());
            QTest::qWait(25);
            QVERIFY2(!spoken(sceneItem).isEmpty(), qPrintable(it.key()));
        }
        sceneItem->setParentItem(nullptr);
        // cada passo das lições encontra pelo menos um dos controles que aponta
        auto* guide = singleton<FocusGuide>(rig, "Guide");
        auto* tutorial = singleton<TutorialService>(rig, "Tutorial");
        for (const QVariant& l : lessons) {
            const QVariantMap lesson = l.toMap();
            QVERIFY(tutorial->startLesson(lesson[QStringLiteral("id")].toString(), lesson[QStringLiteral("scene")].toString()));
            QTest::qWait(100);
            const QVariantList steps = lesson[QStringLiteral("steps")].toList();
            for (int i = 0; i < steps.size(); ++i) {
                const QVariantMap step = steps[i].toMap();
                if (step[QStringLiteral("done")] == QStringLiteral("papercraft") || step[QStringLiteral("done")] == QStringLiteral("cutout"))
                    js(rig, QStringLiteral("screens.item.editorScreen.brushLibraryOpen = true"));
                if (step[QStringLiteral("done")] == QStringLiteral("moved"))
                    rig.selection.beginTransform();
                if (step[QStringLiteral("done")] == QStringLiteral("effect"))
                    js(rig, QStringLiteral("screens.item.editorScreen.filtersOpen = true"));
                const QVariantList targets = step[QStringLiteral("target")].toList();
                const auto found = [&] { return std::any_of(targets.cbegin(), targets.cend(), [&](const QVariant& t) { return !guide->whereIs(t.toString()).isEmpty(); }); };
                static_cast<void>(QTest::qWaitFor(found, 4000)); // (numa máquina ocupada a janela demora a abrir)
                QVERIFY2(found(), qPrintable(QStringLiteral("%1, passo %2").arg(lesson[QStringLiteral("id")].toString()).arg(i + 1)));
            }
            rig.selection.cancelTransform();
            js(rig, QStringLiteral("screens.item.editorScreen.brushLibraryOpen = false; screens.item.editorScreen.filtersOpen = false"));
            tutorial->leaveLesson(false);
        }
    }

    // A lição acontece num projeto de demonstração: o arquivo da pessoa não muda um byte, e ele volta aberto, no mesmo lugar.
    void aLessonNeverTouchesTheRealProject()
    {
        Rig rig;
        const QString path = rig.library.createProject({{QStringLiteral("nome"), QStringLiteral("Meu filme")}, {QStringLiteral("quadros"), 5}});
        QVERIFY(rig.editor.openProject(path));
        const QByteArray before = hashOf(path);
        QVERIFY(!before.isEmpty());
        auto* tutorial = singleton<TutorialService>(rig, "Tutorial");
        const int projects = rig.library.totalCount();
        QVERIFY(tutorial->startLesson(QStringLiteral("primeira"), QStringLiteral("vazio")));
        QVERIFY(tutorial->inDemo());
        QVERIFY(rig.editor.projectPath() != path);
        QVERIFY(!rig.editor.projectPath().startsWith(rig.library.root())); // a demonstração não aparece no Teatro
        QTRY_VERIFY(rig.item("lessonCard"));
        // fazer de tudo na demonstração, até salvar
        const QPoint at = Rig::center(rig.item("stageCanvas"));
        QTest::mousePress(rig.window, Qt::LeftButton, Qt::NoModifier, at - QPoint(60, 60));
        QTest::mouseMove(rig.window, at - QPoint(20, 50));
        QTest::mouseRelease(rig.window, Qt::LeftButton, Qt::NoModifier, at - QPoint(20, 50));
        rig.timeline.addFrame();
        rig.timeline.deleteSelection();
        QVERIFY(rig.editor.saveProject());
        QCOMPARE(hashOf(path), before);
        tutorial->leaveLesson(false);
        QTRY_VERIFY(!rig.item("lessonCard"));
        QCOMPARE(QFileInfo(rig.editor.projectPath()), QFileInfo(path));
        QCOMPARE(rig.editor.frameCount(), 5);
        QCOMPARE(hashOf(path), before);
        rig.library.refresh();
        QCOMPARE(rig.library.totalCount(), projects);
        QCOMPARE(tutorial->stateOf(QStringLiteral("primeira")), QStringLiteral("andamento"));
        // com mudanças por salvar: elas são gravadas ANTES (como ao abrir outro projeto) e voltam
        rig.timeline.addFrame();
        QVERIFY(rig.editor.isModified());
        QVERIFY(tutorial->startLesson(QStringLiteral("paisagem"), QStringLiteral("paisagem")));
        tutorial->leaveLesson(true);
        QCOMPARE(rig.editor.frameCount(), 6);
        QCOMPARE(tutorial->stateOf(QStringLiteral("paisagem")), QStringLiteral("feito"));
        QCOMPARE(tutorial->stateOf(QStringLiteral("camadas")), QString()); // (o capítulo é outra coisa)
    }

    // Se o projeto da pessoa não puder ser gravado, a lição não começa e nada se perde.
    void aLessonDoesNotStartIfTheProjectCannotBeSaved()
    {
        Rig rig;
        const QString path = rig.library.createProject({{QStringLiteral("nome"), QStringLiteral("Preso")}});
        QVERIFY(rig.editor.openProject(path));
        rig.timeline.addFrame();
        const int frames = rig.editor.frameCount();
        // o lugar do arquivo passa a ser uma pasta com coisas dentro: gravar ali falha em qualquer sistema
        QVERIFY(QFile::remove(path));
        QVERIFY(QDir().mkpath(path + QStringLiteral("/ocupada")));
        auto* tutorial = singleton<TutorialService>(rig, "Tutorial");
        QVERIFY(!tutorial->startLesson(QStringLiteral("primeira"), QStringLiteral("vazio")));
        QVERIFY(!tutorial->error().isEmpty());
        QCOMPARE(tutorial->lesson(), QString());
        QCOMPARE(rig.editor.frameCount(), frames);
        QVERIFY(rig.editor.isModified());
    }

    void theFirstLessonFollowsThePerson()
    {
        Rig rig(false, QSize(1280, 860), true);
        openSettings(rig, "tutorial");
        QVERIFY(tap(rig, "tutorialModule_licoes"));
        QTRY_VERIFY(rig.item("lesson_primeira"));
        QVERIFY(tap(rig, "lesson_primeira"));
        QTRY_COMPARE(rig.shell.screen(), QStringLiteral("editor"));
        auto* tutorial = singleton<TutorialService>(rig, "Tutorial");
        QTRY_VERIFY(rig.item("lessonCard"));
        QTRY_VERIFY(!rig.item("settingsPiece")); // a tela de Configurações saiu da frente
        const auto next = [&] { return rig.click("lessonNext"); };
        QTRY_VERIFY(rig.item("lessonDone")); // o pincel já está na mão
        QVERIFY(next());
        QCOMPARE(tutorial->step(), 1);
        QVERIFY(!rig.item("lessonDone"));
        rig.brushes.selectPreset(QStringLiteral("flippad.giz"));
        QTRY_VERIFY(rig.item("lessonDone"));
        QVERIFY(next());
        QTest::qWait(400);
        const QPoint at = Rig::center(rig.item("stageCanvas"));
        QTest::mousePress(rig.window, Qt::LeftButton, Qt::NoModifier, at);
        QTest::mouseMove(rig.window, at + QPoint(40, 20));
        QTest::mouseRelease(rig.window, Qt::LeftButton, Qt::NoModifier, at + QPoint(40, 20));
        QTRY_VERIFY(rig.item("lessonDone"));
        QVERIFY(next());
        rig.timeline.addFrame();
        QTRY_VERIFY(rig.item("lessonDone"));
        // pausar esconde tudo; continuar volta ao mesmo passo
        QVERIFY(rig.click("lessonPause"));
        QTRY_VERIFY(!rig.item("lessonCard"));
        QVERIFY(!rig.item("lessonRing"));
        QVERIFY(rig.click("lessonResume"));
        QTRY_VERIFY(rig.item("lessonCard"));
        QCOMPARE(tutorial->step(), 3);
        QTest::qWait(300);
        QVERIFY(rig.click("lessonBack"));
        QCOMPARE(tutorial->step(), 2);
        // avançar não exige fazer: até o fim
        for (int i = 2; i < 7; ++i)
            QVERIFY(next());
        QCOMPARE(tutorial->step(), 7);
        QTRY_VERIFY(rig.item("lessonKeep"));
        // guardar: vira um projeto da pessoa, no Teatro
        QVERIFY(rig.click("lessonKeep"));
        QVERIFY(!tutorial->inDemo());
        QVERIFY(rig.editor.projectPath().startsWith(rig.library.root()));
        QCOMPARE(rig.editor.frameCount(), 2);
        QCOMPARE(tutorial->stateOf(QStringLiteral("primeira")), QStringLiteral("feito"));
        QTRY_VERIFY(!rig.item("lessonCard"));
    }

    // Ir para o Teatro no meio de uma lição a encerra, sem perguntas e sem puxar a pessoa de volta.
    void leavingForTheTheaterEndsTheLesson()
    {
        Rig rig;
        auto* tutorial = singleton<TutorialService>(rig, "Tutorial");
        QVERIFY(tutorial->startLesson(QStringLiteral("primeira"), QStringLiteral("vazio"), 3));
        QVERIFY(rig.shell.showTheater());
        QCOMPARE(tutorial->lesson(), QString());
        QCOMPARE(rig.shell.screen(), QStringLiteral("teatro"));
        QCOMPARE(tutorial->partOf(QStringLiteral("primeira")), 3); // para continuar outro dia
        QCOMPARE(rig.library.totalCount(), 0);
    }

    void reducedMotionStopsTheDemonstrations()
    {
        Rig rig(false, QSize(1180, 720), true);
        openSettings(rig, "tutorial");
        js(rig, QStringLiteral("settingsSheet.show('tutorial', 'onion')"));
        QTRY_VERIFY(rig.item("tutorialScene"));
        QTRY_VERIFY(rig.item("tutorialScene")->property("moving").toBool());
        QVERIFY(rig.item("scenePause"));
        rig.gestures.setReduceMotion(true);
        QVERIFY(!rig.item("tutorialScene")->property("moving").toBool());
        QVERIFY(!rig.item("scenePause"));
        const double t = rig.item("tutorialScene")->property("t").toDouble();
        QTest::qWait(200);
        QCOMPARE(rig.item("tutorialScene")->property("t").toDouble(), t);
    }
};

QTEST_MAIN(TstConfiguracoes)
#include "tst_configuracoes.moc"
