// O ateliê de papel (dez/2026), sem QML: a organização das janelas (WorkspaceLayout: lugar, tamanho, pilha, abas
// recolhidas, fixadas, ferramentas soltas, restaurar), os modos de trabalho (cada um lembra a própria timeline; a tela
// limpa é a tela cheia) e a timeline que recolhe inteira no divisor e volta na mesma altura (StageController).
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#include "app/EditorController.h"
#include "app/StageController.h"
#include "app/UiPreferences.h"
#include "app/WorkspaceLayout.h"

using namespace flippad;

namespace {

AnimationSettings small()
{
    AnimationSettings s;
    s.canvasWidth = 200;
    s.canvasHeight = 100;
    s.framesPerSecond = 12;
    return s;
}

struct Rig {
    QTemporaryDir dir;
    EditorController editor{small(), 3};
    std::unique_ptr<StageController> stage;
    std::unique_ptr<QSettings> settings;
    std::unique_ptr<WorkspaceLayout> workspace;

    Rig()
    {
        editor.setProjectsFolder(dir.filePath(QStringLiteral("projetos")));
        stage = std::make_unique<StageController>(&editor, dir.filePath(QStringLiteral("interface.ini")));
        stage->setMinimumHeights(200, 150);
        stage->setAvailableHeight(722); // útil = 700
        settings = std::make_unique<QSettings>(dir.filePath(QStringLiteral("app.ini")), QSettings::IniFormat);
        workspace = std::make_unique<WorkspaceLayout>(settings.get(), stage.get());
    }
    void reopen() // o aplicativo fechado e aberto de novo (as mesmas preferências)
    {
        workspace.reset();
        settings->sync();
        settings = std::make_unique<QSettings>(dir.filePath(QStringLiteral("app.ini")), QSettings::IniFormat);
        workspace = std::make_unique<WorkspaceLayout>(settings.get(), stage.get());
    }
};

bool inside(const QRectF& r, double areaW, double areaH, double top)
{
    return r.left() >= -0.01 && r.top() >= top - 0.01 && r.right() <= areaW + 0.01 && r.bottom() <= areaH + 0.01;
}

} // namespace

class TstWorkspace : public QObject {
    Q_OBJECT
private slots:
    // ------------------------------------------------------------------------------------------ janelas
    void aWindowOpensAtHomeThenKeepsItsSideOnAnyScreen()
    {
        Rig r;
        const QRectF home(280, 32, 380, 560);
        QVERIFY(!r.workspace->hasStored(QStringLiteral("pinceis")));
        QCOMPARE(r.workspace->place(QStringLiteral("pinceis"), home, 1160, 640, 240, 260, 32), home);
        // numa tela menor, o lugar de fábrica é encolhido para caber (sem sair da área nem subir na aba)
        const QRectF phone = r.workspace->place(QStringLiteral("pinceis"), home, 370, 560, 240, 260, 32);
        QVERIFY(inside(phone, 370, 560, 32));
        QVERIFY(phone.width() >= 240 && phone.height() >= 260);
        // a pessoa encosta a janela à direita: em outra tela, continua à direita e embaixo, do mesmo tamanho
        r.workspace->store(QStringLiteral("pinceis"), QRectF(780, 80, 380, 560), 1160, 640, 32);
        QVERIFY(r.workspace->hasStored(QStringLiteral("pinceis")));
        const QRectF wide = r.workspace->place(QStringLiteral("pinceis"), home, 1580, 820, 240, 260, 32);
        QCOMPARE(wide.size(), QSizeF(380, 560));
        QCOMPARE(wide.right(), 1580.0);
        QCOMPARE(wide.bottom(), 820.0);
        QVERIFY(inside(r.workspace->place(QStringLiteral("pinceis"), home, 400, 500, 240, 260, 32), 400, 500, 32));
        // e reabrir o app traz a mesma organização
        r.reopen();
        QCOMPARE(r.workspace->place(QStringLiteral("pinceis"), home, 1580, 820, 240, 260, 32), wide);
    }

