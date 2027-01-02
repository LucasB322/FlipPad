// Biblioteca de pincéis (predefinições próprias, categorias, favoritos, criar/ajustar/apagar, exportar/importar no formato
// .flipbrush, restaurar padrões), cores (recentes e paletas) e a geometria do disco cromático. Sem interface.
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QTemporaryDir>
#include <QtTest>

#include "brushes/BrushLibrary.h"
#include "brushes/ColorLibrary.h"

using namespace flippad;

class TstBrushLibrary : public QObject {
    Q_OBJECT
private slots:
    void factoryPresetsAreOwnValidAndOrganized()
    {
        BrushLibrary lib;
        const QList<BrushPreset> all = BrushLibrary::factoryPresets();
        QVERIFY(all.size() >= 12);
        QSet<QString> ids, names;
        for (const BrushPreset& p : all) {
            QVERIFY2(p.id.startsWith(QLatin1String("flippad.")), qPrintable(p.id)); // pincéis próprios do FlipPad
            QVERIFY(p.builtin);
            QVERIFY(!ids.contains(p.id) && !names.contains(p.name));
            ids.insert(p.id);
            names.insert(p.name);
            QString why;
            const auto back = brushjson::fromJson(brushjson::toJson(p), &why); // todos passam na própria validação
            QVERIFY2(back.has_value(), qPrintable(p.id + QLatin1String(": ") + why));
            QCOMPARE(back->settings.width, p.settings.width);
            QCOMPARE(back->kind, p.kind);
        }
        QVERIFY(lib.find(BrushLibrary::defaultPaintId()));
        QCOMPARE(lib.find(BrushLibrary::defaultSmudgeId())->kind, BrushPreset::Kind::Smudge);
        // o pincel padrão continua o traço clássico do FlipPad (mesma aparência dos projetos antigos)
        QCOMPARE(lib.find(BrushLibrary::defaultPaintId())->settings.engine, BrushEngine::Classic);
        const QStringList cats = lib.categories();
        for (const char* c : {"Tinta", "Esboço", "Pintura", "Texturas", "Mistura"})
            QVERIFY2(cats.contains(QString::fromUtf8(c)), c);
        for (const BrushPreset& p : lib.inCategory(QStringLiteral("Mistura")))
            QCOMPARE(p.kind, BrushPreset::Kind::Smudge);
        QVERIFY(!lib.favorites().isEmpty());
        // formatos diferentes estão representados
        QSet<int> shapes;
        for (const BrushPreset& p : all)
            if (p.settings.engine == BrushEngine::Dab)
                shapes.insert(int(p.settings.shape));
        QCOMPARE(shapes.size(), 4);
    }

    void favoritesCustomPresetsAndAdjustments()
    {
        BrushLibrary lib;
        const QString pen = QStringLiteral("flippad.nanquim");
        QVERIFY(lib.find(pen));
        const bool was = lib.isFavorite(pen);
        QVERIFY(lib.setFavorite(pen, !was));
        QCOMPARE(lib.isFavorite(pen), !was);
        QVERIFY(!lib.setFavorite(QStringLiteral("nao.existe"), true));

        BrushSettings s = lib.find(pen)->settings;
        s.width = 33;
        s.hardness = 0.25f;
        const QString id = lib.createCustom(QStringLiteral("Meu traço"), BrushPreset::Kind::Paint, s, 0.4f);
        const BrushPreset* mine = lib.find(id);
        QVERIFY(mine);
        QVERIFY(!mine->builtin);
        QCOMPARE(mine->category, BrushLibrary::kCustomCategory);
        QCOMPARE(mine->settings.width, 33.f);
        QCOMPARE(mine->stabilization, 0.4f);
        QVERIFY(lib.categories().endsWith(BrushLibrary::kCustomCategory)); // personalizados por último
        const QString again = lib.createCustom(QStringLiteral("Meu traço"), BrushPreset::Kind::Paint, s, 0.f);
        QVERIFY(again != id);
        QVERIFY(lib.find(again)->name != mine->name); // nomes únicos

        // ajuste de um padrão fica guardado; renomear e apagar só valem para os personalizados
        BrushSettings t = lib.find(pen)->settings;
        t.grain = 0.7f;
        QVERIFY(lib.update(pen, t, 0.2f));
        QCOMPARE(lib.find(pen)->settings.grain, 0.7f);
        QVERIFY(!lib.rename(pen, QStringLiteral("x")));
        QVERIFY(!lib.remove(pen));
        QVERIFY(lib.rename(id, QStringLiteral("Traço novo")));
        QCOMPARE(lib.find(id)->name, QStringLiteral("Traço novo"));
        QVERIFY(lib.setFavorite(id, true));
        QVERIFY(lib.remove(again));
        QVERIFY(!lib.find(again));

        // restaurar: padrões voltam ao de fábrica, os personalizados (e seus favoritos) ficam
        lib.restoreDefaults();
        QCOMPARE(lib.find(pen)->settings.grain, BrushLibrary().find(pen)->settings.grain);
        QVERIFY(lib.find(id));
        QVERIFY(lib.isFavorite(id));
        for (const QString& f : BrushLibrary::factoryFavorites())
            QVERIFY(lib.isFavorite(f));
    }

