// Ferramenta da MARCA (desenvolvimento): gera os ícones de cada plataforma a partir dos SVGs de branding/ e monta uma
// folha de prova para conferir a logo em vários tamanhos. Usa o mesmo desenho (SvgArt) que o aplicativo usa na tela.
//
//   flippad_marca --icones <raiz do repositório>   regrava branding/gerado/, android/res/ e ios/Assets.xcassets/
//   flippad_marca --prova <arquivo.png>            folha de prova (ícones, logos, ferramentas e o "desenhar à mão")
#include <QCommandLineParser>
#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <algorithm>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QPainterPath>
#include <QSaveFile>
#include <QTextStream>

#include <cstdio>

#include "brand/SplashScenes.h"
#include "brand/Textures.h"
#include "brand/SvgArt.h"

#include <QElapsedTimer>

using flippad::brand::SvgArt;

namespace {

SvgArt art(const QString& name)
{
    QString error;
    SvgArt a = SvgArt::load(QStringLiteral(":/branding/") + name, &error);
    if (a.isNull())
        std::fprintf(stderr, "erro: %s: %s\n", qPrintable(name), qPrintable(error));
    for (const QString& w : a.warnings())
        std::fprintf(stderr, "aviso: %s: %s\n", qPrintable(name), qPrintable(w));
    return a;
}

QImage render(const SvgArt& a, int size, bool opaque = false)
{
    QImage img(size, size, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    a.paint(p, QRectF(0, 0, size, size));
    p.end();
    if (opaque) // iOS rejeita ícone com canal alfa
        return img.convertToFormat(QImage::Format_RGB32);
    return img;
}

bool savePng(const QImage& img, const QString& path)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly) || !img.save(&f, "PNG") || !f.commit()) {
        std::fprintf(stderr, "erro ao gravar %s\n", qPrintable(path));
        return false;
    }
    return true;
}

bool saveText(const QString& path, const QByteArray& data)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(data) == data.size() && f.commit();
}

// .ico com várias resoluções (cada uma guardada como PNG: aceito pelo Windows desde o Vista).
bool saveIco(const QVector<QImage>& images, const QString& path)
{
    QVector<QByteArray> pngs;
    for (const QImage& img : images) {
        QByteArray data;
        QBuffer buffer(&data);
        buffer.open(QIODevice::WriteOnly);
        img.save(&buffer, "PNG");
        pngs.push_back(data);
    }
    QByteArray out;
    const auto u16 = [&out](quint16 v) { out.append(char(v & 0xFF)).append(char(v >> 8)); };
    const auto u32 = [&out](quint32 v) { for (int k = 0; k < 4; ++k) out.append(char((v >> (8 * k)) & 0xFF)); };
    u16(0);
    u16(1);
    u16(quint16(images.size()));
    quint32 offset = 6 + 16 * quint32(images.size());
    for (int k = 0; k < images.size(); ++k) {
        const int s = images[k].width();
        out.append(char(s >= 256 ? 0 : s)).append(char(s >= 256 ? 0 : s)).append(char(0)).append(char(0));
        u16(1);
        u16(32);
        u32(quint32(pngs[k].size()));
        u32(offset);
        offset += quint32(pngs[k].size());
    }
    for (const QByteArray& png : pngs)
        out.append(png);
    return saveText(path, out);
}

