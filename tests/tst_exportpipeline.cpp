// V.3 fase 8 — motor de exportação SEM FFmpeg: plano One Shot/Ping Pong, tamanhos, durações do GIF, paleta e dithering,
// codificador GIF/LZW, formatos de imagem, transparência, pipeline (fila, progresso, cancelamento, validação, finalização
// atômica e recuperação de erros) com um backend de vídeo FALSO que registra o que recebeu e pode falhar de propósito.
#include <atomic>
#include <algorithm>
#include <numeric>
#include <thread>

#include <QBuffer>
#include <QDir>
#include <QImageReader>
#include <QTemporaryDir>
#include <QtTest>

#include "ExportFixtures.h"
#include "drawing/Paper.h"
#include "export/ExportPipeline.h"
#include "export/GifEncoder.h"
#include "export/ImageEncoders.h"
#include "media/GifImport.h"
#include "media/TgaDecoder.h"

using namespace flippad;
using namespace flippad::testing;

namespace {

// Backend de vídeo falso: guarda os quadros (identificados pela cor do bloco de cada quadro) e o áudio recebidos.
struct FakeLog {
    QList<QImage> frames;
    std::vector<qint16> audio;
    VideoEncodeParams params;
    bool finished = false;
    bool aborted = false;
};

class FakeWriter : public MediaWriter {
public:
    FakeWriter(FakeLog* log, int failAtFrame) : log_(log), failAt_(failAtFrame) {}
    bool open(const VideoEncodeParams& p, QString*) override
    {
        log_->params = p;
        QFile f(p.path);
        return f.open(QIODevice::WriteOnly) && f.write("fake") == 4;
    }
    bool writeVideo(const QImage& frame, QString* error) override
    {
        if (int(log_->frames.size()) == failAt_) {
            *error = QStringLiteral("disco cheio (simulado)");
            return false;
        }
        log_->frames << frame;
        return true;
    }
    bool writeAudio(const qint16* d, qint64 frames, QString*) override
    {
        log_->audio.insert(log_->audio.end(), d, d + frames * 2);
        return true;
    }
    bool finish(QString*) override
    {
        log_->finished = true;
        return true;
    }
    void abort() override { log_->aborted = true; }

private:
    FakeLog* log_;
    int failAt_;
};

class FakeBackend : public MediaBackend {
public:
    FakeLog log;
    int failAtFrame = -1;
    int probeFrameDelta = 0; // != 0: a "releitura" encontra outra contagem de quadros
    FakeBackend()
    {
        caps_.backend = QStringLiteral("falso");
        caps_.video = {{VideoCodec::H264, QStringLiteral("fake264"), QStringLiteral("H.264 (falso)"), false, false, {}},
                       {VideoCodec::ProRes, QStringLiteral("fakeprores"), QStringLiteral("ProRes (falso)"), false, true,
                        {ProResProfile::Hq, ProResProfile::P4444}}};
        caps_.containers = {VideoContainer::Mp4, VideoContainer::Mov};
        caps_.combos = {{VideoContainer::Mp4, VideoCodec::H264}, {VideoContainer::Mov, VideoCodec::H264}, {VideoContainer::Mov, VideoCodec::ProRes}};
        caps_.aac = caps_.pcm = true;
        // o "muxer" falso aceita PCM no MP4 (o do FFmpeg 6.1 aceita com ressalvas): quem recusa é a política do FlipPad
        caps_.audioCombos = {{VideoContainer::Mp4, AudioCodec::Aac}, {VideoContainer::Mp4, AudioCodec::Pcm}, {VideoContainer::Mov, AudioCodec::Aac},
                             {VideoContainer::Mov, AudioCodec::Pcm}};
    }
    const MediaCapabilities& capabilities() override { return caps_; }
    std::unique_ptr<MediaWriter> createWriter() override { return std::make_unique<FakeWriter>(&log, failAtFrame); }
    MediaProbe probe(const QString&) override
    {
        MediaProbe p;
        p.ok = true;
        p.videoCodec = log.params.codec == VideoCodec::ProRes ? QStringLiteral("prores") : QStringLiteral("h264");
        p.size = log.params.size;
        p.fps = log.params.fps;
        p.alpha = log.params.alpha;
        p.videoFrames = log.frames.size() + probeFrameDelta;
        if (log.params.audio != AudioCodec::None) {
            p.audioCodec = QStringLiteral("aac");
            p.audioSeconds = double(log.audio.size() / 2) / 48000.0;
        }
        return p;
    }
    std::optional<media::PcmAudio> decodeAudio(const QByteArray&, qint64, QString* error, const std::atomic<bool>*) override
    {
        *error = QStringLiteral("sem decodificador");
        return std::nullopt;
    }

private:
    MediaCapabilities caps_;
};

// Qual quadro do projeto está na imagem: o bloco de cor do quadro i fica em x = 8 + 24*i (escala 1:1).
int frameIn(const QImage& img, int frames, double scale = 1.0)
{
    for (int i = 0; i < frames; ++i) {
        const QPoint p(int((8 + 24 * i + 8) * scale), int(16 * scale));
        if (p.x() < img.width() && colorDistance(img.pixel(p), frameColor(i).rgb()) < 40 && qAlpha(img.pixel(p)) > 200)
            return i;
    }
    return -1;
}

QStringList leftovers(const QString& dir)
{
    return QDir(dir).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot);
}