    void movingAndResizingNeverLeaveTheArea()
    {
        Rig r;
        const QRectF start(100, 50, 300, 400);
        QCOMPARE(r.workspace->moved(start, 40, 30, 1000, 700, 32), QRectF(140, 80, 300, 400));
        const QRectF far = r.workspace->moved(start, 5000, -5000, 1000, 700, 32); // para fora: para na borda
        QCOMPARE(far.topLeft(), QPointF(700, 32));
        QVERIFY(inside(far, 1000, 700, 32));
        // o canto dobrado: maior até a borda, menor até o mínimo
        QCOMPARE(r.workspace->resized(start, 60, 20, 1000, 700, 220, 180, 32), QRectF(100, 50, 360, 420));
        QCOMPARE(r.workspace->resized(start, 5000, 5000, 1000, 700, 220, 180, 32), QRectF(100, 50, 900, 650));
        QCOMPARE(r.workspace->resized(start, -5000, -5000, 1000, 700, 220, 180, 32).size(), QSizeF(220, 180));
        // área menor que o mínimo: a janela ocupa o que há (sem tamanho negativo)
        const QRectF tiny = r.workspace->resized(QRectF(0, 32, 100, 100), -50, -50, 150, 120, 220, 180, 32);
        QVERIFY(tiny.width() > 0 && tiny.height() > 0 && inside(tiny, 150, 120, 32));
    }

    void touchingAWindowBringsItToTheFrontAndTheStackStaysSmall()
    {
        Rig r;
        QSignalSpy revision(r.workspace.get(), &WorkspaceLayout::revisionChanged);
        const int a = r.workspace->raise(QStringLiteral("a"));
        const int b = r.workspace->raise(QStringLiteral("b"));
        QVERIFY(b > a);
        QCOMPARE(revision.count(), 2);
        QCOMPARE(r.workspace->raise(QStringLiteral("b")), b); // já na frente: nada muda
        QCOMPARE(revision.count(), 2);
        QVERIFY(r.workspace->raise(QStringLiteral("a")) > r.workspace->stackOf(QStringLiteral("b")));
        for (int i = 0; i < 2000; ++i) // muito uso: a pilha é renumerada, na mesma ordem
            r.workspace->raise(i % 2 ? QStringLiteral("b") : QStringLiteral("c"));
        QVERIFY(r.workspace->stackOf(QStringLiteral("b")) > r.workspace->stackOf(QStringLiteral("c")));
        QVERIFY(r.workspace->stackOf(QStringLiteral("c")) > r.workspace->stackOf(QStringLiteral("a")));
        QVERIFY(r.workspace->stackOf(QStringLiteral("b")) <= WorkspaceLayout::kStackLimit + 1);
    }

    void minimizedWindowsBecomeTabsInOrderAndCanBePinned()
    {
        Rig r;
        QVERIFY(r.workspace->tray().isEmpty());
        r.workspace->setMinimized(QStringLiteral("cores"), true, QStringLiteral("Cores"), QStringLiteral("palette"), QColor("#FFC2D1"));
        r.workspace->setMinimized(QStringLiteral("efeitos"), true, QStringLiteral("Efeitos"), QStringLiteral("filter"), QColor("#D9C8F5"));
        QVERIFY(r.workspace->isMinimized(QStringLiteral("cores")));
        QVariantList tray = r.workspace->tray();
        QCOMPARE(tray.size(), 2);
        QCOMPARE(tray[0].toMap().value(QStringLiteral("id")).toString(), QStringLiteral("cores"));
        QCOMPARE(tray[0].toMap().value(QStringLiteral("title")).toString(), QStringLiteral("Cores"));
        QCOMPARE(tray[0].toMap().value(QStringLiteral("icon")).toString(), QStringLiteral("palette"));
        QCOMPARE(tray[0].toMap().value(QStringLiteral("color")).value<QColor>(), QColor("#FFC2D1"));
        QCOMPARE(tray[1].toMap().value(QStringLiteral("id")).toString(), QStringLiteral("efeitos"));
        r.workspace->setMinimized(QStringLiteral("cores"), false);
        tray = r.workspace->tray();
        QCOMPARE(tray.size(), 1);
        QCOMPARE(tray[0].toMap().value(QStringLiteral("id")).toString(), QStringLiteral("efeitos"));
        r.workspace->restoreAll();
        QVERIFY(r.workspace->tray().isEmpty());
        // fixar: a biblioteca continua aberta depois de escolher; fica guardado
        QVERIFY(!r.workspace->isPinned(QStringLiteral("pinceis")));
        r.workspace->setPinned(QStringLiteral("pinceis"), true);
        r.workspace->setToolsFloating(true);
        r.reopen();
        QVERIFY(r.workspace->isPinned(QStringLiteral("pinceis")));
        QVERIFY(r.workspace->toolsFloating());
        QVERIFY(!r.workspace->brushFloating());
    }