int writeIcons(const QString& root)
{
    const SvgArt icon = art(QStringLiteral("icone-app.svg"));
    const SvgArt small = art(QStringLiteral("icone-app-pequeno.svg"));
    const SvgArt full = art(QStringLiteral("icone-app-cheio.svg"));
    const SvgArt symbol = art(QStringLiteral("logo-simbolo.svg"));
    if (icon.isNull() || small.isNull() || full.isNull() || symbol.isNull())
        return 1;
    const auto pick = [&](int size) -> const SvgArt& { return size <= 32 ? small : icon; };
    bool ok = true;
    // Windows
    QVector<QImage> ico;
    for (int s : {16, 24, 32, 48, 64, 128, 256})
        ico.push_back(render(pick(s), s));
    ok &= saveIco(ico, root + QStringLiteral("/branding/gerado/windows/flippad.ico"));
    // Linux (tema hicolor) + o SVG escalável
    for (int s : {16, 22, 24, 32, 48, 64, 128, 256, 512})
        ok &= savePng(render(pick(s), s), root + QStringLiteral("/branding/gerado/linux/hicolor/%1x%1/apps/flippad.png").arg(s));
    QFile::remove(root + QStringLiteral("/branding/gerado/linux/hicolor/scalable/apps/flippad.svg"));
    QDir().mkpath(root + QStringLiteral("/branding/gerado/linux/hicolor/scalable/apps"));
    ok &= QFile::copy(root + QStringLiteral("/branding/icone-app.svg"), root + QStringLiteral("/branding/gerado/linux/hicolor/scalable/apps/flippad.svg"));
    // Android: ícone tradicional (48 dp) e adaptativo (camada da frente 108 dp sobre o fundo laranja)
    const struct { const char* dir; int legacy; int adaptive; } densities[] = {
        {"mdpi", 48, 108}, {"hdpi", 72, 162}, {"xhdpi", 96, 216}, {"xxhdpi", 144, 324}, {"xxxhdpi", 192, 432}};
    for (const auto& d : densities) {
        const QString dir = root + QStringLiteral("/android/res/mipmap-%1/").arg(QLatin1String(d.dir));
        ok &= savePng(render(icon, d.legacy), dir + QStringLiteral("ic_launcher.png"));
        // a área segura do ícone adaptativo é o círculo central de 66 dp: o símbolo ocupa ~60% da camada
        QImage fg(d.adaptive, d.adaptive, QImage::Format_ARGB32_Premultiplied);
        fg.fill(Qt::transparent);
        QPainter p(&fg);
        const double side = d.adaptive * 0.62;
        symbol.paint(p, QRectF((d.adaptive - side) / 2, (d.adaptive - side) / 2, side, side));
        p.end();
        ok &= savePng(fg, dir + QStringLiteral("ic_launcher_foreground.png"));
    }
    ok &= saveText(root + QStringLiteral("/android/res/mipmap-anydpi-v26/ic_launcher.xml"),
                   "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n"
                   "<!-- Gerado por flippad_marca (branding/LEIAME.md). -->\n"
                   "<adaptive-icon xmlns:android=\"http://schemas.android.com/apk/res/android\">\n"
                   "    <background android:drawable=\"@color/ic_launcher_background\"/>\n"
                   "    <foreground android:drawable=\"@mipmap/ic_launcher_foreground\"/>\n"
                   "</adaptive-icon>\n");
    ok &= saveText(root + QStringLiteral("/android/res/values/ic_launcher_background.xml"),
                   "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n"
                   "<!-- Gerado por flippad_marca: a cor de fundo do ícone (laranja da marca). -->\n"
                   "<resources>\n    <color name=\"ic_launcher_background\">#FF9F1C</color>\n</resources>\n");
    // iOS: um ícone de 1024 px sem transparência (o Xcode 14+ gera os outros tamanhos)
    ok &= savePng(render(full, 1024, true), root + QStringLiteral("/ios/Assets.xcassets/AppIcon.appiconset/icone-1024.png"));
    const QJsonObject image{{"filename", "icone-1024.png"}, {"idiom", "universal"}, {"platform", "ios"}, {"size", "1024x1024"}};
    const QJsonObject info{{"author", "flippad_marca"}, {"version", 1}};
    ok &= saveText(root + QStringLiteral("/ios/Assets.xcassets/AppIcon.appiconset/Contents.json"),
                   QJsonDocument(QJsonObject{{"images", QJsonArray{image}}, {"info", info}}).toJson());
    ok &= saveText(root + QStringLiteral("/ios/Assets.xcassets/Contents.json"), QJsonDocument(QJsonObject{{"info", info}}).toJson());
    std::printf(ok ? "ícones gerados\n" : "houve erros\n");
    return ok ? 0 : 1;
}