ExportJob jobFor(const ExportDoc& d, const ExportSettings& s, const QString& target)
{
    ExportJob j;
    j.snapshot = d.snapshot();
    j.settings = s;
    j.target = target;
    return j;
}

} // namespace

class TstExportPipeline : public QObject {
    Q_OBJECT
private slots:
    // ------------------------------------------------------------ plano
    void oneShotPlaysEveryFrameOnceKeepingHolds()
    {
        const QList<PlanStep> plan = buildPlan({1, 3, 2}, ExportPlayback::OneShot, false);
        QCOMPARE(plan, (QList<PlanStep>{{0, 1, false}, {1, 3, false}, {2, 2, false}}));
        QCOMPARE(planTicks(plan), 6);
    }

    void pingPongGoesBackWithoutRepeatingTheEndFrames()
    {
        // laço (GIF repetindo): 0 1 2 3 | 2 1  — nem o 3 nem o 0 se repetem na costura
        const QList<PlanStep> loop = buildPlan({1, 1, 1, 1}, ExportPlayback::PingPong, true);
        QList<int> order;
        for (const PlanStep& s : loop)
            order << s.frame;
        QCOMPARE(order, (QList<int>{0, 1, 2, 3, 2, 1}));
        QVERIFY(loop[4].reversed && !loop[3].reversed);
        // sem laço (vídeo, sequência): termina no quadro inicial — 0 1 2 3 2 1 0
        order.clear();
        for (const PlanStep& s : buildPlan({1, 1, 1, 1}, ExportPlayback::PingPong, false))
            order << s.frame;
        QCOMPARE(order, (QList<int>{0, 1, 2, 3, 2, 1, 0}));
        // as exposições valem também na volta
        const QList<PlanStep> held = buildPlan({2, 1, 3}, ExportPlayback::PingPong, false);
        QCOMPARE(held, (QList<PlanStep>{{0, 2, false}, {1, 1, false}, {2, 3, false}, {1, 1, true}, {0, 2, true}}));
        // extremos: 1 quadro = só ele; 2 quadros em laço = 0 1
        QCOMPARE(buildPlan({4}, ExportPlayback::PingPong, true).size(), 1);
        QCOMPARE(buildPlan({1, 1}, ExportPlayback::PingPong, true).size(), 2);
        QCOMPARE(buildPlan({1, 1}, ExportPlayback::PingPong, false).size(), 3);
    }

    // ------------------------------------------------------------ tamanhos
    void presetsFixTheShortSideAndKeepTheDocumentProportion()
    {
        const QSize wide(960, 540), tall(540, 960), odd(1001, 333);
        QCOMPARE(exportSize(wide, {ResolutionPreset::Document, 0, 0}, false), wide);
        QCOMPARE(exportSize(wide, {ResolutionPreset::P480, 0, 0}, true), QSize(854, 480));
        QCOMPARE(exportSize(wide, {ResolutionPreset::P720, 0, 0}, true), QSize(1280, 720));
        QCOMPARE(exportSize(wide, {ResolutionPreset::P1080, 0, 0}, true), QSize(1920, 1080));
        QCOMPARE(exportSize(wide, {ResolutionPreset::P2160, 0, 0}, true), QSize(3840, 2160));
        QCOMPARE(exportSize(tall, {ResolutionPreset::P1080, 0, 0}, true), QSize(1080, 1920)); // em pé: lado menor = 1080
        // personalizada: largura OU altura; a outra pela proporção
        QCOMPARE(exportSize(wide, {ResolutionPreset::Custom, 1000, 0}, false), QSize(1000, 563));
        QCOMPARE(exportSize(wide, {ResolutionPreset::Custom, 0, 300}, false), QSize(533, 300));
        QCOMPARE(exportSize(wide, {ResolutionPreset::Custom, 1000, 0}, true), QSize(1000, 562)); // pares para vídeo
        // proporção preservada (erro < 1 px) mesmo com lados ímpares e arredondamento par
        for (const ResolutionPreset p : {ResolutionPreset::P480, ResolutionPreset::P720, ResolutionPreset::P1080}) {
            const QSize s = exportSize(odd, {p, 0, 0}, true);
            QVERIFY(s.width() % 2 == 0 && s.height() % 2 == 0);
            QVERIFY2(std::abs(double(s.width()) / s.height() - 1001.0 / 333.0) * s.height() < 2.0, qPrintable(QStringLiteral("%1x%2").arg(s.width()).arg(s.height())));
        }
        // limites: nada acima de 8192 por lado (encolhe os dois juntos); nada abaixo de 16
        const QSize strip = exportSize(QSize(4096, 64), {ResolutionPreset::P2160, 0, 0}, true);
        QVERIFY(strip.width() <= kMaxExportSide);
        QCOMPARE(strip.width() / strip.height(), 64);
        QCOMPARE(exportSize(wide, {ResolutionPreset::Custom, 4, 0}, false).height(), 16);
    }

