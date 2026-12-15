// V.3 fase 9 — INTEGRIDADE DOS DADOS: nenhuma ferramenta altera outro quadro ou outra camada por acidente; desfazer
// volta exatamente ao que era; salvamento automático (nada se perde ao trocar de projeto, por tempo, com falha de
// gravação); migração do ".flippad.json" para ".flipad" sem tocar no arquivo antigo; gravação interrompida.
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#include "ExportFixtures.h"
#include "app/AudioController.h"
#include "app/AutosaveController.h"
#include "app/EditorController.h"
#include "app/FontLibrary.h"
#include "app/ImportController.h"
#include "app/SelectionController.h"
#include "app/StageController.h"
#include "app/TextController.h"
#include "app/TimelineController.h"
#include "persistence/ProjectFiles.h"
#include "persistence/ProjectSerializer.h"

using namespace flippad;
using namespace flippad::testing;

namespace {

AnimationSettings canvas()
{
    AnimationSettings s;
    s.canvasWidth = 320;
    s.canvasHeight = 200;
    s.framesPerSecond = 12;
    return s;
}

struct Rig {
    QTemporaryDir dir;
    EditorController editor{canvas(), 4};
    StageController stage{&editor, dir.filePath(QStringLiteral("interface.ini"))};
    TimelineController timeline{&editor, dir.filePath(QStringLiteral("timeline.ini"))};
    SelectionController sel{&editor, &stage};
    FontLibrary fonts{dir.filePath(QStringLiteral("Fontes"))};
    TextController text{&editor, &stage, &fonts};
    AudioController audio{&editor};
    ImportController importer{&editor, &stage, &sel, &text, &audio};

    Rig()
    {
        sel.setTimeline(&timeline);
        editor.setProjectsFolder(dir.filePath(QStringLiteral("projetos")));
        // desenho em TODAS as células (4 quadros x 4 camadas): qualquer alteração fora do alvo fica visível
        AnimationDocument* d = editor.document();
        for (int f = 0; f < d->frameCount(); ++f)
            for (int l = 0; l < d->layerCount(); ++l)
                fillRect(*d, f, QRect(20 + 30 * l, 20 + 10 * f, 60, 60), frameColor(f + l), d->layerAt(l).id);
        editor.selectFrame(1);
        editor.selectLayer(d->layerAt(2).id);
        editor.undoStack()->clear();
    }
    AnimationDocument* doc() { return editor.document(); }
};

// Tudo que identifica o conteúdo do projeto: a célula de cada (quadro, camada) e as propriedades de cada camada.
struct Snapshot {
    QMap<QPair<quint64, quint64>, const CelContent*> cels;
    QStringList layers;
    QList<int> holds;
};

Snapshot take(AnimationDocument* d)
{
    Snapshot s;
    for (const AnimationFrame& f : d->scene().frames) {
        s.holds << f.holdCount();
        for (int l = 0; l < d->layerCount(); ++l)
            s.cels.insert({f.id(), d->layerAt(l).id}, f.cel(d->layerAt(l).id).get());
    }
    for (int l = 0; l < d->layerCount(); ++l) {
        const Layer& layer = d->layerAt(l);
        s.layers << QStringLiteral("%1|%2|%3|%4|%5|%6").arg(layer.id).arg(layer.name).arg(layer.visible).arg(layer.locked).arg(layer.opacity)
                        .arg(layer.effects.size());
    }
    return s;
}

// Quais células mudaram entre dois instantâneos.
QList<QPair<quint64, quint64>> changed(const Snapshot& a, const Snapshot& b)
{
    QList<QPair<quint64, quint64>> out;
    for (auto it = a.cels.begin(); it != a.cels.end(); ++it)
        if (b.cels.value(it.key()) != it.value())
            out << it.key();
    return out;
}

void stroke(EditorController& c, QPointF a, QPointF b)
{
    const auto sample = [](double x, double y) {
        InputSample s;
        s.position = QPointF(x, y);
        s.pressure = 1.f;
        return s;
    };
    c.engine()->beginStroke(sample(a.x(), a.y()));
    for (int i = 1; i <= 12; ++i)
        c.engine()->addSample(sample(a.x() + (b.x() - a.x()) * i / 12.0, a.y() + (b.y() - a.y()) * i / 12.0));
    c.engine()->endStroke();
}

} // namespace

