#include <cmath>
#include <cstdio>
#include <algorithm>
#include <QFile>
#include <QPainter>
// Ferramenta de desenvolvimento: monta um projeto de demonstração (várias camadas e quadros),
// abre a interface QML de verdade e grava uma captura em PNG. Serve para conferir o visual sem
// uma tela e como teste de fumaça da interface completa.
//
// Uso (offscreen): QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software flippad_shot --out a.png
//   --size 1180x720  --frame 2  --onion  --grid  --no-layers  --projects  --lock  --hide
#include <QCommandLineParser>
#include <QGuiApplication>
#include <QImage>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QTimer>
#include <QRegularExpression>
#include <QDir>
#include <QtMath>

#include "app/AudioController.h"
#include "media/AudioCodec.h"
#include "app/BrushController.h"
#include "app/FontLibrary.h"
#include "app/ImportController.h"
#include "app/TextController.h"
#include "app/TimelineController.h"
#include "app/SelectionController.h"
#include "app/GesturePreferences.h"
#include "app/Keymap.h"
#include "app/AppShell.h"
#include "app/WorkspaceLayout.h"
#include "app/MediaLayerController.h"
#include "app/EditorController.h"
#include "library/ProjectLibrary.h"
#include "app/ExportController.h"
#include "app/StageController.h"
#include "app/QmlTypes.h"
#include "domain/MathConstants.h"

using namespace flippad;

namespace {

void stroke(EditorController& c, const QList<QPointF>& points, const QColor& color, double width, bool pressure = false)
{
    c.setBrushColor(color);
    c.setBrushWidth(width);
    InputSample s;
    s.position = points.first();
    c.engine()->beginStroke(s);
    for (int i = 1; i < points.size(); ++i) {
        s.position = points[i];
        if (pressure) {
            s.hasPressure = true;
            s.pressure = float(0.35 + 0.65 * qSin(flippad::kPi * i / (points.size() - 1)));
        }
        c.engine()->addSample(s);
    }
    c.engine()->endStroke();
}

QList<QPointF> circle(QPointF center, double radius, int n = 40)
{
    QList<QPointF> pts;
    for (int i = 0; i <= n; ++i)
        pts << QPointF(center.x() + radius * qCos(2 * flippad::kPi * i / n), center.y() + radius * qSin(2 * flippad::kPi * i / n));
    return pts;
}

void buildDemo(EditorController& c)
{
    AnimationDocument* d = c.document();
    const LayerId background = d->layerAt(0).id, scenery = d->layerAt(1).id, character = d->layerAt(2).id,
                  effects = d->layerAt(3).id;

    c.selectFrame(0);
    c.selectLayer(background);
    stroke(c, {{-50, 270}, {1010, 270}}, QColor("#BFE3FF"), 560); // céu
    c.selectLayer(scenery);
    stroke(c, {{-20, 470}, {250, 440}, {500, 470}, {760, 440}, {990, 470}}, QColor("#8BC34A"), 150); // colinas
    stroke(c, {{820, 110}, {821, 110}}, QColor("#FFC107"), 100);                                     // sol
    c.duplicateFrame(); // quadros 2, 3 e 4 compartilham o fundo e o cenário (nenhum traço copiado)
    c.duplicateFrame();
    c.duplicateFrame();

    c.selectLayer(character);
    for (int f = 0; f < 4; ++f) {
        c.selectFrame(f);
        const double x = 280 + f * 110, bounce = (f % 2) ? -26 : 0;
        stroke(c, circle({x, 270 + bounce}, 52), QColor("#1B1B1B"), 7, true);              // cabeça
        stroke(c, {{x, 322 + bounce}, {x, 410}}, QColor("#1B1B1B"), 7, true);              // corpo
        stroke(c, {{x - 55, 360 + bounce}, {x, 345 + bounce}, {x + 55 + f * 6, 330.0 - f * 8}}, QColor("#1B1B1B"), 7, true); // braços
        stroke(c, {{x, 410}, {x - 36, 470}}, QColor("#1B1B1B"), 7, true);                  // pernas
        stroke(c, {{x, 410}, {x + 36, 470}}, QColor("#1B1B1B"), 7, true);
        stroke(c, circle({x - 18, 262 + bounce}, 4, 8), QColor("#1B1B1B"), 8);              // olhos
        stroke(c, circle({x + 18, 262 + bounce}, 4, 8), QColor("#1B1B1B"), 8);
        stroke(c, {{x - 16, 290 + bounce}, {x, 300 + bounce}, {x + 16, 290 + bounce}}, QColor("#E8453C"), 5);
    }
    c.selectLayer(effects);
    c.selectFrame(1);
    for (int i = 0; i < 4; ++i)
        stroke(c, {{500 + i * 40.0, 150 - i * 10.0}, {540 + i * 40.0, 100 - i * 10.0}}, QColor("#2F8BFF"), 8);
    c.selectLayer(character);
    c.selectFrame(1);
    c.setBrushColor(QColor("#2F8BFF"));
    c.setBrushWidth(12);
}

} // namespace