    // ------------------------------------------------------------ durações do GIF
    void gifDelaysFollowTheFpsWithoutAccumulatingRoundingError()
    {
        // 12 fps = 8,33 cs por tick: 8 8 9 8 8 9 ... e o total bate com o tempo real
        const QList<PlanStep> plan = buildPlan(QList<int>(12, 1), ExportPlayback::OneShot, false);
        QList<FrameId> ids;
        for (int i = 0; i < 12; ++i)
            ids << FrameId(i + 1);
        const QList<int> d = gifDelaysCs(plan, ids, 12, GifTiming::Auto, {}, 100);
        QCOMPARE(std::accumulate(d.begin(), d.end(), 0), 100);
        for (int v : d)
            QVERIFY(v == 8 || v == 9);
        // exposições: um quadro de 3 ticks a 10 fps = 30 cs
        QCOMPARE(gifDelaysCs(buildPlan({3, 1}, ExportPlayback::OneShot, false), {1, 2}, 10, GifTiming::Auto, {}, 100), (QList<int>{30, 10}));
        // personalizadas por quadro (valem na volta do Ping Pong); os outros usam o padrão
        const QHash<FrameId, int> custom{{FrameId(1), 500}, {FrameId(2), 40}};
        QCOMPARE(gifDelaysCs(buildPlan({1, 1, 1}, ExportPlayback::PingPong, true), {1, 2, 3}, 12, GifTiming::Custom, custom, 120),
                 (QList<int>{50, 4, 12, 4}));
        // mínimo de 2 cs (com a contagem dos ajustados)
        int clamped = 0;
        QCOMPARE(gifDelaysCs(buildPlan({1, 1}, ExportPlayback::OneShot, false), {1, 2}, 12, GifTiming::Custom, {{FrameId(1), 5}}, 100, &clamped).first(), 2);
        QCOMPARE(clamped, 1);
    }

    // ------------------------------------------------------------ paleta e dithering
    void anAdaptivePaletteKeepsFlatColorsExactAndRespectsTheColorCount()
    {
        QImage flat(64, 64, QImage::Format_ARGB32_Premultiplied);
        flat.fill(QColor(12, 34, 56));
        QPainter(&flat).fillRect(0, 0, 20, 20, QColor(200, 10, 90));
        GifSettings s;
        s.colors = 16;
        const GifPalette p = buildGifPalette({flat}, s, false);
        QCOMPARE(p.colors.size(), 2);
        QVERIFY(p.colors.contains(qRgb(12, 34, 56)) && p.colors.contains(qRgb(200, 10, 90)));
        QCOMPARE(p.transparentIndex, -1);
        // degradê com milhares de cores: exatamente o limite (2..256)
        QImage grad(256, 64, QImage::Format_ARGB32_Premultiplied);
        for (int y = 0; y < 64; ++y)
            for (int x = 0; x < 256; ++x)
                grad.setPixel(x, y, qRgb(x, (x * 7 + y * 3) & 255, y * 4));
        for (int n : {2, 7, 64, 256}) {
            s.colors = n;
            QVERIFY(buildGifPalette({grad}, s, false).size() <= n);
            QVERIFY(buildGifPalette({grad}, s, false).size() >= std::min(n, 2));
            const GifPalette t = buildGifPalette({grad}, s, true); // uma vaga é da transparência
            QVERIFY(t.size() <= n);
            QCOMPARE(t.transparentIndex, int(t.colors.size()));
        }
    }

    void aCustomPaletteIsUsedAsGivenAndValidated()
    {
        QString error;
        const QList<QRgb> pal = parsePalette(QStringLiteral("#000 #ffffff, ff0000;#00FF00 xyz #ff0000"), &error);
        QCOMPARE(pal, (QList<QRgb>{qRgb(0, 0, 0), qRgb(255, 255, 255), qRgb(255, 0, 0), qRgb(0, 255, 0)}));
        QVERIFY(error.contains(QStringLiteral("xyz")));
        GifSettings s;
        s.paletteMode = GifPaletteMode::Custom;
        s.customPalette = pal;
        const GifPalette p = buildGifPalette({}, s, true);
        QCOMPARE(p.colors, pal);
        QCOMPARE(p.transparentIndex, 4);
        // uma cor laranja vira a mais próxima da paleta (vermelho)
        GifQuantizer q(p, GifDither::None, 0, true, 128);
        QImage img(1, 1, QImage::Format_ARGB32_Premultiplied);
        img.fill(QColor(240, 60, 20));
        QCOMPARE(int(uchar(q.indices(img)[0])), 2);
        // validação: menos de 2 cores, ou 256 com transparência
        ExportDoc d(QSize(64, 64), 2);
        ExportSettings es;
        es.kind = ExportKind::Gif;
        es.gif = s;
        es.gif.customPalette = {qRgb(1, 2, 3)};
        QVERIFY(validateExport(es, nullptr, d.snapshot()).contains(QStringLiteral("2 cores")));
        es.gif.customPalette.clear();
        for (int i = 0; i < 256; ++i)
            es.gif.customPalette << qRgb(i, 0, 0);
        es.transparent = true;
        QVERIFY(validateExport(es, nullptr, d.snapshot()).contains(QStringLiteral("255")));
        es.transparent = false;
        QVERIFY(validateExport(es, nullptr, d.snapshot()).isEmpty());
    }