class TstIntegrity : public QObject {
    Q_OBJECT
private slots:
    // ------------------------------------------------------------ ferramentas: só o alvo muda; desfazer volta exato
    void everyToolChangesOnlyTheCurrentFrameAndLayer_data()
    {
        QTest::addColumn<QString>("tool");
        for (const char* t : {"pincel", "borracha", "mistura", "balde", "limpar", "transformar", "filtro na seleção", "texto",
                              "imagem importada"})
            QTest::newRow(t) << QString::fromLatin1(t);
    }
    void everyToolChangesOnlyTheCurrentFrameAndLayer()
    {
        QFETCH(QString, tool);
        Rig r;
        const QPair<quint64, quint64> target{r.doc()->currentFrameId(), r.doc()->currentLayerId()};
        const Snapshot before = take(r.doc());
        const QPointF stage = r.editor.engine()->stageRect().topLeft();
        if (tool == QLatin1String("pincel") || tool == QLatin1String("borracha") || tool == QLatin1String("mistura")) {
            r.editor.engine()->setTool(tool == QLatin1String("pincel") ? ToolType::Brush : tool == QLatin1String("borracha") ? ToolType::Eraser
                                                                                                                          : ToolType::Smudge);
            stroke(r.editor, stage + QPointF(70, 40), stage + QPointF(160, 90));
        } else if (tool == QLatin1String("balde")) {
            QVERIFY(r.editor.engine()->fillAt(stage + QPointF(300, 190), QColor(10, 200, 90)));
        } else if (tool == QLatin1String("limpar")) {
            r.editor.clearCel();
        } else if (tool == QLatin1String("transformar")) {
            QVERIFY(r.sel.beginTransform());
            r.sel.nudge(15, 5);
            r.sel.rotateBy(10);
            QVERIFY(r.sel.confirmTransform());
        } else if (tool == QLatin1String("filtro na seleção")) {
            r.sel.selectAll();
            QVERIFY(r.sel.beginFilter(QStringLiteral("gaussian")));
            QVERIFY(r.sel.confirmFilter());
        } else if (tool == QLatin1String("texto")) {
            QVERIFY(r.text.beginAt(150, 120));
            r.text.setContent(QStringLiteral("Olá"));
            QVERIFY(r.text.confirm());
        } else if (tool == QLatin1String("imagem importada")) {
            QVERIFY(r.importer.openFile(QStringLiteral(FLIPPAD_TEST_DATA_DIR "/import/alpha.png"), QStringLiteral("photo")));
            r.importer.setImageLayer(false); // desenhada nos pixels (a camada de imagem tem o próprio teste)
            QVERIFY(r.importer.placeImage());
            QVERIFY(r.sel.confirmTransform());
        }
        const Snapshot after = take(r.doc());
        const auto diff = changed(before, after);
        QCOMPARE(diff.size(), 1);
        QCOMPARE(diff.first(), target);
        QCOMPARE(after.layers, before.layers); // nenhuma propriedade de camada mudou
        QCOMPARE(after.holds, before.holds);
        // desfazer volta EXATAMENTE ao conteúdo anterior (o mesmo objeto imutável) e refazer reaplica só o alvo
        while (r.editor.canUndo())
            r.editor.undo();
        QVERIFY(changed(before, take(r.doc())).isEmpty());
        while (r.editor.canRedo())
            r.editor.redo();
        QCOMPARE(changed(before, take(r.doc())), (QList<QPair<quint64, quint64>>{target}));
    }