int main(int argc, char* argv[])
{
    if (qEnvironmentVariableIsEmpty("QT_QUICK_BACKEND"))
        qputenv("QT_QUICK_BACKEND", "software");
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);

    QCommandLineParser parser;
    parser.addOption({"out", "arquivo PNG de saída", "arquivo", "captura.png"});
    parser.addOption({"size", "tamanho da janela (LxA)", "tamanho", "1180x720"});
    parser.addOption({"frame", "quadro a selecionar (1..4)", "n", "2"});
    parser.addOption({"onion", "liga o onion skin"});
    parser.addOption({"grid", "liga a grade"});
    parser.addOption({"no-layers", "esconde o painel de camadas"});
    parser.addOption({"projects", "abre o painel de projetos"});
    parser.addOption({"lock", "bloqueia a camada Personagem"});
    parser.addOption({"hide", "oculta a camada Cenário"});
    parser.addOption({"opacity", "opacidade da camada Cenário (0..1)", "valor"});
    parser.addOption({"backstage", "desenha no Backstage e afasta a vista (zoom 0.45) para mostrá-lo"});
    parser.addOption({"zoom", "zoom da vista do Stage (ex.: 0.5); sem isso a vista fica ajustada", "fator"});
    parser.addOption({"fullscreen", "Stage em tela cheia (timeline oculta)"});
    parser.addOption({"settings", "abre o painel de ajustes"});
    parser.addOption({"export", "abre o painel de exportação"});
    parser.addOption({"export-set", "escolhas da exportação (V.3 fase 8), ex.: kind=gif,gifColors=8,gifDither=ordered", "lista"});
    parser.addOption({"export-step", "passo selecionado na barra de miniaturas da exportação", "n"});
    parser.addOption({"divider", "fração da altura para o Stage (0.15..0.90)", "fração"});
    parser.addOption({"brushes", "abre a biblioteca de pincéis"});
    parser.addOption({"brush-category", "com --brushes: a categoria à mostra", "nome"});
    parser.addOption({"brush", "escolhe este pincel (id da biblioteca)", "id"});
    parser.addOption({"brush-scroll", "com --brushes: rola a biblioteca até aqui (px)", "px"});
    parser.addOption({"save-project", "salva o projeto montado neste caminho (.flipad) antes de capturar", "arquivo"});
    parser.addOption({"project", "abre este projeto no lugar do de demonstração", "arquivo"});
    parser.addOption({"brush-demo", "projeto novo com uma amostra de cada pincel, mistura e preenchimento"});
    parser.addOption({"timeline-demo", "bola quicando em 8 quadros, fundo exposto, exposições diferentes, seleção e onion skin"});
    parser.addOption({"onion-panel", "abre o painel de onion skin da timeline"});
    parser.addOption({"colors", "abre o painel de cores"});
    parser.addOption({"tool", "ferramenta inicial (pencil, smudge, eraser, eyedropper...)", "nome"});
    parser.addOption({"rotate", "gira a vista do Stage (graus)", "graus"});
    parser.addOption({"input", "abre as preferências de entrada: gestures ou shortcuts", "aba"});
    parser.addOption({"rows", "altura das linhas da timeline (px; 0 = automática)", "px"});
    parser.addOption({"flipbook-layers", "no modo Flipbook (--fullscreen), abre a lista de camadas"});
    parser.addOption({"select-demo", "seleção elíptica na cabeça do personagem (ferramenta Selecionar)"});
    parser.addOption({"transform-demo", "transformação em andamento: a cabeça girada, maior e deslocada (pré-visualização)"});
    parser.addOption({"add-menu", "abre o menu Adicionar (V.3 fase 7)"});
    parser.addOption({"import-panel", "abre as opções de importação deste arquivo (imagem ou GIF)", "arquivo"});
    parser.addOption({"import-image", "coloca esta imagem na caixa de transformação (girada e escalada)", "arquivo"});
    parser.addOption({"gif", "importa este GIF animado numa camada nova (antes da captura)", "arquivo"});
    parser.addOption({"text-demo", "um texto confirmado e outro em edição (painel de texto aberto)"});
    parser.addOption({"audio", "importa este áudio (WAV/AIFF/MP3...) antes da captura", "arquivo"});
    parser.addOption({"audio-panel", "abre o painel de áudio"});
    parser.addOption({"teatro", "mostra o Teatro (biblioteca de projetos)"});
    parser.addOption({"teatro-pasta", "pasta de projetos usada pelo Teatro (padrão: uma pasta temporária)", "pasta"});
    parser.addOption({"criar-novo", "no Teatro, abre Criar Novo (1 = formatos, 2 = configurações)", "passo"});
    parser.addOption({"teatro-menu", "no Teatro, abre o menu do primeiro projeto"});
    parser.addOption({"abertura", "mostra a abertura no instante t (segundos) e, opcional, no ponto f do final (0..1)", "t[:f]"});
    parser.addOption({"canhoto", "interface para quem desenha com a mão esquerda"});
    parser.addOption({"mode", "modo do ateliê: completo, desenho, animacao ou limpa", "modo"});
    parser.addOption({"tools-window", "ferramentas soltas numa janela de papel"});
    parser.addOption({"windows", "abre janelas de papel (pincéis, cores, ajustes) e recolhe a de cores numa aba"});
    parser.addOption({"mode-menu", "abre o menu de modos do ateliê"});
    parser.addOption({"filter-demo", "painel de filtros: matiz no cenário (efeito da camada) e desfoque na seleção em pré-visualização"});
    parser.process(app);

    AnimationSettings settings; // 960x540, 12 fps
    EditorController controller(settings, 1);
    controller.setProjectsFolder(QStringLiteral("/tmp/flippad-shot-projects"));
    buildDemo(controller);
    controller.selectFrame(parser.value("frame").toInt() - 1);
    controller.setOnionSkin(parser.isSet("onion"));
    controller.setGridVisible(parser.isSet("grid"));
    if (parser.isSet("lock"))
        controller.setLayerLocked(controller.document()->layerAt(2).id, true);
    if (parser.isSet("hide"))
        controller.setLayerVisible(controller.document()->layerAt(1).id, false);
    if (parser.isSet("opacity"))
        controller.setLayerOpacity(controller.document()->layerAt(1).id, parser.value("opacity").toDouble());
    if (parser.isSet("projects"))
        controller.saveProject();

    QTemporaryDir prefsDir; // preferências de interface descartáveis: a captura não mexe nas do usuário
    StageController stage(&controller, prefsDir.filePath(QStringLiteral("interface.ini")));
    ExportController exporter(&controller);
    BrushController brushes(&controller, &stage, prefsDir.filePath(QStringLiteral("pinceis")));
    TimelineController timeline(&controller, prefsDir.filePath(QStringLiteral("timeline.ini")));
    SelectionController selection(&controller, &stage);
    selection.setTimeline(&timeline);
    GesturePreferences gestures(stage.viewport(), prefsDir.filePath(QStringLiteral("interface.ini")));
    Keymap keymap(prefsDir.filePath(QStringLiteral("interface.ini")));
    FontLibrary fonts(prefsDir.filePath(QStringLiteral("Fontes")));
    TextController textTool(&controller, &stage, &fonts);
    AudioController audioTrack(&controller);
    ImportController importer(&controller, &stage, &selection, &textTool, &audioTrack);
    if (parser.isSet("brush-demo")) { // uma linha ondulada por pincel (com pressão), uma mistura e um preenchimento
        controller.newProject();
        controller.selectLayer(controller.document()->layerAt(2).id);
        const QStringList ids{"flippad.caneta", "flippad.nanquim", "flippad.pena", "flippad.marcador", "flippad.grafite",
                              "flippad.lapis-macio", "flippad.giz", "flippad.carvao", "flippad.aerografo", "flippad.guache"};
        const QList<QColor> colors{QColor("#2B3040"), QColor("#1F63FF"), QColor("#8A5A3C"), QColor("#E8453C"), QColor("#4B4B4B"),
                                   QColor("#A55EEA"), QColor("#26C281"), QColor("#2B3040"), QColor("#FF69B4"), QColor("#1F63FF")};
        for (int i = 0; i < ids.size(); ++i) {
            brushes.selectPreset(ids[i]);
            const double x0 = i < 5 ? 40 : 500, y0 = 70 + (i % 5) * 95;
            QList<QPointF> wave;
            for (int k = 0; k <= 40; ++k)
                wave << QPointF(x0 + k * 10, y0 + 18 * qSin(k * 0.35));
            stroke(controller, wave, colors[i], i == 8 ? 34 : 16, true);
        }
        brushes.selectPreset(QStringLiteral("flippad.dedo")); // mistura sobre o guache
        brushes.sizeControl()->setValue(30);
        emit brushes.sizeControl()->edited(30);
        for (int k = 0; k < 4; ++k)
            stroke(controller, {{560.0 + k * 90, 430}, {575.0 + k * 90, 455}, {590.0 + k * 90, 480}}, Qt::black, 30, true);
        brushes.selectPreset(QStringLiteral("flippad.caneta"));
        stage.selectTool(QStringLiteral("pencil"));
    }
    if (parser.isSet("timeline-demo")) {
        controller.newProject();
        AnimationDocument* d = controller.document();
        // fundo: um chão desenhado UMA vez e exposto em todos os quadros (o mesmo desenho, sem cópia)
        controller.selectLayer(d->layerAt(0).id);
        stroke(controller, {{0, 470}, {480, 455}, {960, 470}}, QColor("#7CB342"), 40, false);
        controller.selectLayer(d->layerAt(1).id);
        stroke(controller, {{760, 90}, {800, 70}, {840, 90}, {800, 110}, {760, 90}}, QColor("#FFB300"), 26, false);
        timeline.selectRange(1, d->frameCount() - 1); // fica só o quadro desenhado
        timeline.deleteSelection();
        timeline.selectRange(0, 0);
        for (int i = 0; i < 7; ++i)
            timeline.duplicateSelection();
        // personagem: uma bola quicando
        controller.selectLayer(d->layerAt(2).id);
        const double xs[] = {120, 220, 320, 410, 500, 590, 690, 790};
        const double ys[] = {120, 260, 390, 430, 390, 260, 180, 260};
        for (int f = 0; f < 8; ++f) {
            controller.selectFrame(f);
            QList<QPointF> ring;
            for (int k = 0; k <= 24; ++k)
                ring << QPointF(xs[f] + 34 * qCos(k * flippad::kPi / 12), ys[f] + (f == 3 ? 26 : 34) * qSin(k * flippad::kPi / 12));
            stroke(controller, ring, QColor("#E8453C"), 10, false);
        }
        timeline.clickFrame(3);
        timeline.setSelectionHold(2);
        timeline.clickFrame(6);
        timeline.setSelectionHold(3);
        timeline.clickFrame(4);
        timeline.clickFrame(5, 1); // seleção 5..6
        controller.setOnionSkin(true);
        timeline.setOnionBefore(2);
        timeline.setOnionAfter(1);
        timeline.setOnionTint(true);
        timeline.setCellWidth(60);
    }
    if (parser.isSet("project")) {
        if (!controller.openProject(parser.value("project"))) {
            std::fprintf(stderr, "não abriu o projeto: %s\n", qPrintable(controller.lastError()));
            return 3;
        }
        controller.selectFrame(parser.value("frame").toInt() - 1);
    }
    if (parser.isSet("tool"))
        stage.selectTool(parser.value("tool"));
    if (parser.isSet("backstage")) { // um balão e uma nuvem fora do quadro, na camada Efeitos
        controller.selectLayer(controller.document()->layerAt(3).id);
        stroke(controller, circle({-180, 140}, 70), QColor("#E8453C"), 10);
        stroke(controller, {{-180, 210}, {-170, 300}, {-185, 380}}, QColor("#2B3040"), 4);
        stroke(controller, {{1050, 90}, {1110, 70}, {1170, 95}, {1230, 80}}, QColor("#7B7F8E"), 26);
        controller.selectLayer(controller.document()->layerAt(2).id);
    }
    if (parser.isSet("select-demo") || parser.isSet("transform-demo") || parser.isSet("filter-demo")) {
        controller.selectFrame(1);
        controller.selectLayer(controller.document()->layerAt(2).id);
        stage.selectTool(QStringLiteral("select"));
        selection.setMode(QStringLiteral("ellipse"));
        selection.pointer(StageViewport::EditPress, QPointF(326, 178), 0);
        selection.pointer(StageViewport::EditDrag, QPointF(390, 245), 0);
        selection.pointer(StageViewport::EditDrag, QPointF(454, 312), 0);
        selection.pointer(StageViewport::EditRelease, QPointF(454, 312), 0);
    }
    if (parser.isSet("transform-demo") && selection.beginTransform()) {
        TransformState t = selection.transformState();
        t.rotation = -18;
        t.scaleX = t.scaleY = 1.25;
        t.translate += QPointF(60, -40);
        selection.setTransformState(t);
        selection.flushPreview();
    }
    if (parser.isSet("filter-demo")) {
        controller.selectLayer(controller.document()->layerAt(1).id); // cenário: matiz como efeito da camada
        selection.clear();
        selection.beginFilter(QStringLiteral("hsb"));
        LayerEffect hue = selection.draftEffect();
        hue.hue = -40;
        hue.saturation = 0.2f;
        selection.setDraftEffect(hue);
        selection.confirmFilter();
        controller.selectLayer(controller.document()->layerAt(2).id);
        selection.pointer(StageViewport::EditPress, QPointF(326, 178), 0);
        selection.pointer(StageViewport::EditDrag, QPointF(454, 312), 0);
        selection.pointer(StageViewport::EditRelease, QPointF(454, 312), 0);
        selection.beginFilter(QStringLiteral("gaussian"));
        LayerEffect blur = selection.draftEffect();
        blur.radius = 4;
        selection.setDraftEffect(blur);
        selection.flushPreview();
    }
    if (parser.isSet("divider")) {
        stage.setAvailableHeight(1000);
        stage.beginDividerDrag();
        stage.dragDividerBy((parser.value("divider").toDouble() - stage.dividerRatio()) * (1000 - StageController::kDividerThickness));
        stage.endDividerDrag();
    }
    if (parser.isSet("fullscreen"))
        stage.setFullscreen(true);
    if (parser.isSet("rows"))
        timeline.setRowHeight(parser.value("rows").toDouble());

    registerQmlTypes();
    // V.3: o Teatro (pasta de projetos temporária, ou --teatro-pasta) e as telas
    QTemporaryDir theaterDir;
    const QString theaterFolder = parser.isSet("teatro-pasta") ? parser.value("teatro-pasta") : theaterDir.filePath(QStringLiteral("projetos"));
    controller.setProjectsFolder(theaterFolder);
    flippad::ProjectLibrary library(theaterFolder);
    flippad::AppShell shell(&controller, &library, theaterDir.filePath(QStringLiteral("interface.ini")));
    flippad::WorkspaceLayout workspace(shell.settings(), &stage); // ateliê de papel: janelas, abas e modos
    if (parser.isSet("windows") || parser.isSet("mode-menu") || parser.isSet("mode") || parser.isSet("tools-window"))
        gestures.setReduceMotion(true); // janelas e peças já assentadas na captura (sem o meio de um movimento)
    if (parser.isSet("mode"))
        workspace.setMode(parser.value("mode"));
    if (parser.isSet("tools-window"))
        workspace.setToolsFloating(true);
    flippad::MediaLayerController mediaLayer(&controller); // camadas de imagem e vídeo (o painel da mídia)
    mediaLayer.setAudio(&audioTrack);
    QQmlApplicationEngine engine; // depois dos controladores: some antes deles ao sair
    engine.rootContext()->setContextProperty(QStringLiteral("workspace"), &workspace);
    engine.rootContext()->setContextProperty(QStringLiteral("mediaLayer"), &mediaLayer);
    BrushController::installImageProvider(&engine, &brushes); // a prévia do traço de cada pincel
    engine.rootContext()->setContextProperty(QStringLiteral("shell"), &shell);
    engine.rootContext()->setContextProperty(QStringLiteral("library"), &library);
    engine.rootContext()->setContextProperty(QStringLiteral("editor"), &controller);
    engine.rootContext()->setContextProperty(QStringLiteral("stage"), &stage);
    engine.rootContext()->setContextProperty(QStringLiteral("exporter"), &exporter);
    engine.rootContext()->setContextProperty(QStringLiteral("brushes"), &brushes);
    engine.rootContext()->setContextProperty(QStringLiteral("timeline"), &timeline);
    engine.rootContext()->setContextProperty(QStringLiteral("selection"), &selection);
    engine.rootContext()->setContextProperty(QStringLiteral("gestures"), &gestures);
    engine.rootContext()->setContextProperty(QStringLiteral("keymap"), &keymap);
    engine.rootContext()->setContextProperty(QStringLiteral("importer"), &importer);
    engine.rootContext()->setContextProperty(QStringLiteral("textTool"), &textTool);
    engine.rootContext()->setContextProperty(QStringLiteral("audioTrack"), &audioTrack);
    ExportController::installImageProvider(&engine, &exporter);
    engine.load(QUrl::fromLocalFile(QStringLiteral(FLIPPAD_QML_DIR "/Main.qml")));
    if (engine.rootObjects().isEmpty())
        return 2;
    auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().first());
    const QStringList size = parser.value("size").split('x');
    window->resize(size.value(0).toInt(), size.value(1).toInt());
    window->show();
    if (parser.isSet("onion-panel"))
        if (QObject* panel = window->findChild<QObject*>("timelinePanel"))
            panel->setProperty("onionOpen", true);
    if (parser.isSet("filter-demo"))
        if (QObject* panel = window->findChild<QObject*>("toolPanel"))
            QMetaObject::invokeMethod(panel, "filtersRequested");
    if (parser.isSet("input"))
        if (QObject* panel = window->findChild<QObject*>("settingsPanel"))
            QMetaObject::invokeMethod(panel, "inputRequested", Q_ARG(QString, parser.value("input")));
    if (parser.isSet("flipbook-layers"))
        if (QObject* bar = window->findChild<QObject*>("flipbookMode"))
            bar->setProperty("layersOpen", true);
    if (parser.isSet("brushes") || parser.isSet("colors")) {
        if (QObject* panel = window->findChild<QObject*>("brushPanel"))
            QMetaObject::invokeMethod(panel, parser.isSet("brushes") ? "libraryRequested" : "colorRequested");
    }
    if (parser.isSet("brush")) {
        // depois do primeiro arranjo da janela: no Qt 6.4, trocar a lista de ajustes antes dele deixa um layout medindo um
        // item já apagado (no aplicativo isso não acontece: ninguém escolhe um pincel antes de a janela existir)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 300);
        brushes.selectPreset(parser.value("brush"));
        QCoreApplication::processEvents(QEventLoop::AllEvents, 300);
    }
    if (QObject* panel = window->findChild<QObject*>("brushLibraryPanel")) {
        if (parser.isSet("brush-category"))
            panel->setProperty("category", parser.value("brush-category"));
        if (parser.isSet("brush-scroll")) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 300);
            for (QQuickItem* i : panel->findChildren<QQuickItem*>())
                if (i->inherits("QQuickFlickable") && i->parentItem() == panel) {
                    i->setProperty("contentY", parser.value("brush-scroll").toDouble());
                    break;
                }
        }
    }
    if (parser.isSet("mode-menu"))
        if (QObject* view = window->findChild<QObject*>("editorView"))
            view->setProperty("modeMenuOpen", true);
    if (parser.isSet("windows")) { // janelas de papel abertas e duas recolhidas em abas
        if (QObject* view = window->findChild<QObject*>("editorView")) {
            view->setProperty("brushLibraryOpen", true);
            view->setProperty("settingsOpen", true);
        }
        workspace.setMinimized(QStringLiteral("cores"), true, QStringLiteral("Cores"), QStringLiteral("palette"), QColor("#FFC2D1"));
        workspace.setMinimized(QStringLiteral("efeitos"), true, QStringLiteral("Efeitos (VFX)"), QStringLiteral("filter"), QColor("#D9C8F5"));
    }
    if (parser.isSet("no-layers") || parser.isSet("projects")) {
        QObject* view = window->findChild<QObject*>("layersButton");
        if (view && parser.isSet("no-layers"))
            QMetaObject::invokeMethod(view, "clicked");
        if (parser.isSet("projects")) {
            QObject* button = window->findChild<QObject*>("projectsButton");
            if (button)
                QMetaObject::invokeMethod(button, "clicked");
        }
    }
    // ---- V.3 redesign: Teatro, Criar Novo, abertura e mão dominante
    if (parser.isSet("teatro") || parser.isSet("criar-novo") || parser.isSet("teatro-menu")) {
        // os projetos de exemplo do repositório, com nomes de gente, e uma pasta com um deles
        QDir().mkpath(theaterFolder + QStringLiteral("/Escola"));
        const QDir examples(QStringLiteral(FLIPPAD_EXAMPLES_DIR));
        int k = 0;
        for (const QString& f : examples.entryList({QStringLiteral("*.flipad")}, QDir::Files, QDir::Name)) {
            QString nice = f;
            nice.remove(QRegularExpression(QStringLiteral("^\\d+-"))).replace(u'-', u' ');
            nice[0] = nice[0].toUpper();
            const QString target = (k == 3 ? theaterFolder + QStringLiteral("/Escola/") : theaterFolder + u'/') + nice;
            QFile::copy(examples.filePath(f), target);
            ++k;
        }
        library.refresh();
        library.waitForThumbnails(30000);
        if (library.rowCount() > 0)
            library.setFavorite(library.data(library.index(0), flippad::ProjectLibrary::PathRole).toString(), true);
        shell.showTheater();
        QObject* theater = window->findChild<QObject*>(QStringLiteral("theaterView"));
        if (theater && parser.isSet("criar-novo")) {
            theater->setProperty("newOpen", true);
            if (QObject* sheet = window->findChild<QObject*>(QStringLiteral("newProjectSheet")))
                sheet->setProperty("step", parser.value("criar-novo").toInt() == 2 ? 2 : 1);
        }
        if (theater && parser.isSet("teatro-menu") && library.rowCount() > 0) {
            theater->setProperty("menuPath", library.data(library.index(0), flippad::ProjectLibrary::PathRole));
            theater->setProperty("menuName", library.data(library.index(0), flippad::ProjectLibrary::NameRole));
            theater->setProperty("dialog", QStringLiteral("menu"));
        }
    }
    if (parser.isSet("abertura")) {
        // "t" ou "t:final" (Mega Update, Parte 3: uma abertura só; final 0..1 = a página e o confete)
        const QStringList nt = parser.value("abertura").split(u':');
        gestures.setReduceMotion(true); // o relógio da animação fica parado: a captura mostra o instante pedido
        if (QObject* splash = window->findChild<QObject*>(QStringLiteral("splashScreen")))
            splash->setProperty("held", true); // (a PaperCraft sai da abertura sozinha quando não há o que animar)
        shell.previewSplash();
        for (const char* name : {"splashScene", "splashModel"}) { // a de folha e a maquete 3D (PaperCraft)
            if (QObject* scene = window->findChild<QObject*>(QLatin1String(name))) {
                scene->setProperty("time", nt.value(0, QStringLiteral("2")).toDouble());
                scene->setProperty("finale", nt.value(1, QStringLiteral("0")).toDouble());
            }
        }
    }
    if (parser.isSet("canhoto"))
        shell.setLeftHanded(true);
    // ---- V.3 fase 7
    if (parser.isSet("audio")) {
        QString audioPath = parser.value("audio");
        if (audioPath == QLatin1String("demo")) { // fala sintética: sílabas de amplitude variada, 3 s
            media::PcmAudio pcm;
            pcm.sampleRate = 22050;
            pcm.channels = 1;
            for (int i = 0; i < 22050 * 3; ++i) {
                const double t = i / 22050.0;
                const double env = std::max(0.0, std::sin(t * 7.3)) * (0.35 + 0.65 * std::abs(std::sin(t * 1.7)));
                pcm.samples.push_back(qint16(9000 * env * std::sin(2 * flippad::kPi * (180 + 60 * std::sin(t * 3)) * t)));
            }
            audioPath = prefsDir.filePath(QStringLiteral("narracao.wav"));
            QFile f(audioPath);
            if (f.open(QIODevice::WriteOnly))
                f.write(media::encodeWav(pcm));
        }
        audioTrack.importAudio(audioPath);
        audioTrack.waitDecoded();
        audioTrack.setStartFrame(2);
        audioTrack.setTrim(0.0, std::max(0.1, audioTrack.duration() * 0.8));
        audioTrack.clearStatus();
    }
    if (parser.isSet("audio-panel"))
        if (QObject* panel = window->findChild<QObject*>("timelinePanel"))
            QMetaObject::invokeMethod(panel, "audioRequested");
    if (parser.isSet("add-menu"))
        if (QObject* button = window->findChild<QObject*>("addButton"))
            QMetaObject::invokeMethod(button, "clicked");
    if (parser.isSet("import-panel"))
        importer.openFile(parser.value("import-panel"), QStringLiteral("file"));
    QString imagePath = parser.value("import-image");
    if (imagePath == QLatin1String("demo")) { // adesivo com transparência: estrela amarela com contorno e sombra suave
        QImage sticker(420, 400, QImage::Format_ARGB32_Premultiplied);
        sticker.fill(Qt::transparent);
        QPainter p(&sticker);
        p.setRenderHint(QPainter::Antialiasing);
        QPolygonF star;
        for (int i = 0; i < 10; ++i) {
            const double a = -flippad::kPi / 2 + i * flippad::kPi / 5, r = i % 2 ? 80 : 180;
            star << QPointF(210 + r * std::cos(a), 210 + r * std::sin(a));
        }
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 60));
        p.drawPolygon(star.translated(10, 12));
        p.setPen(QPen(QColor("#2B3040"), 10, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(QColor("#FFD60A"));
        p.drawPolygon(star);
        p.end();
        imagePath = prefsDir.filePath(QStringLiteral("adesivo.png"));
        sticker.save(imagePath);
    }
    if (parser.isSet("import-image") && importer.openFile(imagePath, QStringLiteral("photo")) && importer.placeImage()) {
        selection.rotateBy(-8);
        selection.scaleBy(0.8);
        importer.clearStatus();
    }
    if (parser.isSet("text-demo")) {
        stage.selectTool(QStringLiteral("text"));
        textTool.beginAt(560, 330);
        textTool.setContent(QStringLiteral("FIM"));
        textTool.setSize(90);
        textTool.setBold(true);
        textTool.setColor(QColor("#E8453C"));
        textTool.setRotation(-6);
        textTool.confirm();
        textTool.beginAt(70, 60);
        textTool.setContent(QStringLiteral("Olá, FlipPad!\nQuadro a quadro"));
        textTool.setSize(40);
        textTool.setAlign(QStringLiteral("center"));
        textTool.setColor(QColor("#1F63FF"));
    }
    for (const char* panel : {"settings", "export"}) {
        if (!parser.isSet(QLatin1String(panel)))
            continue;
        QObject* button = window->findChild<QObject*>(QLatin1String(panel) + QStringLiteral("Button"));
        if (button)
            QMetaObject::invokeMethod(button, "clicked");
    }
    if (parser.isSet("export")) {
        for (const QString& kv : parser.value("export-set").split(QLatin1Char(','), Qt::SkipEmptyParts)) {
            const QString key = kv.section(QLatin1Char('='), 0, 0), value = kv.section(QLatin1Char('='), 1);
            if (value == QLatin1String("true") || value == QLatin1String("false"))
                exporter.set(key, value == QLatin1String("true"));
            else
                exporter.set(key, value);
        }
        if (parser.isSet("export-step"))
            exporter.setPreviewStep(parser.value("export-step").toInt());
    }
    QTimer::singleShot(60, &app, [&] {
        if (parser.isSet("gif") && importer.openFile(parser.value("gif"), QStringLiteral("gif"))) { // com a janela já desenhada
            importer.startGif();
            importer.waitForGif(); // o quadro atual passa a ser o primeiro quadro do GIF
        }
    });
    QTimer::singleShot(300, &app, [&] {
        if (parser.isSet("backstage"))
            stage.viewport()->setView(0.45, QPointF(480, 260));
        else if (parser.isSet("zoom"))
            stage.viewport()->setView(parser.value("zoom").toDouble(), QPointF(480, 270));
        if (parser.isSet("rotate"))
            stage.viewport()->rotateBy(parser.value("rotate").toDouble());
    });
    QTimer::singleShot(parser.isSet("gif") ? 2000 : 900, &app, [&] { // GIF: as transições das listas terminam antes
        if (qEnvironmentVariableIsSet("FLIPPAD_SHOT_DEBUG")) {
            for (const char* name : {"sideLayers", "layerList", "timelineList", "playback"}) {
                if (auto* it = window->findChild<QQuickItem*>(name)) {
                    const QPointF p = it->mapToScene(QPointF(0, 0));
                    qInfo() << name << "cols=" << it->property("columns") << "narrow=" << it->property("narrow") << "x=" << p.x() << "w=" << it->width() << "right=" << p.x() + it->width() << "y=" << p.y() << "h=" << it->height();
                }
            }
            qInfo() << "janela" << window->width() << window->height();
        }
        if (parser.isSet("save-project") && !controller.saveProject(parser.value("save-project")))
            qWarning() << "não foi possível salvar" << parser.value("save-project");
        const QImage shot = window->grabWindow();
        if (!shot.save(parser.value("out")))
            qWarning() << "não foi possível gravar" << parser.value("out");
        app.quit();
    });
    return app.exec();
}