    void stateSurvivesSaveAndLoad()
    {
        QTemporaryDir dir;
        BrushLibrary lib;
        BrushSettings s = lib.find(QStringLiteral("flippad.giz"))->settings;
        s.angle = 30;
        const QString id = lib.createCustom(QStringLiteral("Giz torto"), BrushPreset::Kind::Paint, s, 0.3f);
        lib.setFavorite(id, true);
        lib.setFavorite(BrushLibrary::defaultPaintId(), false);
        BrushSettings pen = lib.find(BrushLibrary::defaultPaintId())->settings;
        pen.pressureSize = 0.3f;
        lib.update(BrushLibrary::defaultPaintId(), pen, 0.5f);
        QString error;
        const QString path = dir.filePath(QStringLiteral("biblioteca.json"));
        QVERIFY2(lib.saveFile(path, &error), qPrintable(error));

        BrushLibrary back;
        QVERIFY2(back.loadFile(path, &error), qPrintable(error));
        QCOMPARE(back.presets().size(), lib.presets().size());
        QCOMPARE(*back.find(id), *lib.find(id));
        QVERIFY(back.isFavorite(id));
        QVERIFY(!back.isFavorite(BrushLibrary::defaultPaintId()));
        QCOMPARE(back.find(BrushLibrary::defaultPaintId())->settings.pressureSize, 0.3f);
        QCOMPARE(back.find(BrushLibrary::defaultPaintId())->stabilization, 0.5f);
        QVERIFY(back.find(BrushLibrary::defaultPaintId())->builtin);
    }

    void exportAndImportUseTheOwnFormat()
    {
        QTemporaryDir dir;
        BrushLibrary a;
        BrushSettings s = a.find(QStringLiteral("flippad.aerografo"))->settings;
        s.width = 77;
        const QString id = a.createCustom(QStringLiteral("Névoa"), BrushPreset::Kind::Paint, s, 0.f);
        const QString path = dir.filePath(QStringLiteral("troca.flipbrush"));
        QString error;
        QVERIFY2(a.exportFile(path, {id, QStringLiteral("flippad.dedo")}, &error), qPrintable(error));
        QFile f(path);
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QJsonObject root = QJsonDocument::fromJson(f.readAll()).object();
        QCOMPARE(root.value("format").toString(), QStringLiteral("flippad-brushes"));
        QCOMPARE(root.value("version").toInt(), BrushLibrary::kFormatVersion);
        QCOMPARE(root.value("presets").toArray().size(), 2);
        QVERIFY(!root.contains("favorites")); // exportar não leva o estado do usuário
        f.close();

        BrushLibrary b;
        const int before = int(b.presets().size());
        const QStringList created = b.importFile(path, &error);
        QCOMPARE(created.size(), 2);
        QCOMPARE(int(b.presets().size()), before + 2);
        for (const QString& c : created) {
            const BrushPreset* p = b.find(c);
            QVERIFY(p && !p->builtin);
            QCOMPARE(p->category, BrushLibrary::kCustomCategory); // tudo o que é importado é do usuário
        }
        int paint = 0, smudge = 0;
        for (const QString& c : created) {
            const BrushPreset* p = b.find(c);
            if (p->kind == BrushPreset::Kind::Smudge) {
                ++smudge;
            } else {
                ++paint;
                QCOMPARE(p->settings.width, 77.f);
                QCOMPARE(p->name, QStringLiteral("Névoa"));
            }
        }
        QCOMPARE(paint, 1);
        QCOMPARE(smudge, 1);
        QVERIFY(b.find(QStringLiteral("flippad.dedo"))->builtin); // o padrão não foi substituído
        // importar de novo não duplica ids nem nomes
        const QStringList again = b.importFile(path, &error);
        QCOMPARE(again.size(), 2);
        QVERIFY(!again.contains(created.first()));
        for (const QString& a2 : again)
            for (const QString& c : created)
                QVERIFY(b.find(a2)->name != b.find(c)->name);
    }

