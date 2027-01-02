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

QImage render(const SvgArt& art, int size, double reveal = 1.0, const QColor& background = Qt::white)
{
    QImage img(size, size, QImage::Format_ARGB32_Premultiplied);
    img.fill(background);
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

// Quadros da abertura para os testes (os quatro estilos de dez/2026).
struct SplashProbe {
    QSizeF size{400, 640};
    QRectF st = splashLayout(QSizeF(400, 640)).stage;
    QImage frame(double t, double progress, double finale, int style) const
    {
        QImage img(size.toSize(), QImage::Format_ARGB32_Premultiplied);
        QPainter p(&img);
        paintSplash(p, size, t, progress, finale, style);
        return img;
    }
    static int diff(const QImage& a, const QImage& b, const QRect& r, int tolerance = 0)
    {
        int n = 0;
        for (int y = std::max(0, r.top()); y <= std::min(a.height() - 1, r.bottom()); ++y)
            for (int x = std::max(0, r.left()); x <= std::min(a.width() - 1, r.right()); ++x) {
                const QColor ca = a.pixelColor(x, y), cb = b.pixelColor(x, y);
                n += std::abs(ca.red() - cb.red()) + std::abs(ca.green() - cb.green()) + std::abs(ca.blue() - cb.blue()) > tolerance;
            }
        return n;
    }
    QRect symbol() const { return QRectF(st.center() - QPointF(st.width() * 0.3, st.height() * 0.3), st.size() * 0.6).toRect(); }
    QRect outside() const { return QRect(0, 0, int(size.width()), int(st.top()) - 2); } // acima do caderno
    int yellow(const QImage& img, const QRect& r) const
    {
        int n = 0;
        for (int y = r.top(); y <= r.bottom(); ++y)
            for (int x = r.left(); x <= r.right(); ++x) {
                const QColor c = img.pixelColor(x, y);
                n += c.red() > 235 && c.green() > 192 && c.blue() < 100; // o amarelo da estrela, não o papel laranja
            }
        return n;
    }
};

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
                                 "logo-horizontal-fundo-escuro.svg", "logo-vertical.svg", "logo-vertical-fundo-escuro.svg", "icone-app.svg", "icone-app-cheio.svg",
                                 "icone-app-pequeno.svg", "ferramentas/lapis.svg", "ferramentas/borracha.svg", "ferramentas/mistura.svg",
                                 "ferramentas/paleta.svg", "ferramentas/conta-gotas.svg"}) {
            QString error;
            const SvgArt art = SvgArt::load(QStringLiteral(":/branding/") + QLatin1String(name), &error);
            QVERIFY2(!art.isNull(), qPrintable(QStringLiteral("%1: %2").arg(QLatin1String(name), error)));
            QVERIFY2(art.warnings().isEmpty(), qPrintable(art.warnings().join('\n')));
            // cada versão no fundo para o qual foi feita (a de fundo escuro tem letras claras)
            const QColor paper = QLatin1String(name).contains(QLatin1String("fundo-escuro")) ? QColor(0x2A, 0x2F, 0x45) : QColor(Qt::white);
            const int ink = inkPixels(render(art, 128, 1.0, paper), QRect(0, 0, 128, 128), paper);
            QVERIFY2(ink > 300, qPrintable(QStringLiteral("%1: %2").arg(QLatin1String(name)).arg(ink)));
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

    // Mega Update, Parte 3 (e as quatro aberturas de dez/2026): caderno, estrela, nome, tira de progresso, final
    void theSplashIsShortAndTheNameStaysLegibleAfterTheIntro()
    {
        QVERIFY(kSplashIntro > 0 && kSplashIntro + kSplashFinale <= 3.0); // não segura o aplicativo à toa
        for (const QSize size : {QSize(390, 844), QSize(1280, 720), QSize(800, 800), QSize(844, 390)}) {
            const QRect nameBand = splashLayout(QSizeF(size)).name.toAlignedRect();
            const int side = int(splashLayout(QSizeF(size)).stage.width());
            QVERIFY(QRect(QPoint(0, 0), size).contains(splashLayout(QSizeF(size)).bar.toAlignedRect()));
            for (int style = 0; style < kSplashStyleCount; ++style) {
                const auto check = [&](double t, double progress, double finale) {
                    QImage img(size, QImage::Format_ARGB32_Premultiplied);
                    QPainter p(&img);
                    paintSplash(p, QSizeF(size), t, progress, finale, style);
                    p.end();
                    const QColor bg = img.pixelColor(2, 2);
                    QVERIFY2(inkPixels(img, nameBand, bg, 60) > side * 3,
                             qPrintable(QStringLiteral("%1 t=%2 final=%3 (%4x%5): nome ilegível").arg(splashStyleName(style)).arg(t)
                                            .arg(finale).arg(size.width()).arg(size.height())));
                };
                for (double t = 1.3; t <= 4.0; t += 0.35)
                    check(t, t < 2 ? -1.0 : 0.5, 0.0);
                for (double f = 0.0; f <= 0.8; f += 0.2) // o final não cobre o nome
                    check(kSplashIntro + 1, 1.0, f);
            }
        }
    }

    // Dez/2026 (segunda leva): quatro aberturas no acabamento de papel do vídeo de referência; TODAS terminam na logo
    // oficial (branding/logo-simbolo.svg), peça por peça — com as sombras macias do papel, mas a mesma logo.
    void everyOpeningStyleEndsExactlyOnTheOfficialLogo()
    {
        const SplashProbe probe;
        QCOMPARE(kSplashStyleCount, 4);
        QCOMPARE(splashStyleName(SplashBrilho), QStringLiteral("Brilho"));
        QCOMPARE(splashStyleName(SplashDobradura), QStringLiteral("Dobradura"));
        const QSizeF size = probe.size;
        const QRectF st = probe.st;
        QImage empty = probe.frame(0.0, -1, 0, SplashBrilho); // o fundo (nada do caderno no instante zero) + a sombra na mesa
        {
            QPainter p(&empty);
            const SplashLayout l = splashLayout(size);
            p.drawImage(splashPieceRect(PieceShadow, l), renderSplashPiece(PieceShadow, l, 1.0));
        }
        QImage logo = empty;
        {
            QPainter p(&logo);
            p.setRenderHint(QPainter::Antialiasing);
            SvgArt::load(QStringLiteral(":/branding/logo-simbolo.svg")).paint(p, st);
        }
        const QRect whole = st.toAlignedRect().intersected(QRect(QPoint(0, 0), size.toSize()));
        for (int style = 0; style < kSplashStyleCount; ++style) {
            QCOMPARE(SplashProbe::diff(probe.frame(0.0, -1, 0, style), probe.frame(0.0, -1, 0, SplashBrilho), whole), 0);
            // no meio do final há papel voando fora do caderno (cada estilo no seu tempo); no fim, nada sobra fora dele
            const QImage last = probe.frame(kSplashIntro + 1, 1, 1.0, style);
            const QImage rest = probe.frame(kSplashIntro + 1, 1, 0.0, style);
            int flying = 0;
            for (double f : {0.45, 0.55, 0.65, 0.75})
                flying = std::max(flying, SplashProbe::diff(rest, probe.frame(kSplashIntro + 1, 1, f, style), probe.outside(), 40));
            QVERIFY2(flying > 50, qPrintable(splashStyleName(style)));
            QVERIFY2(SplashProbe::diff(rest, last, probe.outside()) < 20, qPrintable(splashStyleName(style)));
            int logoPixels = 0, differing = 0;
            for (int y = whole.top(); y <= whole.bottom(); ++y)
                for (int x = whole.left(); x <= whole.right(); ++x) {
                    const QRect px(x, y, 1, 1);
                    if (SplashProbe::diff(logo, empty, px, 90) == 0)
                        continue; // fundo
                    ++logoPixels;
                    differing += SplashProbe::diff(last, logo, px, 90);
                }
            QVERIFY(logoPixels > whole.width() * whole.height() / 3);
            QVERIFY2(differing < logoPixels / 25, qPrintable(QStringLiteral("%1: %2 de %3 px da logo diferentes")
                                                                 .arg(splashStyleName(style)).arg(differing).arg(logoPixels)));
        }
    }

    // Brilho = o vídeo 1000508599: a estrela balança e a orelha levanta enquanto espera; no final o canto ENROLA, as
    // tiras de papel estouram por trás do caderno, a estrela aperta os olhos e brilha.
    void brilhoFollowsTheReferenceVideo()
    {
        const SplashProbe probe;
        const QRectF st = probe.st;
        const QRect star = QRectF(st.left() + st.width() * 0.33, st.top() + st.height() * 0.3, st.width() * 0.34, st.height() * 0.34).toRect();
        const QRect corner = QRectF(st.left() + st.width() * 0.55, st.top() + st.height() * 0.58, st.width() * 0.25, st.height() * 0.25).toRect();
        const double w = kSplashIntro;
        QVERIFY(SplashProbe::diff(probe.frame(w + 0.01, -1, 0, SplashBrilho), probe.frame(w + 0.4, -1, 0, SplashBrilho), star, 30) > 100);
        QVERIFY(SplashProbe::diff(probe.frame(w + 0.01, -1, 0, SplashBrilho), probe.frame(w + 1.15, -1, 0, SplashBrilho), corner, 30) > 40);
        // o canto enrolando: muito papel claro novo no canto de baixo à direita
        const QImage rest = probe.frame(w + 1, 1, 0.0, SplashBrilho), curl = probe.frame(w + 1, 1, 0.3, SplashBrilho);
        QVERIFY(SplashProbe::diff(rest, curl, corner, 60) > corner.width() * corner.height() / 8);
        // as tiras estouram por trás do caderno, em volta dele (acima e dos lados)
        QVERIFY(SplashProbe::diff(rest, probe.frame(w + 1, 1, 0.45, SplashBrilho), probe.outside(), 40) > 300);
        // os olhos fechados de alegria no meio do final (o rosto muda) e o rosto da logo no fim
        const QRect face = QRectF(st.left() + st.width() * 0.42, st.top() + st.height() * 0.4, st.width() * 0.18, st.height() * 0.1).toRect();
        QVERIFY(SplashProbe::diff(rest, probe.frame(w + 1, 1, 0.6, SplashBrilho), face, 60) > 10);
        // o brilho: cunhas e agulhas em volta da estrela, depois do estouro
        QVERIFY(SplashProbe::diff(rest, probe.frame(w + 1, 1, 0.7, SplashBrilho), star.adjusted(-20, -20, 20, 20), 50) > 60);
    }

    // Folheando: o caderno chega, duas folhas viram (folheada) e, esperando, é um flipbook (a estrela pula de folha em folha).
    void folheandoIsAFlipbook()
    {
        const SplashProbe probe;
        const QRectF st = probe.st;
        const double rest = kSplashIntro + 0.01;
        const double nextPage = kSplashIntro + kSplashFlipTime + 0.02;
        QVERIFY(SplashProbe::diff(probe.frame(rest, -1, 0, SplashFolheando), probe.frame(nextPage, -1, 0, SplashFolheando), probe.symbol()) > 200);
        // no meio da virada, a folha passa por cima da espiral (aparece papel acima do caderno)
        const QRect above(int(st.left()), 0, int(st.width()), int(st.top()));
        const double midFlip = kSplashIntro + kSplashFlipPeriod + kSplashFlipTime * 0.62;
        QVERIFY(SplashProbe::diff(probe.frame(rest, -1, 0, SplashFolheando), probe.frame(midFlip, -1, 0, SplashFolheando), above) > 200);
        // a folheada da entrada: antes dela, a folha de cima não tem estrela; depois, tem
        QCOMPARE(probe.yellow(probe.frame(0.45, -1, 0, SplashFolheando), probe.symbol()), 0);
        QVERIFY(probe.yellow(probe.frame(kSplashIntro, -1, 0, SplashFolheando), probe.symbol()) > probe.symbol().width() * probe.symbol().height() / 20);
    }

    // Capa: o caderno chega FECHADO (capa de cartão escuro) e a capa vira; depois a folha clara e a estrela aparecem.
    void capaArrivesClosedAndTheCoverFlips()
    {
        const SplashProbe probe;
        const QRect symbol = probe.symbol();
        const auto darkness = [&](const QImage& img) {
            int n = 0;
            for (int y = symbol.top(); y <= symbol.bottom(); y += 2)
                for (int x = symbol.left(); x <= symbol.right(); x += 2)
                    n += img.pixelColor(x, y).lightness() < 90;
            return n;
        };
        QVERIFY(darkness(probe.frame(0.4, -1, 0, SplashCapa)) > darkness(probe.frame(1.0, -1, 0, SplashCapa)) * 2 + 50);
        QVERIFY(probe.yellow(probe.frame(1.0, -1, 0, SplashCapa), symbol) > symbol.width() * symbol.height() / 20);
        // esperando, a estrela dá um pulinho de vez em quando
        const double w = kSplashIntro;
        QVERIFY(SplashProbe::diff(probe.frame(w + 0.01, -1, 0, SplashCapa), probe.frame(w + 0.3, -1, 0, SplashCapa), symbol, 30) > 100);
    }

    // Dobradura: triângulos de papel montam a estrela; esperando, ela gira em 3D (de lado, fica fina).
    void dobraduraBuildsTheStarFromPaperTriangles()
    {
        const SplashProbe probe;
        const QRect symbol = probe.symbol();
        QCOMPARE(probe.yellow(probe.frame(0.55, -1, 0, SplashDobradura), symbol), 0);
        const int whole = probe.yellow(probe.frame(kSplashIntro, -1, 0, SplashDobradura), symbol);
        QVERIFY(whole > symbol.width() * symbol.height() / 20);
        // no meio do giro (a estrela de lado) há bem menos amarelo que com ela de frente
        const double side = kSplashIntro + 1.3 + 0.7 * 0.25;
        int least = whole;
        for (double t = side - 0.12; t <= side + 0.12; t += 0.02)
            least = std::min(least, probe.yellow(probe.frame(t, -1, 0, SplashDobradura), symbol));
        QVERIFY2(least < whole / 2, qPrintable(QStringLiteral("%1 de %2").arg(least).arg(whole)));
    }

    void theSplashMovesPiecesWithoutRepaintingThem()
    {
        // cada peça é uma imagem pintada uma vez; um quadro é só uma lista de peças com transformação e opacidade
        const SplashLayout l = splashLayout(QSizeF(390, 844));
        for (int piece = 0; piece < kSplashPieceCount; ++piece) {
            const QImage img = renderSplashPiece(piece, l, 2.0);
            QVERIFY2(!img.isNull() && img.width() >= 2, qPrintable(QStringLiteral("peça %1").arg(piece)));
            QCOMPARE(img.devicePixelRatio(), 2.0);
            QVERIFY(splashPieceRect(piece, l).width() > 1);
        }
        for (int style = 0; style < kSplashStyleCount; ++style) {
            // os mesmos (t, progresso, final) dão sempre o mesmo quadro
            for (double t : {0.3, 0.8, 1.2, 2.4}) {
                const auto a = splashSprites(l, t, -1, 0, style), b = splashSprites(l, t, -1, 0, style);
                QCOMPARE(a.size(), b.size());
                for (size_t i = 0; i < a.size(); ++i) {
                    QCOMPARE(a[i].piece, b[i].piece);
                    QCOMPARE(a[i].transform, b[i].transform);
                }
            }
            // poucas peças por quadro (barato para a GPU de qualquer celular)
            for (double t = 0; t < 6; t += 0.05)
                QVERIFY2(splashSprites(l, t, -1, 0, style).size() < 40, qPrintable(splashStyleName(style)));
            for (double f = 0; f <= 1; f += 0.025)
                QVERIFY2(splashSprites(l, kSplashIntro + 1, 1, f, style).size() < 60, qPrintable(splashStyleName(style)));
        }
        QCOMPARE(splashCaption(-1), QStringLiteral("Montando o ateliê…"));
        QCOMPARE(splashCaption(0.4), QStringLiteral("Preparando seus projetos… 40%"));
        QCOMPARE(splashCaption(1.0), QStringLiteral("Tudo pronto!"));
    }

    void theProgressStripIsMeasuredOrIndeterminateNeverFaked()
    {
        const QSizeF size(420, 720);
        const auto frame = [&](double t, double progress) {
            QImage img(size.toSize(), QImage::Format_ARGB32_Premultiplied);
            QPainter p(&img);
            paintSplash(p, size, t, progress, 0.0);
            return img;
        };
        const QRect bar = splashLayout(size).bar.adjusted(-4, -4, 4, 4).toAlignedRect();
        // medido: o mesmo progresso dá a mesma tira em qualquer instante (não "anda sozinha"), e mais progresso, mais tira
        QCOMPARE(frame(2.0, 0.4).copy(bar), frame(2.7, 0.4).copy(bar));
        QVERIFY(frame(2.0, 0.2).copy(bar) != frame(2.0, 0.9).copy(bar));
        const auto yellow = [&](const QImage& img) {
            int n = 0;
            for (int x = bar.left(); x <= bar.right(); ++x) {
                const QColor c = img.pixelColor(x, bar.center().y());
                n += c.red() > 200 && c.green() > 170 && c.blue() < 120;
            }
            return n;
        };
        QVERIFY(yellow(frame(2.0, 0.9)) > yellow(frame(2.0, 0.3)) + bar.width() / 3);
        // indeterminado: a tira se mexe com o tempo, mas não enche
        QVERIFY(frame(3.0, -1).copy(bar) != frame(3.4, -1).copy(bar));
        QVERIFY(yellow(frame(3.0, -1)) < bar.width() / 3);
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