    // ------------------------------------------------------------------------------------------ timeline recolhida
    void theTimelineCollapsesWholeAndComesBackAtTheSameHeight()
    {
        Rig r;
        const int usable = 700, stage = r.stage->stageHeight(), timeline = r.stage->timelineHeight();
        QVERIFY(timeline >= 150);
        r.stage->setTimelineCollapsed(true);
        QCOMPARE(r.stage->stageHeight(), usable); // o Stage ganha tudo; sobra só o divisor (a aba)
        QCOMPARE(r.stage->timelineHeight(), 0);
        r.stage->toggleTimeline();
        QCOMPARE(r.stage->stageHeight(), stage);
        QCOMPARE(r.stage->timelineHeight(), timeline);

        // arrastar o divisor além do fim: a timeline fica no mínimo enquanto arrasta, a aba avisa, e soltar recolhe
        r.stage->beginDividerDrag();
        r.stage->dragDividerBy(5000);
        QCOMPARE(r.stage->timelineHeight(), 150);
        QVERIFY(r.stage->releaseCollapses());
        r.stage->endDividerDrag();
        QVERIFY(r.stage->isTimelineCollapsed());
        QCOMPARE(r.stage->timelineHeight(), 0);
        r.stage->setTimelineCollapsed(false); // reabre na altura de ANTES do arrasto, não no mínimo
        QCOMPARE(r.stage->timelineHeight(), timeline);
        // um arrasto que para antes do fim não recolhe
        r.stage->beginDividerDrag();
        r.stage->dragDividerBy(5000);
        r.stage->dragDividerBy(stage + 10 > usable - 150 ? 0 : (usable - 150 - stage) + 20);
        QVERIFY(!r.stage->releaseCollapses());
        r.stage->endDividerDrag();
        QVERIFY(!r.stage->isTimelineCollapsed());

        // recolhida: puxar a aba um pouco não abre; puxar além da metade do mínimo abre, na altura puxada
        r.stage->setTimelineCollapsed(true);
        r.stage->beginDividerDrag();
        r.stage->dragDividerBy(-40);
        QCOMPARE(r.stage->stageHeight(), usable - 40); // a timeline sobe junto com o dedo
        QVERIFY(r.stage->releaseCollapses());
        r.stage->endDividerDrag();
        QVERIFY(r.stage->isTimelineCollapsed());
        r.stage->beginDividerDrag();
        r.stage->dragDividerBy(-260);
        QVERIFY(!r.stage->releaseCollapses());
        r.stage->endDividerDrag();
        QVERIFY(!r.stage->isTimelineCollapsed());
        QCOMPARE(r.stage->timelineHeight(), 260);
        // "restaurar o divisor" também reabre
        r.stage->setTimelineCollapsed(true);
        r.stage->resetDivider();
        QVERIFY(!r.stage->isTimelineCollapsed());
        QCOMPARE(r.stage->dividerRatio(), UiPreferences::kDefaultDivider);
    }

