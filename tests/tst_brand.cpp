// Marca e aberturas (V.3 redesign): o leitor de SVG desenha a logo igual em toda parte (interface, aberturas e ícones
// gerados), o traço "à mão" é determinístico, as texturas emendam sem degrau e as cinco aberturas cumprem o pedido:
// no máximo 5 s, logo e nome sempre legíveis, indicador de progresso real (determinado) ou indeterminado.
// Também confere o pacote do ícone no Android (android/): o manifesto passa pela mesma troca de marcadores
// e pela mesma leitura que o androiddeployqt faz, e todo recurso citado existe.
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QPainter>
#include <QPainterPath>
#include <QRegularExpression>
#include <QTest>
#include <QXmlStreamReader>

#include <map>
#include <set>
#include <utility>

#include "brand/SplashScenes.h"
#include "brand/SvgArt.h"
#include "brand/Textures.h"

using namespace flippad::brand;

namespace {

int inkPixels(const QImage& img, const QRect& r, const QColor& background, int tolerance = 40)
{
    int n = 0;
    for (int y = std::max(0, r.top()); y <= std::min(img.height() - 1, r.bottom()); ++y)
        for (int x = std::max(0, r.left()); x <= std::min(img.width() - 1, r.right()); ++x) {
            const QColor c = img.pixelColor(x, y);
            if (std::abs(c.red() - background.red()) + std::abs(c.green() - background.green()) + std::abs(c.blue() - background.blue()) > tolerance)
                ++n;
        }
    return n;
}

QImage render(const SvgArt& art, int size, double reveal = 1.0)
{
    QImage img(size, size, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::white);
    QPainter p(&img);
    art.paint(p, QRectF(0, 0, size, size), reveal);
    return img;
}

QString androidDir()
{
    return QStringLiteral(FLIPPAD_SOURCE_DIR "/android");
}

QByteArray readFile(const QString& path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

} // namespace

class TstBrand : public QObject {
    Q_OBJECT
private slots:
    void pathDataSupportsAllSvgCommands()
    {
        bool ok = false;
        // absolutos, relativos, H/V, curvas suaves, quadráticas, arcos com bandeiras coladas e números grudados
        const QPainterPath p = SvgArt::parsePathData(QStringLiteral("M10 10h20v20H10zM40,40l10-10 10 10c5 5 5 10 0 15s-10 5-15 0"
                                                                    "q5-5 10 0t10 0a5 5 0 011 10 1.5.5 0 0 1 1 1z"), &ok);
        QVERIFY(ok);
        QVERIFY(p.elementCount() > 20);
        QVERIFY(p.boundingRect().contains(QRectF(10, 10, 20, 20)));
        QVERIFY(!SvgArt::parsePathData(QStringLiteral("M10 10 X5"), &ok).isEmpty() || !ok);
        QVERIFY(!ok); // comando desconhecido é erro (o caminho até ali continua)
        // arco: meio círculo de raio 10 vai de (0,0) a (20,0) passando 10 abaixo
        const QPainterPath arc = SvgArt::parsePathData(QStringLiteral("M0 0A10 10 0 0 0 20 0"));
        QVERIFY(qAbs(arc.boundingRect().height() - 10) < 0.2);
        QVERIFY(qAbs(arc.pointAtPercent(0.5).y() - 10) < 0.2);
    }