    void floydSteinbergPreservesTheAverageAndOrderedStrengthIsAdjustable()
    {
        // cinza 30% com só preto e branco: sem dithering tudo vira preto; com Floyd-Steinberg ~30% de branco
        QImage gray(64, 64, QImage::Format_ARGB32_Premultiplied);
        gray.fill(QColor(77, 77, 77));
        GifPalette bw;
        bw.colors = {qRgb(0, 0, 0), qRgb(255, 255, 255)};
        const auto whiteShare = [&](GifDither d, double strength) {
            const QByteArray idx = GifQuantizer(bw, d, strength, false, 128).indices(gray);
            return double(idx.count(char(1))) / idx.size();
        };
        QCOMPARE(whiteShare(GifDither::None, 1), 0.0);
        QVERIFY(std::abs(whiteShare(GifDither::FloydSteinberg, 1) - 77.0 / 255) < 0.02);
        // ordenado: intensidade 0 = sem dithering; mais intensidade = mais pontos (padrão Bayer)
        QCOMPARE(whiteShare(GifDither::Ordered, 0), 0.0);
        const double half = whiteShare(GifDither::Ordered, 0.5), full = whiteShare(GifDither::Ordered, 1.0);
        QVERIFY2(full > half && half >= 0.0 && std::abs(full - 77.0 / 255) < 0.05, qPrintable(QStringLiteral("%1 %2").arg(half).arg(full)));
        // o padrão ordenado é periódico (8x8): a linha 0 é igual à linha 8
        const QByteArray o = GifQuantizer(bw, GifDither::Ordered, 1.0, false, 128).indices(gray);
        QCOMPARE(o.mid(0, 64), o.mid(8 * 64, 64));
    }

    void binaryTransparencyUsesTheAlphaThresholdAndNeverDithersHoles()
    {
        QImage img(4, 1, QImage::Format_ARGB32_Premultiplied);
        img.setPixel(0, 0, qPremultiply(qRgba(255, 0, 0, 0)));
        img.setPixel(1, 0, qPremultiply(qRgba(255, 0, 0, 127)));
        img.setPixel(2, 0, qPremultiply(qRgba(255, 0, 0, 128)));
        img.setPixel(3, 0, qPremultiply(qRgba(255, 0, 0, 255)));
        GifSettings s;
        s.alphaThreshold = 128;
        const GifPalette p = buildGifPalette({img}, s, true);
        for (GifDither d : {GifDither::None, GifDither::FloydSteinberg, GifDither::Ordered}) {
            const QByteArray idx = GifQuantizer(p, d, 1.0, true, 128).indices(img);
            QCOMPARE(int(uchar(idx[0])), p.transparentIndex);
            QCOMPARE(int(uchar(idx[1])), p.transparentIndex); // 127 < 128
            QVERIFY(int(uchar(idx[2])) != p.transparentIndex);
            QCOMPARE(p.colors[uchar(idx[2])], qRgb(255, 0, 0)); // a cor sem pré-multiplicação
        }
    }

    // ------------------------------------------------------------ arquivo GIF
    void theGifFileDecodesWithQtsReaderAndKeepsDelaysLoopAndTransparency()
    {
        const QSize size(40, 30);
        GifPalette p;
        p.colors = {qRgb(255, 0, 0), qRgb(0, 0, 255)};
        p.transparentIndex = 2;
        QByteArray file;
        QBuffer buf(&file);
        buf.open(QIODevice::WriteOnly);
        GifWriter w(&buf, size, p, 3); // tocar 3 vezes
        for (int f = 0; f < 3; ++f) {
            QByteArray idx(size.width() * size.height(), char(2));
            for (int y = 5; y < 15; ++y)
                for (int x = 5 + f * 10; x < 15 + f * 10; ++x)
                    idx[y * size.width() + x] = char(f % 2);
            QVERIFY(w.addFrame(idx, 10 + f * 15));
        }
        QVERIFY(w.finish());
        const media::GifInfo info = media::scanGif(file);
        QVERIFY2(info.ok(), qPrintable(info.error));
        QCOMPARE(info.frames.size(), 3);
        QCOMPARE(info.frames[0].rawDelayCs, 10);
        QCOMPARE(info.frames[2].rawDelayCs, 40);
        QCOMPARE(info.loopCount, 2); // 3 vezes = 2 repetições (como os navegadores leem)
        QVERIFY(info.frames[1].transparent && info.frames[1].disposal == 2);
        QBuffer in(&file);
        QImageReader reader(&in, "gif");
        for (int f = 0; f < 3; ++f) {
            const QImage img = reader.read().convertToFormat(QImage::Format_ARGB32);
            QVERIFY2(!img.isNull(), qPrintable(reader.errorString()));
            QCOMPARE(img.size(), size);
            QCOMPARE(qAlpha(img.pixel(0, 0)), 0);
            QCOMPARE(img.pixel(7 + f * 10, 7), f % 2 ? qRgb(0, 0, 255) : qRgb(255, 0, 0));
            if (f > 0) // o quadro anterior foi limpo (descarte 2): não aparece por trás
                QCOMPARE(qAlpha(img.pixel(7 + (f - 1) * 10, 7)), 0);
        }
    }