int writeProof(const QString& out)
{
    QImage sheet(1800, 1500, QImage::Format_ARGB32_Premultiplied);
    sheet.fill(QColor(0xF7, 0xF0, 0xE0));
    QPainter p(&sheet);
    p.setRenderHint(QPainter::Antialiasing, true);
    int x = 20;
    for (int s : {512, 128, 64, 48, 32, 24, 16}) {
        const SvgArt& a = s <= 32 ? art(QStringLiteral("icone-app-pequeno.svg")) : art(QStringLiteral("icone-app.svg"));
        p.drawImage(x, 20, render(a, s));
        x += s + 16;
    }
    p.drawImage(1240, 20, render(art(QStringLiteral("icone-app-cheio.svg")), 256));
    const QImage round = render(art(QStringLiteral("icone-app-cheio.svg")), 256);
    { // como o Android/iOS mostram (máscara redonda)
        QPainterPath clip;
        clip.addEllipse(QRectF(1510, 20, 256, 256));
        p.save();
        p.setClipPath(clip);
        p.drawImage(1510, 20, round);
        p.restore();
    }
    art(QStringLiteral("logo-horizontal.svg")).paint(p, QRectF(20, 560, 700, 180));
    art(QStringLiteral("logo-horizontal.svg")).paint(p, QRectF(20, 760, 230, 60));
    art(QStringLiteral("logo-nome.svg")).paint(p, QRectF(260, 760, 230, 60));
    art(QStringLiteral("logo-vertical.svg")).paint(p, QRectF(760, 300, 560, 560));
    // fundo escuro (abertura "no espaço")
    p.fillRect(QRectF(1340, 300, 440, 560), QColor(0x1B, 0x22, 0x44));
    art(QStringLiteral("logo-vertical.svg")).paint(p, QRectF(1360, 340, 400, 480));
    // o "desenhar à mão" (reveal)
    for (int k = 0; k < 6; ++k)
        art(QStringLiteral("logo-vertical.svg")).paint(p, QRectF(20 + k * 290, 880, 270, 270), (k + 1) / 6.0);
    // ferramentas em 128 e 40 px
    int tx = 20;
    for (const char* name : {"lapis", "borracha", "mistura", "paleta", "conta-gotas"}) {
        const SvgArt a = art(QStringLiteral("ferramentas/%1.svg").arg(QLatin1String(name)));
        a.paint(p, QRectF(tx, 1180, 128, 128));
        a.paint(p, QRectF(tx + 44, 1320, 40, 40));
        tx += 160;
    }
    p.end();
    return sheet.save(out) ? 0 : 1;
}

int writeSplashSheet(const QString& out, bool landscape, int only)
{
    using namespace flippad::brand;
    // As aberturas "Montando o ateliê" (dez/2026), um estilo por bloco de 3 linhas. 1ª linha: a entrada (progresso
    // indeterminado); 2ª: a espera (2 s) com o progresso medido; 3ª: o final, terminando na logo.
    const QSize cell = landscape ? QSize(400, 240) : QSize(240, 400);
    const int cols = 6;
    const int first = only >= 0 ? only : 0, last = only >= 0 ? only : kSplashStyleCount - 1;
    const int rows = 3 * (last - first + 1);
    QImage sheet(cell.width() * cols, cell.height() * rows, QImage::Format_ARGB32_Premultiplied);
    sheet.fill(Qt::white);
    QPainter p(&sheet);
    for (int style = first; style <= last; ++style) {
        for (int row = 0; row < 3; ++row) {
            for (int c = 0; c < cols; ++c) {
                const double x = (c + 0.5) / cols;
                p.save();
                p.translate(c * cell.width(), (3 * (style - first) + row) * cell.height());
                p.setClipRect(QRect(QPoint(0, 0), cell));
                if (row == 0)
                    paintSplash(p, QSizeF(cell), kSplashIntro * x, -1.0, 0.0, style);
                else if (row == 1)
                    paintSplash(p, QSizeF(cell), kSplashIntro + 2.0 * x, x, 0.0, style);
                else
                    paintSplash(p, QSizeF(cell), kSplashIntro + 2, 1.0, (c + 1.0) / cols, style);
                if (row == 0 && c == 0) {
                    p.setPen(QColor(40, 30, 20));
                    p.drawText(QRectF(6, 4, cell.width() - 12, 18), Qt::AlignLeft, splashStyleName(style));
                }
                p.restore();
            }
        }
    }
    p.end();
    return sheet.save(out) ? 0 : 1;
}