    void aLockedLayerIsNeverChanged()
    {
        Rig r;
        r.editor.setLayerLocked(r.doc()->currentLayerId(), true);
        r.editor.undoStack()->clear();
        const Snapshot before = take(r.doc());
        const QPointF stage = r.editor.engine()->stageRect().topLeft();
        stroke(r.editor, stage + QPointF(70, 40), stage + QPointF(160, 90));
        r.editor.engine()->fillAt(stage + QPointF(300, 190), QColor(10, 200, 90));
        r.editor.clearCel();
        QVERIFY(!r.sel.beginTransform() || !r.sel.confirmTransform());
        QVERIFY(!r.text.beginAt(150, 120) || !r.text.confirm());
        QVERIFY(changed(before, take(r.doc())).isEmpty());
        QCOMPARE(r.editor.undoStack()->count(), 0);
    }

    // ------------------------------------------------------------ salvamento automático
    void changesAreSavedAutomaticallyButNeverMidStroke()
    {
        Rig r;
        AutosaveController autosave(&r.editor);
        autosave.setDelayMs(50);
        QSignalSpy saved(&autosave, &AutosaveController::saved);
        const QPointF stage = r.editor.engine()->stageRect().topLeft();
        // um traço longo em andamento: o salvamento espera ele terminar
        r.editor.engine()->setTool(ToolType::Brush);
        InputSample s;
        s.position = stage + QPointF(10, 10);
        s.pressure = 1.f;
        r.editor.setLayerOpacity(r.doc()->layerAt(0).id, 0.5); // uma mudança qualquer arma o temporizador
        r.editor.engine()->beginStroke(s);                      // e o usuário começa um traço antes de ele disparar
        QTest::qWait(300);
        QVERIFY(r.editor.engine()->isStroking()); // continua desenhando: nada foi interrompido
        QCOMPARE(saved.count(), 0);
        s.position = stage + QPointF(100, 60);
        r.editor.engine()->addSample(s);
        r.editor.engine()->endStroke();
        QTRY_COMPARE_WITH_TIMEOUT(saved.count(), 1, 5000);
        QVERIFY(!r.editor.isModified());
        QVERIFY(autosave.lastSaved().endsWith(QStringLiteral(".flipad")));
        const LoadResult back = ProjectSerializer::load(autosave.lastSaved());
        QVERIFY2(back.ok(), qPrintable(back.error));
        QCOMPARE(back.document->layerAt(0).opacity, 0.5);
    }

    void switchingProjectsNeverLosesTheCurrentWork()
    {
        Rig r;
        AutosaveController autosave(&r.editor);
        r.editor.clearCel(); // alteração não salva
        QVERIFY(r.editor.isModified());
        QVERIFY(r.editor.newProject());
        QCOMPARE(r.editor.projectNames().size(), 1); // o anterior foi gravado antes de trocar
        QVERIFY(r.editor.openProjectNamed(r.editor.projectNames().first()));
        QVERIFY(!r.doc()->cel(r.doc()->frameAt(1).id(), r.doc()->layerAt(2).id)); // a célula que foi limpa
        // abrir outro com alterações pendentes também grava antes
        r.editor.addFrame();
        const int frames = r.editor.frameCount();
        QVERIFY(r.editor.newProject());
        QVERIFY(r.editor.openProjectNamed(QStringLiteral("Projeto 1")));
        QCOMPARE(r.editor.frameCount(), frames);
    }

    void aFailedSaveCancelsTheSwitchInsteadOfDiscarding()
    {
        Rig r;
        // a pasta de projetos é um ARQUIVO: gravar falha
        QFile blocker(r.dir.filePath(QStringLiteral("bloqueio")));
        QVERIFY(blocker.open(QIODevice::WriteOnly));
        blocker.close();
        r.editor.setProjectsFolder(blocker.fileName());
        AutosaveController autosave(&r.editor);
        r.editor.clearCel();
        const Snapshot before = take(r.doc());
        QVERIFY(!r.editor.newProject());
        QVERIFY(!r.editor.lastError().isEmpty());
        QVERIFY(r.editor.isModified());
        QVERIFY(changed(before, take(r.doc())).isEmpty()); // o trabalho continua aberto, intacto
    }