    // ------------------------------------------------------------------------------------------ modos
    void eachModeRemembersItsOwnTimelineAndCleanScreenIsFullscreen()
    {
        Rig r;
        QSignalSpy modes(r.workspace.get(), &WorkspaceLayout::modeChanged);
        QCOMPARE(r.workspace->mode(), QStringLiteral("completo"));
        const double completeRatio = r.stage->dividerRatio();

        r.workspace->setMode(QStringLiteral("desenho")); // o Stage cresce: a timeline espera na aba
        QCOMPARE(r.workspace->mode(), QStringLiteral("desenho"));
        QVERIFY(r.stage->isTimelineCollapsed());
        r.workspace->setMode(QStringLiteral("animacao")); // a timeline ganha espaço
        QVERIFY(!r.stage->isTimelineCollapsed());
        QVERIFY(r.stage->timelineHeight() > 350);
        // a pessoa ajusta a timeline no modo Animação...
        r.stage->beginDividerDrag();
        r.stage->dragDividerBy(-40);
        r.stage->endDividerDrag();
        const double animationRatio = r.stage->dividerRatio();
        // ...passa pelo Completo (que volta como estava) e volta: a Animação lembra o ajuste
        r.workspace->setMode(QStringLiteral("completo"));
        QVERIFY(!r.stage->isTimelineCollapsed());
        QVERIFY(qAbs(r.stage->dividerRatio() - completeRatio) < 1e-9);
        r.workspace->setMode(QStringLiteral("animacao"));
        QVERIFY(qAbs(r.stage->dividerRatio() - animationRatio) < 1e-9);

        // tela limpa = a tela cheia do Stage; sair volta ao modo de antes, com a timeline dele
        r.workspace->setMode(QStringLiteral("limpa"));
        QVERIFY(r.stage->isFullscreen());
        QCOMPARE(r.workspace->mode(), QStringLiteral("limpa"));
        r.stage->setFullscreen(false); // Esc ou o botão da barra do flipbook
        QCOMPARE(r.workspace->mode(), QStringLiteral("animacao"));
        QVERIFY(qAbs(r.stage->dividerRatio() - animationRatio) < 1e-9);
        r.stage->toggleFullscreen(); // a tela cheia por fora também é a tela limpa
        QCOMPARE(r.workspace->mode(), QStringLiteral("limpa"));
        r.workspace->setMode(QStringLiteral("desenho"));
        QVERIFY(!r.stage->isFullscreen());
        QVERIFY(r.stage->isTimelineCollapsed());
        QVERIFY(modes.count() >= 7);
        r.workspace->setMode(QStringLiteral("inexistente")); // nome errado: nada muda
        QCOMPARE(r.workspace->mode(), QStringLiteral("desenho"));
        QCOMPARE(r.workspace->modeLabel(QStringLiteral("animacao")), QStringLiteral("Animação"));

        // o modo fica guardado (a tela limpa não: o app sempre abre com as ferramentas à mão)
        r.reopen();
        QCOMPARE(r.workspace->mode(), QStringLiteral("desenho"));
        r.workspace->setMode(QStringLiteral("limpa"));
        r.stage->setFullscreen(false);
        r.reopen();
        QCOMPARE(r.workspace->mode(), QStringLiteral("desenho"));
    }

    void restoringTheOrganizationPutsEverythingBack()
    {
        Rig r;
        r.workspace->store(QStringLiteral("ajustes"), QRectF(0, 300, 300, 300), 1000, 700, 32);
        r.workspace->setMinimized(QStringLiteral("cores"), true, QStringLiteral("Cores"));
        r.workspace->setPinned(QStringLiteral("pinceis"), true);
        r.workspace->setToolsFloating(true);
        r.workspace->setBrushFloating(true);
        r.workspace->setMode(QStringLiteral("desenho"));
        r.workspace->raise(QStringLiteral("ajustes"));
        QSignalSpy reset(r.workspace.get(), &WorkspaceLayout::resetSerialChanged);
        r.workspace->resetLayout();
        QCOMPARE(reset.count(), 1);
        QVERIFY(!r.workspace->hasStored(QStringLiteral("ajustes")));
        QVERIFY(r.workspace->tray().isEmpty());
        QVERIFY(!r.workspace->isPinned(QStringLiteral("pinceis")));
        QVERIFY(!r.workspace->toolsFloating() && !r.workspace->brushFloating());
        QCOMPARE(r.workspace->mode(), QStringLiteral("completo"));
        QVERIFY(!r.stage->isTimelineCollapsed());
        QCOMPARE(r.stage->dividerRatio(), UiPreferences::kDefaultDivider);
        QCOMPARE(r.workspace->stackOf(QStringLiteral("ajustes")), 0);
        r.reopen();
        QVERIFY(!r.workspace->isPinned(QStringLiteral("pinceis")));
        QCOMPARE(r.workspace->mode(), QStringLiteral("completo"));
    }

    void worksWithoutSettingsOrStage() // testes e ferramentas: nada quebra sem onde guardar
    {
        WorkspaceLayout bare(nullptr, nullptr);
        QCOMPARE(bare.mode(), QStringLiteral("completo"));
        bare.setMode(QStringLiteral("desenho"));
        QCOMPARE(bare.mode(), QStringLiteral("desenho"));
        bare.store(QStringLiteral("x"), QRectF(0, 0, 10, 10), 100, 100);
        QVERIFY(!bare.hasStored(QStringLiteral("x")));
        QCOMPARE(bare.place(QStringLiteral("x"), QRectF(10, 10, 50, 50), 100, 100, 20, 20), QRectF(10, 10, 50, 50));
        bare.resetLayout();
        QCOMPARE(bare.mode(), QStringLiteral("completo"));
    }
};

QTEST_MAIN(TstWorkspace)
#include "tst_workspace.moc"