int measureSplash()
{
    using namespace flippad::brand;
    for (int style = 0; style < kSplashStyleCount; ++style)
    for (const QSize size : {QSize(1080, 1920), QSize(1920, 1080), QSize(390, 844)}) {
        QImage img(size, QImage::Format_ARGB32_Premultiplied);
        QVector<double> ms;
        const double total = kSplashIntro + 1.0 + kSplashFinale;
        for (int f = 0; f < int(total * 30); ++f) {
            const double t = f / 30.0;
            const double finale = std::clamp((t - kSplashIntro - 1.0) / kSplashFinale, 0.0, 1.0);
            QElapsedTimer timer;
            timer.start();
            QPainter p(&img);
            paintSplash(p, QSizeF(size), t, f % 2 ? -1.0 : t / total, finale, style);
            p.end();
            ms.push_back(timer.nsecsElapsed() / 1e6);
        }
        std::sort(ms.begin(), ms.end());
        std::printf("%-9s %4dx%-4d abertura quadros=%3d p50=%6.2f ms p95=%6.2f ms max=%6.2f ms\n",
                    qPrintable(splashStyleName(style)), size.width(), size.height(), int(ms.size()), ms[ms.size() / 2],
                    ms[int(ms.size() * 0.95)], ms.last());
    }
    return 0;
}

// Custo do fundo do canvas por repintura: o antigo (cor + hachura) contra o do ateliê (mesa + papel + sombra + moldura).
int measureCanvasBackground()
{
    using namespace flippad::brand;
    const QColor tableLight(0xD9, 0xB9, 0x8E), tableDark(0xB0, 0x82, 0x51), paper(0xF1, 0xE8, 0xD2);
    for (const QSize size : {QSize(1280, 720), QSize(1920, 1080), QSize(2560, 1600)}) {
        QImage img(size, QImage::Format_ARGB32_Premultiplied);
        const QRectF all(QPointF(0, 0), QSizeF(size));
        const QPolygonF sheet(QRectF(size.width() * 0.1, size.height() * 0.1, size.width() * 0.8, size.height() * 0.8));
        const QRectF stageRect(size.width() * 0.3, size.height() * 0.3, size.width() * 0.4, size.height() * 0.4);
        const auto run = [&](bool atelier) {
            QVector<double> ms;
            for (int k = 0; k < 120; ++k) {
                QElapsedTimer t;
                t.start();
                QPainter p(&img);
                if (!atelier) {
                    p.fillRect(all, QColor(0xDD, 0xD3, 0xB6));
                    p.fillRect(all, QBrush(QColor(0xCB, 0xBF, 0x9C), Qt::BDiagPattern));
                    p.setPen(Qt::NoPen);
                    p.setBrush(QColor(0xEC, 0xE4, 0xCC));
                    p.drawPolygon(sheet);
                    p.setRenderHint(QPainter::Antialiasing, true);
                    p.setBrush(Qt::NoBrush);
                    p.setPen(QPen(QColor(0x2F, 0x8B, 0xFF), 3));
                    p.drawRect(stageRect.adjusted(-1.5, -1.5, 1.5, 1.5));
                } else {
                    p.fillRect(all, QBrush(sharedTexture(QStringLiteral("madeira"), tableLight, tableDark, 0.85)));
                    p.setPen(Qt::NoPen);
                    p.setBrush(QColor(0x3A, 0x26, 0x10, 34));
                    p.drawPolygon(sheet.translated(0, 3));
                    p.setBrush(QBrush(sharedTexture(QStringLiteral("papel"), paper, paper, 1.0)));
                    p.drawPolygon(sheet);
                    p.setRenderHint(QPainter::Antialiasing, true);
                    QPainterPath outer, inner;
                    outer.addRect(stageRect.adjusted(-11, -11, 11, 11));
                    inner.addRect(stageRect);
                    p.fillPath(outer.translated(0, 3).subtracted(inner), QColor(0x3A, 0x26, 0x10, 46));
                    p.fillPath(outer.subtracted(inner), QBrush(sharedTexture(QStringLiteral("madeira"), QColor(0xEC, 0xD2, 0xA6), QColor(0xC8, 0x9E, 0x66), 0.7)));
                    p.setPen(QPen(QColor(0x7A, 0x55, 0x2E), 1.4));
                    p.drawRect(stageRect.adjusted(-11, -11, 11, 11));
                }
                p.end();
                if (k > 0) // o primeiro gera e guarda as texturas
                    ms.push_back(t.nsecsElapsed() / 1e6);
            }
            std::sort(ms.begin(), ms.end());
            return std::pair<double, double>(ms[ms.size() / 2], ms[int(ms.size() * 0.95)]);
        };
        const auto before = run(false);
        const auto after = run(true);
        std::printf("%4dx%-4d fundo antigo p50=%5.2f p95=%5.2f ms | ateliê p50=%5.2f p95=%5.2f ms\n", size.width(), size.height(),
                    before.first, before.second, after.first, after.second);
    }
    return 0;
}

} // namespace