    // ------------------------------------------------------------ .flippad.json -> .flipad
    void theBundledExampleProjectsOpen()
    {
        const QStringList files = QDir(QStringLiteral(FLIPPAD_TEST_DATA_DIR "/../../examples")).entryList({QStringLiteral("*.flipad")});
        QCOMPARE(files.size(), 4);
        for (const QString& f : files) {
            Rig r;
            QVERIFY2(r.editor.openProject(QStringLiteral(FLIPPAD_TEST_DATA_DIR "/../../examples/") + f), qPrintable(f));
            QVERIFY2(r.editor.frameCount() >= 1 && r.editor.layerCount() >= 1, qPrintable(f));
        }
    }

    void legacyProjectsOpenAndAreSavedAsFlipadWithoutTouchingTheOriginal()
    {
        Rig r;
        const QString folder = r.dir.filePath(QStringLiteral("projetos"));
        QDir().mkpath(folder);
        const QString legacy = QDir(folder).filePath(QStringLiteral("Antigo.flippad.json"));
        QVERIFY(r.editor.saveProject(legacy)); // um projeto no formato das fases anteriores
        QFile f(legacy);
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QByteArray original = QCryptographicHash::hash(f.readAll(), QCryptographicHash::Sha256);
        f.close();
        QCOMPARE(r.editor.projectNames(), QStringList{QStringLiteral("Antigo")});
        QVERIFY(r.editor.openProjectNamed(QStringLiteral("Antigo")));
        r.editor.clearCel();
        QVERIFY(r.editor.saveProject());
        QCOMPARE(r.editor.projectPath(), QDir(folder).filePath(QStringLiteral("Antigo.flipad")));
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(QCryptographicHash::hash(f.readAll(), QCryptographicHash::Sha256), original); // o antigo, intacto
        // a lista mostra um só "Antigo", e abrir pelo nome pega o .flipad (o mais novo)
        QCOMPARE(r.editor.projectNames(), QStringList{QStringLiteral("Antigo")});
        QCOMPARE(projectfiles::pathForName(folder, QStringLiteral("Antigo")), QDir(folder).filePath(QStringLiteral("Antigo.flipad")));
        // novos projetos já nascem .flipad e não colidem com nomes antigos
        QFile(QDir(folder).filePath(QStringLiteral("Projeto 1.flippad.json"))).open(QIODevice::WriteOnly);
        QCOMPARE(QFileInfo(projectfiles::newPath(folder)).fileName(), QStringLiteral("Projeto 2.flipad"));
    }

    // ------------------------------------------------------------ gravação interrompida e arquivo danificado
    void aDamagedProjectFileFallsBackToThePreviousVersion()
    {
        Rig r;
        const QString path = r.dir.filePath(QStringLiteral("p.flipad"));
        QVERIFY(r.editor.saveProject(path)); // versão 1
        r.editor.addFrame();
        QVERIFY(r.editor.saveProject(path)); // versão 2 (a 1 vira a cópia de segurança)
        // simula uma gravação interrompida por queda de energia: o arquivo principal ficou pela metade
        QFile f(path);
        QVERIFY(f.open(QIODevice::ReadWrite));
        const QByteArray all = f.readAll();
        f.resize(all.size() / 2);
        f.close();
        QVERIFY(r.editor.openProject(path));
        QVERIFY(!r.editor.notice().isEmpty()); // avisa que abriu a cópia de segurança
        QCOMPARE(r.editor.frameCount(), 4);    // a versão anterior, inteira
    }
};

QTEST_MAIN(TstIntegrity)
#include "tst_integrity.moc"