    void stylesTransformsAndInheritanceAreRead()
    {
        const QByteArray svg = // (sem literal bruto: o moc do Qt 6.4 não lê)
            "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 100\">"
            "<g fill=\"#ff0000\" class=\"grupo\" transform=\"translate(10 0)\">"
            "<rect x=\"0\" y=\"0\" width=\"10\" height=\"10\"/>"
            "<circle cx=\"50\" cy=\"50\" r=\"5\" style=\"fill:none;stroke:#00f;stroke-width:4;stroke-linecap:round\" transform=\"scale(2)\"/>"
            "</g>"
            "<text x=\"0\" y=\"0\">não</text>"
            "<path d=\"M0 0L5 5\" fill=\"none\" stroke=\"url(#g)\"/>"
            "</svg>";
        QString error;
        const SvgArt art = SvgArt::parse(svg, &error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QCOMPARE(art.elements().size(), 2);
        const ArtElement& rect = art.elements()[0];
        QCOMPARE(rect.fill, QColor(255, 0, 0));
        QCOMPARE(rect.group, QStringLiteral("grupo"));
        QCOMPARE(rect.path.boundingRect(), QRectF(10, 0, 10, 10)); // translate do grupo aplicado
        const ArtElement& circle = art.elements()[1];
        QVERIFY(!circle.hasFill());
        QCOMPARE(circle.stroke, QColor(0, 0, 255));
        QCOMPARE(circle.cap, Qt::RoundCap);
        QCOMPARE(circle.strokeWidth, 8.0); // scale(2): a espessura acompanha
        QVERIFY(qAbs(circle.path.boundingRect().center().x() - 110) < 0.01); // translate(10) . scale(2): cx 50 -> 110
        QVERIFY(art.warnings().size() >= 2); // o texto e o gradiente avisam (converta em caminhos)
    }

    void theBrandFilesLoadWithTheGroupsTheAnimationsUse()
    {
        for (const char* name : {"logo-simbolo.svg", "logo-nome.svg", "logo-nome-fundo-escuro.svg", "logo-horizontal.svg",
                                 "logo-vertical.svg", "logo-vertical-fundo-escuro.svg", "icone-app.svg", "icone-app-cheio.svg",
                                 "icone-app-pequeno.svg", "ferramentas/lapis.svg", "ferramentas/borracha.svg", "ferramentas/mistura.svg",
                                 "ferramentas/paleta.svg", "ferramentas/conta-gotas.svg"}) {
            QString error;
            const SvgArt art = SvgArt::load(QStringLiteral(":/branding/") + QLatin1String(name), &error);
            QVERIFY2(!art.isNull(), qPrintable(QStringLiteral("%1: %2").arg(QLatin1String(name), error)));
            QVERIFY2(art.warnings().isEmpty(), qPrintable(art.warnings().join('\n')));
            QVERIFY(inkPixels(render(art, 128), QRect(0, 0, 128, 128), Qt::white) > 300);
        }
        const SvgArt symbol = SvgArt::load(QStringLiteral(":/branding/logo-simbolo.svg"));
        for (const char* g : {"paginas", "folha", "espiral", "estrela", "rosto", "movimento"})
            QVERIFY2(!symbol.boundsOf(QLatin1String(g)).isEmpty(), g);
    }

    void revealDrawsMoreInkOverTimeAndEndsIdenticalToTheFullDrawing()
    {
        // (a tinta não cresce sempre: a folha da frente, ao ser pintada, cobre os traços das folhas de trás — como no papel)
        const SvgArt logo = SvgArt::load(QStringLiteral(":/branding/logo-vertical.svg"));
        const auto ink = [&](double r) { return inkPixels(render(logo, 200, r), QRect(0, 0, 200, 200), Qt::white, 12); };
        QCOMPARE(ink(0.0), 0);
        QVERIFY(ink(0.1) > 0);
        QVERIFY(ink(0.1) < ink(0.6));
        QVERIFY(ink(0.6) < ink(1.0));
        QCOMPARE(render(logo, 200, 1.0), render(logo, 200, 1.5));
    }

    void theHandDrawnStrokeIsStableAndStaysCloseToTheIcon()
    {
        const QString icon = QStringLiteral("M5 19l1-4L16 5l3 3L9 18z M14 7l3 3");
        const QString a = sketchPathData(icon, 42);
        QCOMPARE(sketchPathData(icon, 42), a); // determinístico
        QVERIFY(sketchPathData(icon, 43) != a);
        const QRectF orig = SvgArt::parsePathData(icon).boundingRect();
        const QRectF sk = SvgArt::parsePathData(a).boundingRect();
        QVERIFY(qAbs(sk.left() - orig.left()) < 1.0 && qAbs(sk.right() - orig.right()) < 1.0);
        QVERIFY(qAbs(sk.top() - orig.top()) < 1.0 && qAbs(sk.bottom() - orig.bottom()) < 1.0);
        QCOMPARE(sketchPathData(QStringLiteral("M7.5 11.5h.01"), 1), QStringLiteral("M7.5 11.5h0.01")); // bolinha fica
    }

    void texturesTileWithoutASeam()
    {
        for (const QImage& t : {paperTexture(128, QColor(0xFB, 0xF5, 0xE6)), woodTexture(192, 192, QColor(0xDE, 0xC5, 0x9D), QColor(0xC2, 0x9E, 0x6C))}) {
            // a diferença entre a última e a primeira coluna (a emenda) é do tamanho da diferença entre vizinhas comuns
            double seam = 0, inner = 0;
            for (int y = 0; y < t.height(); ++y) {
                const auto d = [](QColor a, QColor b) { return std::abs(a.red() - b.red()) + std::abs(a.green() - b.green()) + std::abs(a.blue() - b.blue()); };
                seam += d(t.pixelColor(t.width() - 1, y), t.pixelColor(0, y));
                inner += d(t.pixelColor(t.width() / 2, y), t.pixelColor(t.width() / 2 + 1, y));
            }
            QVERIFY2(seam <= inner * 2.5 + t.height(), qPrintable(QStringLiteral("emenda %1, vizinhas %2").arg(seam).arg(inner)));
        }
        const QPainterPath card = handDrawnRoundedRect(QRectF(10, 10, 100, 60), 12, 1.0, 5);
        QVERIFY(QRectF(8, 8, 104, 64).contains(card.boundingRect()));
    }

    void everySplashIsAtMostFiveSecondsAndTheNameStaysLegibleTheWholeTime()
    {
        for (const QSize size : {QSize(390, 844), QSize(1280, 720), QSize(800, 800)}) {
            for (int s = 0; s < kSplashSceneCount; ++s) {
                const double d = splashSceneInfo(s).duration;
                QVERIFY(d > 0 && d <= 5.0);
                for (double t = 0.35; t <= d + 0.01; t += 0.25) {
                    QImage img(size, QImage::Format_ARGB32_Premultiplied);
                    QPainter p(&img);
                    paintSplash(p, QSizeF(size), s, t, 0.5);
                    p.end();
                    // o nome (as letras têm tinta suficiente na faixa dele), em qualquer instante
                    const QRect nameBand = splashLayout(QSizeF(size)).name.toAlignedRect();
                    const int side = int(splashLayout(QSizeF(size)).stage.width());
                    const QColor bg = img.pixelColor(2, 2);
                    QVERIFY2(inkPixels(img, nameBand, bg, 60) > side * 3,
                             qPrintable(QStringLiteral("cena %1 em t=%2 (%3x%4): nome ilegível").arg(s).arg(t).arg(size.width()).arg(size.height())));
                }
            }
        }
    }

    void theLogoIsFullyFormedBeforeTheEndOfEverySplash()
    {
        for (int s = 0; s < kSplashSceneCount; ++s) {
            const double d = splashSceneInfo(s).duration;
            QImage end(400, 640, QImage::Format_ARGB32_Premultiplied);
            QPainter p(&end);
            paintSplash(p, QSizeF(400, 640), s, d, 1.0);
            p.end();
            QImage before(400, 640, QImage::Format_ARGB32_Premultiplied);
            QPainter q(&before);
            paintSplash(q, QSizeF(400, 640), s, d - 0.3, 1.0);
            q.end();
            // nos últimos 0,3 s só o enfeite muda: o símbolo (centro da cena) já está pronto
            const QRectF st = splashLayout(QSizeF(400, 640)).stage;
            const QRect symbol = QRectF(st.center() - QPointF(st.width() * 0.25, st.height() * 0.25), st.size() * 0.5).toRect();
            int diff = 0;
            for (int y = symbol.top(); y <= symbol.bottom(); ++y)
                for (int x = symbol.left(); x <= symbol.right(); ++x)
                    diff += end.pixelColor(x, y) != before.pixelColor(x, y);
            QVERIFY2(diff < symbol.width() * symbol.height() / 4, qPrintable(QStringLiteral("cena %1: %2 px mudando no fim").arg(s).arg(diff)));
        }
    }

    void theProgressIndicatorIsMeasuredOrIndeterminateNeverFaked()
    {
        for (int s = 0; s < kSplashSceneCount; ++s) {
            const QSizeF size(420, 720);
            const auto frame = [&](double t, double progress) {
                QImage img(size.toSize(), QImage::Format_ARGB32_Premultiplied);
                QPainter p(&img);
                paintSplash(p, size, s, t, progress);
                return img;
            };
            // determinado: o mesmo progresso dá a mesma barra em qualquer instante (não "anda sozinho")
            // (compara só a faixa da barra, abaixo do nome)
            const QRect bar = splashLayout(size).bar.adjusted(-30, -30, 30, 30).toAlignedRect();
            QCOMPARE(frame(splashSceneInfo(s).duration, 0.4).copy(bar), frame(splashSceneInfo(s).duration, 0.4).copy(bar));
            QVERIFY(frame(splashSceneInfo(s).duration, 0.2).copy(bar) != frame(splashSceneInfo(s).duration, 0.9).copy(bar));
            // indeterminado: a barra se mexe com o tempo
            QVERIFY(frame(3.0, -1).copy(bar) != frame(3.4, -1).copy(bar));
        }
    }

    void theSplashIsDrawnAtRandomButNeverTheSameTwiceInARow()
    {
        std::set<int> seen;
        for (quint32 r = 0; r < 200; ++r) {
            for (int last = -1; last < kSplashSceneCount; ++last) {
                const int pick = pickSplashScene(last, r * 2654435761u);
                QVERIFY(pick >= 0 && pick < kSplashSceneCount);
                QVERIFY(pick != last);
                seen.insert(pick);
            }
        }
        QCOMPARE(int(seen.size()), kSplashSceneCount);
    }

    // O androiddeployqt 6.5 troca os marcadores do manifesto e relê o arquivo com QXmlStreamReader
    // (qtbase v6.5.3, updateAndroidManifest). Um erro de XML, como dois hifens seguidos dentro de um
    // comentário, faz o APK falhar com o código 12. Aqui o manifesto passa pela mesma troca e pela mesma leitura.
    void theAndroidManifestIsAcceptedByAndroiddeployqt()
    {
        QByteArray xml = readFile(androidDir() + QStringLiteral("/AndroidManifest.xml"));
        QVERIFY(!xml.isEmpty());
        const std::pair<QByteArray, QByteArray> markers[] = {
            {"-- %%INSERT_APP_NAME%% --", "flippad"},
            {"-- %%INSERT_APP_ARGUMENTS%% --", ""},
            {"-- %%INSERT_APP_LIB_NAME%% --", "flippad"},
            {"-- %%INSERT_VERSION_NAME%% --", "3.0.0"},
            {"-- %%INSERT_VERSION_CODE%% --", "1"},
            {"<!-- %%INSERT_PERMISSIONS -->", "<uses-permission android:name=\"android.permission.RECORD_AUDIO\" />"},
            {"<!-- %%INSERT_FEATURES -->", "<uses-feature android:glEsVersion=\"0x00020000\" android:required=\"true\" />"},
        };
        for (const auto& [marker, value] : markers) {
            // sem o marcador o app fica sem o nome da biblioteca, sem as permissões (microfone) ou sem a versão
            QVERIFY2(xml.contains(marker), marker.constData());
            xml.replace(marker, value);
        }

        QString package, icon, libName;
        QXmlStreamReader reader(xml);
        while (!reader.atEnd()) {
            reader.readNext();
            if (!reader.isStartElement())
                continue;
            const QXmlStreamAttributes attrs = reader.attributes();
            if (reader.name() == QLatin1String("manifest")) {
                package = attrs.value(QLatin1String("package")).toString();
            } else if (reader.name() == QLatin1String("uses-sdk") && attrs.hasAttribute(QLatin1String("android:minSdkVersion"))) {
                QVERIFY(attrs.value(QLatin1String("android:minSdkVersion")).toInt() >= 23);
            } else if (reader.name() == QLatin1String("application")) {
                icon = attrs.value(QLatin1String("android:icon")).toString();
            } else if (reader.name() == QLatin1String("meta-data")
                       && attrs.value(QLatin1String("android:name")) == QLatin1String("android.app.lib_name")) {
                libName = attrs.value(QLatin1String("android:value")).toString();
            }
        }
        QVERIFY2(!reader.hasError(), qPrintable(reader.errorString()));
        QVERIFY2(!xml.contains("%%INSERT"), "marcador que o androiddeployqt não preenche");
        // O mesmo nome que os APKs já usavam (sem manifesto próprio o Qt gera org.qtproject.example.<alvo>).
        // Com um manifesto próprio o Qt 6.5 usa o package dele, e outro nome vira outro aplicativo no aparelho.
        QCOMPARE(package, QStringLiteral("org.qtproject.example.flippad"));
        QCOMPARE(icon, QStringLiteral("@mipmap/ic_launcher"));
        QCOMPARE(libName, QStringLiteral("flippad"));
    }

    // Todo @mipmap e @color citado pelo manifesto e pelos XML de res/ existe (o aapt2 recusa referência sem
    // recurso), os nomes de arquivo seguem a regra do Android e cada PNG tem o tamanho da sua densidade.
    void theAndroidIconResourcesExistAtEveryDensity()
    {
        const QRegularExpression validName(QStringLiteral("^[a-z0-9_]+\\.(png|xml)$"));
        const std::map<QString, double> scale{{QStringLiteral("mdpi"), 1.0}, {QStringLiteral("hdpi"), 1.5},
                                              {QStringLiteral("xhdpi"), 2.0}, {QStringLiteral("xxhdpi"), 3.0},
                                              {QStringLiteral("xxxhdpi"), 4.0}};
        std::set<QString> mipmaps, colors;
        QStringList xmlFiles{androidDir() + QStringLiteral("/AndroidManifest.xml")};
        int pngs = 0;
        QDirIterator it(androidDir() + QStringLiteral("/res"), QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QFileInfo fi(it.next());
            QVERIFY2(validName.match(fi.fileName()).hasMatch(), qPrintable(fi.filePath()));
            const QString dir = fi.dir().dirName();
            if (dir.startsWith(QLatin1String("mipmap-")))
                mipmaps.insert(fi.completeBaseName());
            if (fi.suffix() == QLatin1String("xml")) {
                xmlFiles << fi.filePath();
                continue;
            }
            const QString density = dir.mid(7);
            QVERIFY2(scale.count(density) == 1, qPrintable(fi.filePath()));
            const QImage img(fi.filePath());
            QVERIFY2(!img.isNull(), qPrintable(fi.filePath()));
            // 48 dp para o ícone e 108 dp para a frente do ícone adaptativo, vezes a escala da densidade
            const int base = fi.completeBaseName() == QLatin1String("ic_launcher_foreground") ? 108 : 48;
            const int side = qRound(base * scale.at(density));
            QCOMPARE(img.size(), QSize(side, side));
            ++pngs;
        }
        QCOMPARE(pngs, 10); // 5 densidades, cada uma com o ícone e a frente do ícone adaptativo

        for (const QString& path : std::as_const(xmlFiles)) {
            QXmlStreamReader reader(readFile(path));
            while (!reader.atEnd()) {
                reader.readNext();
                if (reader.isStartElement() && reader.name() == QLatin1String("color"))
                    colors.insert(reader.attributes().value(QLatin1String("name")).toString());
            }
            QVERIFY2(!reader.hasError(), qPrintable(path + QStringLiteral(": ") + reader.errorString()));
        }
        const QRegularExpression ref(QStringLiteral("@(mipmap|color|drawable)/(\\w+)"));
        int refs = 0;
        for (const QString& path : std::as_const(xmlFiles)) {
            QRegularExpressionMatchIterator matches = ref.globalMatch(QString::fromUtf8(readFile(path)));
            while (matches.hasNext()) {
                const QRegularExpressionMatch m = matches.next();
                const std::set<QString>& known = m.captured(1) == QLatin1String("color") ? colors : mipmaps;
                QVERIFY2(m.captured(1) != QLatin1String("drawable") && known.count(m.captured(2)) == 1,
                         qPrintable(path + QStringLiteral(": ") + m.captured(0)));
                ++refs;
            }
        }
        QVERIFY(refs >= 3); // o ícone no manifesto, o fundo e a frente do ícone adaptativo
    }
};

QTEST_MAIN(TstBrand)
#include "tst_brand.moc"