    void lzwRoundTripsLongAndRandomDataThroughTheTableReset()
    {
        // muitos dados aleatórios (estoura a tabela de 4096 códigos várias vezes) + longas sequências repetidas
        QByteArray idx(300 * 200, '\0');
        quint32 seed = 7;
        for (int i = 0; i < idx.size(); ++i) {
            seed = seed * 1103515245u + 12345u;
            idx[i] = char(i < 30000 ? (seed >> 16) % 256 : (i / 997) % 3);
        }
        GifPalette p;
        for (int i = 0; i < 256; ++i)
            p.colors << qRgb(i, 255 - i, (i * 37) & 255);
        QByteArray file;
        QBuffer buf(&file);
        buf.open(QIODevice::WriteOnly);
        GifWriter w(&buf, QSize(300, 200), p, -1);
        QVERIFY(w.addFrame(idx, 10));
        QVERIFY(w.finish());
        QBuffer in(&file);
        QImageReader reader(&in, "gif");
        const QImage img = reader.read().convertToFormat(QImage::Format_RGB32);
        QVERIFY2(!img.isNull(), qPrintable(reader.errorString()));
        for (int i = 0; i < idx.size(); i += 97)
            QCOMPARE(img.pixel(i % 300, i / 300) | 0xFF000000u, p.colors[uchar(idx[i])] | 0xFF000000u);
        QCOMPARE(media::scanGif(file).loopCount, -1); // uma vez = sem extensão de laço
    }

    void identicalConsecutiveFramesBecomeOneWithTheSummedDelay()
    {
        GifPalette p;
        p.colors = {qRgb(0, 0, 0), qRgb(255, 255, 255)};
        QByteArray file;
        QBuffer buf(&file);
        buf.open(QIODevice::WriteOnly);
        GifWriter w(&buf, QSize(8, 8), p, 0);
        const QByteArray a(64, char(0)), b(64, char(1));
        QVERIFY(w.addFrame(a, 10) && w.addFrame(a, 15) && w.addFrame(b, 20) && w.finish());
        const media::GifInfo info = media::scanGif(file);
        QCOMPARE(info.frames.size(), 2);
        QCOMPARE(info.frames[0].rawDelayCs, 25);
        QCOMPARE(info.totalMs(), 450);
        QCOMPARE(info.loopCount, 0);
    }

    // ------------------------------------------------------------ imagens e transparência
    void imageFormatsKeepAlphaWhereTheyCanAndUsePaperWhereTheyCannot()
    {
        QImage img(32, 16, QImage::Format_ARGB32_Premultiplied);
        img.fill(Qt::transparent);
        QPainter(&img).fillRect(0, 0, 16, 16, QColor(10, 200, 30));
        img.setPixel(20, 5, qPremultiply(qRgba(200, 0, 0, 128)));
        for (ImageFormat f : {ImageFormat::Png, ImageFormat::Tiff, ImageFormat::Tga, ImageFormat::Jpg, ImageFormat::Bmp}) {
            if (!imageFormatAvailable(f))
                continue;
            QString error;
            const QByteArray bytes = encodeImage(img, f, 95, true, &error);
            QVERIFY2(!bytes.isEmpty(), qPrintable(error));
            QImage back;
            if (f == ImageFormat::Tga)
                back = media::decodeTga(bytes, 1 << 20, &error);
            else
                QVERIFY(back.loadFromData(bytes));
            back = back.convertToFormat(QImage::Format_ARGB32);
            QCOMPARE(back.size(), img.size());
            const QRgb hole = back.pixel(28, 12), ink = back.pixel(4, 4);
            QVERIFY(colorDistance(ink, qRgb(10, 200, 30)) <= 6);
            if (imageFormatHasAlpha(f)) {
                QCOMPARE(qAlpha(hole), 0);
                QCOMPARE(qAlpha(back.pixel(20, 5)), 128);
            } else { // sem alfa: o papel, nunca preto
                QCOMPARE(qAlpha(hole), 255);
                QVERIFY2(colorDistance(hole, paperColor().rgb()) <= 6, qPrintable(imageFormatName(f)));
            }
        }
    }