int main(int argc, char* argv[])
{
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Ícones e folha de prova da marca FlipPad"));
    parser.addHelpOption();
    parser.addOption({"icones", "regrava os ícones das plataformas a partir de branding/", "raiz do repositório"});
    parser.addOption({"prova", "grava uma folha de prova da marca", "arquivo.png"});
    parser.addOption({"aberturas", "grava as aberturas em vários instantes (retrato)", "arquivo.png"});
    parser.addOption({"estilo", "só um estilo de abertura: 0 Brilho, 1 Folheando, 2 Capa, 3 Dobradura", "n", "-1"});
    parser.addOption({"aberturas-paisagem", "o mesmo, em paisagem", "arquivo.png"});
    parser.addOption({"medir-aberturas", "mede o tempo de desenho de cada quadro das aberturas"});
    parser.addOption({"medir-mesa", "mede o custo do fundo do canvas (antigo x ateliê) por repintura"});
    parser.addOption({"quadro", "grava UM quadro da abertura (com --tamanho e --instante)", "arquivo"});
    parser.addOption({"tamanho", "tamanho do quadro (LxA)", "LxA", "1100x687"});
    parser.addOption({"instante", "t[:progresso[:final]] da abertura (ex.: 2.6:1:0.45)", "t", "2.6:1:0.45"});
    parser.process(app);
    if (parser.isSet("quadro")) { // ex.: a imagem do README (o sol de tiras do final)
        const QStringList wh = parser.value("tamanho").split(u'x');
        const QStringList at = parser.value("instante").split(u':');
        const QSize size(wh.value(0).toInt(), wh.value(1).toInt());
        if (size.width() < 8 || size.height() < 8)
            return 2;
        QImage img(size, QImage::Format_ARGB32_Premultiplied);
        QPainter p(&img);
        flippad::brand::paintSplash(p, QSizeF(size), at.value(0, QStringLiteral("2.6")).toDouble(),
                                    at.value(1, QStringLiteral("1")).toDouble(), at.value(2, QStringLiteral("0")).toDouble(),
                                    std::max(0, parser.value("estilo").toInt()));
        p.end();
        return img.save(parser.value("quadro")) ? 0 : 1;
    }
    if (parser.isSet("icones"))
        return writeIcons(QDir(parser.value("icones")).absolutePath());
    if (parser.isSet("prova"))
        return writeProof(parser.value("prova"));
    if (parser.isSet("aberturas"))
        return writeSplashSheet(parser.value("aberturas"), false, parser.value("estilo").toInt());
    if (parser.isSet("aberturas-paisagem"))
        return writeSplashSheet(parser.value("aberturas-paisagem"), true, parser.value("estilo").toInt());
    if (parser.isSet("medir-aberturas"))
        return measureSplash();
    if (parser.isSet("medir-mesa"))
        return measureCanvasBackground();
    parser.showHelp(1);
}