    void hostileOrForeignFilesAreRefusedWhole_data()
    {
        QTest::addColumn<QByteArray>("data");
        QTest::addColumn<QString>("why");
        const auto preset = [](const char* extra) {
            return QByteArray(R"({"id":"x","name":"X","category":"C","kind":"paint","engine":"dab","shape":"round","size":10)") + extra + "}";
        };
        const auto file = [](const QByteArray& presets) { return QByteArray(R"({"format":"flippad-brushes","version":1,"presets":[)") + presets + "]}"; };
        QTest::newRow("não é JSON") << QByteArray("abc") << QStringLiteral("JSON");
        QTest::newRow("outro formato") << QByteArray(R"({"format":"abr","version":1,"presets":[]})") << QStringLiteral("format");
        QTest::newRow("versão futura") << QByteArray(R"({"format":"flippad-brushes","version":9,"presets":[]})") << QStringLiteral("mais nova");
        QTest::newRow("versão quebrada") << QByteArray(R"({"format":"flippad-brushes","version":1.5,"presets":[]})") << QStringLiteral("versão");
        QTest::newRow("sem lista") << QByteArray(R"({"format":"flippad-brushes","version":1})") << QStringLiteral("lista");
        QTest::newRow("tamanho fora") << file(preset("") .replace("\"size\":10", "\"size\":9000")) << QStringLiteral("size");
        QTest::newRow("opacidade NaN") << file(preset(",\"opacity\":\"nan\"")) << QStringLiteral("opacity");
        QTest::newRow("formato estranho") << file(preset("").replace("round", "estrela")) << QStringLiteral("estrela");
        QTest::newRow("tipo estranho") << file(preset("").replace("\"paint\"", "\"cola\"")) << QStringLiteral("cola");
        QTest::newRow("um bom e um ruim") << file(preset("") + "," + preset(",\"hardness\":7")) << QStringLiteral("hardness");
        QByteArray huge = file(preset(""));
        huge.append(QByteArray(BrushLibrary::kMaxFileBytes, ' '));
        QTest::newRow("grande demais") << huge << QStringLiteral("grande");
    }

    void hostileOrForeignFilesAreRefusedWhole()
    {
        QFETCH(QByteArray, data);
        QFETCH(QString, why);
        BrushLibrary lib;
        const QByteArray before = lib.serialize();
        QString error;
        QVERIFY(lib.importData(data, &error).isEmpty());
        QVERIFY2(error.contains(why), qPrintable(error));
        QCOMPARE(lib.serialize(), before); // tudo ou nada: a biblioteca não mudou
        BrushLibrary loaded;
        QVERIFY(!loaded.load(data, &error));
        QCOMPARE(loaded.serialize(), before);
    }

    void tooManyPresetsInOneFileAreRefused()
    {
        QJsonArray list;
        const QJsonObject one = brushjson::toJson(BrushLibrary::factoryPresets().first());
        for (int i = 0; i <= BrushLibrary::kMaxPresetsPerFile; ++i)
            list.append(one);
        const QByteArray data = QJsonDocument(QJsonObject{{"format", "flippad-brushes"}, {"version", 1}, {"presets", list}}).toJson();
        BrushLibrary lib;
        QString error;
        QVERIFY(lib.importData(data, &error).isEmpty());
        QVERIFY(error.contains(QStringLiteral("grande")));
    }