    void transparentExportsNeverEmbedThePaperOrTheCheckerboard()
    {
        ExportDoc d(QSize(96, 64), 2);
        d.markFrames();
        ExportSettings s;
        s.kind = ExportKind::Image;
        s.transparent = true;
        ExportFrameSource src(d.snapshot(), s);
        const QImage t = src.finished(0);
        // tudo fora do bloco é exatamente (0,0,0,0): sem papel e sem nenhum padrão (o xadrez é só da interface)
        for (int y = 0; y < t.height(); ++y)
            for (int x = 0; x < t.width(); ++x)
                if (!QRect(8, 8, 16, 16).contains(x, y))
                    QCOMPARE(t.pixel(x, y), 0u);
        s.transparent = false;
        const QImage o = ExportFrameSource(d.snapshot(), s).finished(0);
        QCOMPARE(o.pixel(60, 50), paperColor().rgb());
        // escolher transparência num formato sem alfa é recusado (a interface nem oferece)
        s.transparent = true;
        s.imageFormat = ImageFormat::Jpg;
        QVERIFY(validateExport(s, nullptr, d.snapshot()).contains(QStringLiteral("alfa")));
    }

    void theCurrentFrameIsWrittenAtTheCustomSizeAtomically()
    {
        QTemporaryDir dir;
        ExportDoc d(QSize(200, 100), 3);
        d.markFrames();
        d.doc.setCurrentIndex(2);
        ExportSettings s;
        s.kind = ExportKind::Image;
        s.imageFormat = ImageFormat::Tga;
        s.transparent = true;
        s.resolution = {ResolutionPreset::Custom, 400, 0};
        const QString target = dir.filePath(QStringLiteral("quadro.tga"));
        std::atomic_bool cancel{false};
        const ExportOutcome r = runExport(jobFor(d, s, target), nullptr, cancel);
        QVERIFY2(r.ok, qPrintable(r.error));
        QCOMPARE(leftovers(dir.path()), QStringList{QStringLiteral("quadro.tga")});
        QFile f(target);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QString error;
        const QImage img = media::decodeTga(f.readAll(), 1 << 22, &error);
        QCOMPARE(img.size(), QSize(400, 200));
        QCOMPARE(frameIn(img, 3, 2.0), 2);
    }

    // ------------------------------------------------------------ pipeline com o backend falso
    void videoGetsOneFramePerTickInPingPongOrderWithAudioOfTheSameLength()
    {
        QTemporaryDir dir;
        ExportDoc d(QSize(128, 48), 4);
        d.markFrames();
        d.doc.setFrameHold(1, 2);
        const double seconds = 1.0;
        QVERIFY(setSingleAudio(d.doc, trackFromWav(clickWav(seconds, 0.0), seconds, 1))); // começa no quadro 1 (tick 1 = 83,3 ms)
        FakeBackend backend;
        ExportSettings s;
        s.kind = ExportKind::Video;
        s.playback = ExportPlayback::PingPong;
        std::atomic_bool cancel{false};
        QList<ExportProgressInfo> progress;
        const ExportOutcome r = runExport(jobFor(d, s, dir.filePath(QStringLiteral("v.mp4"))), &backend, cancel,
                                          [&](const ExportProgressInfo& p) { progress << p; });
        QVERIFY2(r.ok, qPrintable(r.error));
        // 0 1 1 2 3 2 1 1 0 (o quadro 1 tem 2 ticks, também na volta; sem laço = termina no 0)
        QList<int> order;
        for (const QImage& f : backend.log.frames)
            order << frameIn(f, 4);
        QCOMPARE(order, (QList<int>{0, 1, 1, 2, 3, 2, 1, 1, 0}));
        QCOMPARE(backend.log.params.size, QSize(128, 48));
        QCOMPARE(backend.log.params.fps, 12);
        QVERIFY(backend.log.finished);
        // áudio: exatamente a duração do vídeo (9 ticks a 12 fps = 0,75 s); o clique entra no início do quadro 1
        QCOMPARE(qint64(backend.log.audio.size() / 2), qint64(36000));
        QCOMPARE(firstLoudFrame(backend.log.audio.data(), 36000, 2), qint64(4000));
        // na volta do Ping Pong (a partir do tick 5) só silêncio
        QCOMPARE(firstLoudFrame(backend.log.audio.data() + 20000 * 2, 16000, 2, 1), qint64(-1));
        // progresso: começa preparando, conta os 9 ticks em ordem, valida e finaliza
        QCOMPARE(progress.first().stage, ExportStage::Preparing);
        QCOMPARE(progress.last().stage, ExportStage::Finalizing);
        int last = -1;
        for (const ExportProgressInfo& p : progress)
            if (p.stage == ExportStage::Rendering) {
                QVERIFY(p.done >= last);
                last = p.done;
                QCOMPARE(p.total, 9);
            }
        QCOMPARE(last, 9);
        QCOMPARE(leftovers(dir.path()), QStringList{QStringLiteral("v.mp4")});
    }

    void cancellingMidwayLeavesNothingAndKeepsAnOlderFile()
    {
        QTemporaryDir dir;
        ExportDoc d(QSize(64, 32), 30);
        d.markFrames(4);
        const QString target = dir.filePath(QStringLiteral("anim.mp4"));
        QFile old(target);
        QVERIFY(old.open(QIODevice::WriteOnly) && old.write("versão anterior") > 0);
        old.close();
        FakeBackend backend;
        ExportSettings s;
        s.kind = ExportKind::Video;
        std::atomic_bool cancel{false};
        const ExportOutcome r = runExport(jobFor(d, s, target), &backend, cancel, [&](const ExportProgressInfo& p) {
            if (p.stage == ExportStage::Rendering && p.done == 10)
                cancel = true;
        });
        QVERIFY(r.cancelled && !r.ok);
        QVERIFY(backend.log.aborted);
        QCOMPARE(leftovers(dir.path()), QStringList{QStringLiteral("anim.mp4")});
        QFile check(target);
        QVERIFY(check.open(QIODevice::ReadOnly));
        QCOMPARE(QString::fromUtf8(check.readAll()), QStringLiteral("versão anterior"));
    }

    void anEncoderFailureIsReportedCleanedUpAndTheNextExportWorks()
    {
        QTemporaryDir dir;
        ExportDoc d(QSize(64, 32), 6);
        d.markFrames(4);
        const QString target = dir.filePath(QStringLiteral("anim.mov"));
        FakeBackend backend;
        backend.failAtFrame = 3;
        ExportSettings s;
        s.kind = ExportKind::Video;
        s.video.container = VideoContainer::Mov;
        std::atomic_bool cancel{false};
        ExportOutcome r = runExport(jobFor(d, s, target), &backend, cancel);
        QVERIFY(!r.ok && !r.cancelled);
        QVERIFY2(r.error.contains(QStringLiteral("disco cheio")), qPrintable(r.error));
        QVERIFY(leftovers(dir.path()).isEmpty());
        // recuperação: a mesma exportação, sem a falha, conclui
        backend.failAtFrame = -1;
        backend.log = {};
        r = runExport(jobFor(d, s, target), &backend, cancel);
        QVERIFY2(r.ok, qPrintable(r.error));
        QCOMPARE(leftovers(dir.path()), QStringList{QStringLiteral("anim.mov")});
    }

    void aWrongFileOnRereadIsRejectedInsteadOfDelivered()
    {
        QTemporaryDir dir;
        ExportDoc d(QSize(64, 32), 4);
        FakeBackend backend;
        backend.probeFrameDelta = -1; // a releitura acha um quadro a menos
        ExportSettings s;
        s.kind = ExportKind::Video;
        std::atomic_bool cancel{false};
        const ExportOutcome r = runExport(jobFor(d, s, dir.filePath(QStringLiteral("x.mp4"))), &backend, cancel);
        QVERIFY(!r.ok);
        QVERIFY2(r.error.contains(QStringLiteral("3 quadros em vez de 4")), qPrintable(r.error));
        QVERIFY(leftovers(dir.path()).isEmpty());
    }

    void unavailableOptionsAreRefusedWithClearMessages()
    {
        ExportDoc d(QSize(64, 32), 2);
        FakeBackend backend;
        const MediaCapabilities& caps = backend.capabilities();
        ExportSettings s;
        s.kind = ExportKind::Video;
        QVERIFY(validateExport(s, nullptr, d.snapshot()).contains(QStringLiteral("sem FFmpeg")));
        s.video.codec = VideoCodec::Hevc;
        QVERIFY(validateExport(s, &caps, d.snapshot()).contains(QStringLiteral("não está disponível")));
        s.video.codec = VideoCodec::ProRes;
        QVERIFY(validateExport(s, &caps, d.snapshot()).contains(QStringLiteral("MP4")));
        s.video.container = VideoContainer::Mov;
        s.transparent = true;
        s.video.proresProfile = ProResProfile::Hq;
        QVERIFY(validateExport(s, &caps, d.snapshot()).contains(QStringLiteral("4444")));
        s.video.proresProfile = ProResProfile::P4444;
        QVERIFY(validateExport(s, &caps, d.snapshot()).isEmpty());
        s.video.codec = VideoCodec::H264;
        QVERIFY(validateExport(s, &caps, d.snapshot()).contains(QStringLiteral("H.264 não tem")));
        // PCM só em MOV; MP4 recusa
        s.transparent = false;
        s.video.container = VideoContainer::Mp4;
        s.video.audio = AudioCodec::Pcm;
        QVERIFY(setSingleAudio(d.doc, trackFromWav(clickWav(0.5, 0.1), 0.5, 0)));
        QVERIFY(validateExport(s, &caps, d.snapshot()).contains(QStringLiteral("PCM")));
        QVERIFY(!caps.supports(VideoContainer::Mp4, VideoCodec::H264, AudioCodec::Pcm));
        QVERIFY(caps.supports(VideoContainer::Mov, VideoCodec::H264, AudioCodec::Pcm));
        // áudio comprimido que o backend não decodifica (o conteúdo decide: um FLAC, que não tem decodificador próprio)
        AudioTrack flac = trackFromWav(clickWav(0.5, 0.1), 0.5, 0);
        flac.data = QByteArray("fLaC") + flac.data.mid(4);
        flac.format = QStringLiteral("flac");
        QVERIFY(setSingleAudio(d.doc, flac));
        s.video.audio = AudioCodec::Aac;
        QVERIFY(validateExport(s, &caps, d.snapshot()).contains(QStringLiteral("FLAC")));
    }