    void recentColorsAndPalettes()
    {
        ColorLibrary c;
        QVERIFY(c.recent().isEmpty());
        QVERIFY(c.pushRecent(Qt::red));
        QVERIFY(c.pushRecent(Qt::blue));
        QVERIFY(c.pushRecent(Qt::red)); // a repetida volta para a frente, sem duplicar
        QCOMPARE(c.recent().size(), 2);
        QCOMPARE(c.recent().first(), QColor(Qt::red));
        QVERIFY(!c.pushRecent(Qt::red)); // já é a primeira: nada muda
        for (int i = 0; i < 40; ++i)
            c.pushRecent(QColor(i, 10, 200));
        QCOMPARE(c.recent().size(), ColorLibrary::kMaxRecent);
        QCOMPARE(c.recent().first(), QColor(39, 10, 200));
        QVERIFY(!c.pushRecent(QColor()));

        const int n = int(c.palettes().size());
        const int idx = c.addPalette(QStringLiteral("Pele"));
        QCOMPARE(idx, n);
        QVERIFY(c.addColor(idx, QColor("#F1C27D")));
        QVERIFY(c.addColor(idx, QColor("#8D5524")));
        QVERIFY(!c.addColor(idx, QColor("#8D5524"))); // sem repetidas na mesma paleta
        QVERIFY(c.renamePalette(idx, QStringLiteral("Tons de pele")));
        QVERIFY(c.removeColor(idx, 0));
        QCOMPARE(c.palettes().at(idx).colors, QList<QColor>{QColor("#8D5524")});
        QVERIFY(!c.removeColor(idx, 5));
        QVERIFY(!c.addColor(99, Qt::red));

        ColorLibrary back;
        QString error;
        QVERIFY2(back.load(c.serialize(), &error), qPrintable(error));
        QCOMPARE(back.palettes(), c.palettes());
        QCOMPARE(back.recent(), c.recent());
        QVERIFY(c.removePalette(idx));
        QCOMPARE(int(c.palettes().size()), n);
        QVERIFY(!back.load(QByteArray(R"({"format":"outro"})"), &error));
        QCOMPARE(back.palettes().size(), n + 1); // inválido não apaga o que existe

        for (int i = 0; i < ColorLibrary::kMaxPaletteColors + 5; ++i)
            c.addColor(0, QColor(i, i, 0));
        QVERIFY(c.palettes().at(0).colors.size() <= ColorLibrary::kMaxPaletteColors);
        int made = 0;
        while (c.addPalette(QStringLiteral("p")) >= 0 && made < 100)
            ++made;
        QCOMPARE(int(c.palettes().size()), ColorLibrary::kMaxPalettes);
    }

    void colorWheelGeometry()
    {
        const colorwheel::Geometry g = colorwheel::geometry(240);
        QCOMPARE(g.center, QPointF(120, 120));
        QVERIFY(g.inner < g.outer);
        QVERIFY(g.square.width() > 0);
        QCOMPARE(colorwheel::hitTest(g, g.center), colorwheel::Hit::Square);
        QCOMPARE(colorwheel::hitTest(g, QPointF(120, 120 - (g.inner + g.outer) / 2)), colorwheel::Hit::Ring);
        QCOMPARE(colorwheel::hitTest(g, QPointF(1, 1)), colorwheel::Hit::None);
        // ida e volta: matiz -> posição do marcador -> matiz
        for (double h : {0.0, 0.1, 0.25, 0.5, 0.66, 0.9}) {
            const QPointF p = colorwheel::hueHandle(g, h);
            QCOMPARE(colorwheel::hitTest(g, p), colorwheel::Hit::Ring);
            QVERIFY2(std::abs(colorwheel::hueAt(g, p) - h) < 1e-6 || std::abs(colorwheel::hueAt(g, p) - h) > 1 - 1e-6, qPrintable(QString::number(h)));
        }
        QVERIFY(colorwheel::hueHandle(g, 0).y() < g.center.y()); // vermelho no topo
        QVERIFY(colorwheel::hueHandle(g, 0.25).x() > g.center.x()); // sentido horário
        for (double s : {0.0, 0.3, 1.0})
            for (double v : {0.0, 0.5, 1.0}) {
                const QPointF sv = colorwheel::saturationValueAt(g, colorwheel::saturationValueHandle(g, s, v));
                QVERIFY(std::abs(sv.x() - s) < 1e-6 && std::abs(sv.y() - v) < 1e-6);
            }
        const QPointF clamped = colorwheel::saturationValueAt(g, QPointF(-500, -500)); // arraste para fora fica no limite
        QCOMPARE(clamped, QPointF(0, 1));
    }
};

QTEST_GUILESS_MAIN(TstBrushLibrary)
#include "tst_brushlibrary.moc"