    void gifAndSequencesWorkWithoutAnyVideoBackend()
    {
        QTemporaryDir dir;
        ExportDoc d(QSize(120, 40), 4);
        d.markFrames();
        d.doc.setFrameHold(2, 3);
        std::atomic_bool cancel{false};
        ExportSettings s;
        s.kind = ExportKind::Gif;
        s.playback = ExportPlayback::PingPong;
        s.gif.colors = 16;
        const QString gif = dir.filePath(QStringLiteral("a.gif"));
        ExportOutcome r = runExport(jobFor(d, s, gif), nullptr, cancel);
        QVERIFY2(r.ok, qPrintable(r.error));
        QFile f(gif);
        QVERIFY(f.open(QIODevice::ReadOnly));
        const media::GifInfo info = media::scanGif(f.readAll());
        QCOMPARE(info.frames.size(), 6); // 0 1 2 3 2 1 (laço infinito: sem repetir as pontas)
        QCOMPARE(info.loopCount, 0);
        QCOMPARE(info.frames[2].rawDelayCs, 25); // 3 ticks a 12 fps
        // sequência: um arquivo por tick (exposição 3 = 3 arquivos), numa pasta que só aparece pronta
        s.kind = ExportKind::ImageSequence;
        s.playback = ExportPlayback::OneShot;
        s.imageFormat = ImageFormat::Png;
        const QString folder = dir.filePath(QStringLiteral("seq"));
        r = runExport(jobFor(d, s, folder), nullptr, cancel);
        QVERIFY2(r.ok, qPrintable(r.error));
        QCOMPARE(QDir(folder).entryList(QDir::Files).size(), 6);
        QCOMPARE(r.files, 6);
        QCOMPARE(frameIn(QImage(QDir(folder).filePath(QStringLiteral("quadro-0005.png"))), 4), 2);
        // cancelar a sequência: nenhuma pasta parcial sobra
        const QString other = dir.filePath(QStringLiteral("seq2"));
        r = runExport(jobFor(d, s, other), nullptr, cancel, [&](const ExportProgressInfo& p) {
            if (p.stage == ExportStage::Rendering && p.done == 2)
                cancel = true;
        });
        QVERIFY(r.cancelled);
        QCOMPARE(leftovers(dir.path()), (QStringList{QStringLiteral("a.gif"), QStringLiteral("seq")}));
    }

    void anUnwritableDestinationFailsCleanly()
    {
        QTemporaryDir dir;
        QFile blocker(dir.filePath(QStringLiteral("arquivo")));
        QVERIFY(blocker.open(QIODevice::WriteOnly));
        blocker.close();
        ExportDoc d(QSize(32, 32), 2);
        ExportSettings s;
        s.kind = ExportKind::Gif;
        std::atomic_bool cancel{false};
        const ExportOutcome r = runExport(jobFor(d, s, dir.filePath(QStringLiteral("arquivo/x.gif"))), nullptr, cancel);
        QVERIFY(!r.ok);
        QVERIFY2(r.error.contains(QStringLiteral("pasta")), qPrintable(r.error));
        QCOMPARE(leftovers(dir.path()), QStringList{QStringLiteral("arquivo")});
    }

    void theSnapshotIsIndependentOfEditsMadeDuringTheExport()
    {
        QTemporaryDir dir;
        ExportDoc d(QSize(96, 32), 3);
        d.markFrames();
        for (int i = 0; i < 3; ++i)
            d.doc.setFrameHold(i, 30); // 90 ticks: a exportação ainda está rodando enquanto se edita
        FakeBackend backend;
        ExportSettings s;
        s.kind = ExportKind::Video;
        ExportJob job = jobFor(d, s, dir.filePath(QStringLiteral("v.mp4")));
        std::atomic_bool cancel{false};
        ExportOutcome r;
        std::thread worker([&] { r = runExport(job, &backend, cancel); });
        for (int i = 0; i < 3; ++i) // o usuário continua editando
            d.fill(i, QRect(0, 0, 96, 32), QColor(0, 0, 0));
        worker.join();
        QVERIFY2(r.ok, qPrintable(r.error));
        QCOMPARE(backend.log.frames.size(), 90);
        QCOMPARE(frameIn(backend.log.frames[45], 3), 1); // o que estava no instantâneo, não o preto pintado depois
    }
};

QTEST_MAIN(TstExportPipeline)
#include "tst_exportpipeline.moc"
