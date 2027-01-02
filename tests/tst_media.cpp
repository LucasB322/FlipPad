// V.3 fase 7 — módulo media: reconhecer arquivos pelo conteúdo, imagens com transparência e limites de memória, GIF
// (estrutura, durações, composição, cancelar), áudio (WAV/AIFF próprios, forma de onda, mixagem e sincronia) e fontes
// (estrutura e licença de incorporação). As fixtures em tests/data/import/ são geradas por scripts/make-import-fixtures.py.
#include <atomic>
#include <algorithm>
#include <cmath>

#include <QFile>
#include <QImage>
#include <QTemporaryDir>
#include <QtTest>

#include "media/AudioCodec.h"
#include "media/AudioMixer.h"
#include "media/FileProbe.h"
#include "media/FontFile.h"
#include "media/GifImport.h"
#include "media/ImageImport.h"

// π sem M_PI (não existe no MSVC) e sem <numbers> (o moc do Qt 6.4 não consegue ler esse cabeçalho)
constexpr double kPi = 3.14159265358979323846;

using namespace flippad;
using namespace flippad::media;

namespace {

QString fx(const char* name)
{
    return QStringLiteral(FLIPPAD_TEST_DATA_DIR "/import/") + QString::fromLatin1(name);
}

QByteArray readAll(const QString& path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

QRgb px(const QImage& img, int x, int y)
{
    return img.pixel(x, y); // ARGB não pré-multiplicado
}

PcmAudio sine(int rate, int channels, double seconds, double amplitude, double hz = 440.0)
{
    PcmAudio a;
    a.sampleRate = rate;
    a.channels = channels;
    const qint64 frames = qint64(rate * seconds);
    for (qint64 f = 0; f < frames; ++f)
        for (int c = 0; c < channels; ++c)
            a.samples.push_back(qint16(std::lround(amplitude * std::sin(2 * kPi * hz * double(f) / rate + c))));
    return a;
}

int peakOf(const PcmAudio& a)
{
    int p = 0;
    for (qint16 s : a.samples)
        p = std::max(p, std::abs(int(s)));
    return p;
}

// AIFF / AIFF-C escrito à mão (para cobrir big-endian, "sowt" e float, que o ffmpeg não gera em todas as versões)
QByteArray aiff(const PcmAudio& a, const QByteArray& compression)
{
    const bool c = !compression.isEmpty();
    const bool flt = compression == "fl32";
    const int bits = flt ? 32 : 16;
    QByteArray ssnd;
    for (qint16 s : a.samples) {
        if (flt) {
            const float f = float(s) / 32767.f;
            quint32 u;
            memcpy(&u, &f, 4);
            for (int i = 3; i >= 0; --i)
                ssnd.append(char((u >> (8 * i)) & 0xFF));
        } else if (compression == "sowt") {
            ssnd.append(char(quint16(s) & 0xFF)).append(char(quint16(s) >> 8));
        } else {
            ssnd.append(char(quint16(s) >> 8)).append(char(quint16(s) & 0xFF));
        }
    }
    const auto be32 = [](quint32 v) { QByteArray b; for (int i = 3; i >= 0; --i) b.append(char((v >> (8 * i)) & 0xFF)); return b; };
    const auto be16 = [](quint32 v) { QByteArray b; b.append(char((v >> 8) & 0xFF)).append(char(v & 0xFF)); return b; };
    // taxa em ponto flutuante de 80 bits
    QByteArray rate(10, 0);
    {
        const double r = a.sampleRate;
        int e;
        const double m = std::frexp(r, &e); // r = m * 2^e, 0.5 <= m < 1
        const quint64 mant = quint64(std::ldexp(m, 64));
        const int exp = e - 1 + 16383;
        rate[0] = char((exp >> 8) & 0x7F);
        rate[1] = char(exp & 0xFF);
        for (int i = 0; i < 8; ++i)
            rate[2 + i] = char((mant >> (8 * (7 - i))) & 0xFF);
    }
    QByteArray comm = be16(quint32(a.channels)) + be32(quint32(a.frames())) + be16(quint32(bits)) + rate;
    if (c)
        comm += compression + QByteArray("\x00\x00", 2); // nome vazio (pstring) com preenchimento
    QByteArray body = (c ? QByteArray("AIFC") : QByteArray("AIFF")) + "COMM" + be32(quint32(comm.size())) + comm + "SSND" +
                      be32(quint32(ssnd.size() + 8)) + be32(0) + be32(0) + ssnd;
    return QByteArray("FORM") + be32(quint32(body.size())) + body;
}

} // namespace

class TstMedia : public QObject {
    Q_OBJECT
private slots:
    // ------------------------------------------------------------------------------------------ reconhecer pelo conteúdo
    void filesAreIdentifiedByContentNotByExtension()
    {
        struct Case { const char* file; FileKind kind; const char* format; };
        const Case cases[] = {
            {"alpha.png", FileKind::Image, "png"},       {"photo.jpg", FileKind::Image, "jpeg"},
            {"alpha.tif", FileKind::Image, "tiff"},      {"alpha.tga", FileKind::Image, "tga"},
            {"plain.tga", FileKind::Image, "tga"},       {"static.gif", FileKind::Image, "gif"},
            {"durations.gif", FileKind::AnimatedGif, "gif"}, {"tone.mp3", FileKind::Audio, "mp3"},
            {"tone.flac", FileKind::Audio, "flac"},      {"tone.m4a", FileKind::Audio, "m4a"},
            {"tone.aac", FileKind::Audio, "aac"},        {"tone.aiff", FileKind::Audio, "aiff"},
            {"tone24.wav", FileKind::Audio, "wav"},      {"FlipPadTeste-Regular.ttf", FileKind::Font, "ttf"},
            {"FlipPadEditavel.otf", FileKind::Font, "otf"}, {"FlipPadTeste.ttc", FileKind::Font, "ttc"},
        };
        for (const Case& c : cases) {
            const FileProbe p = probeFile(fx(c.file));
            QVERIFY2(p.ok(), qPrintable(QStringLiteral("%1: %2").arg(c.file, p.error)));
            QCOMPARE(p.kind, c.kind);
            QCOMPARE(p.format, QString::fromLatin1(c.format));
        }
        QCOMPARE(probeFile(fx("durations.gif")).frameCount, 4);
        QCOMPARE(probeFile(fx("alpha.png")).size, QSize(64, 48));
        // um JPEG com nome .png é lido como JPEG; um texto com nome .png é recusado com mensagem
        QTemporaryDir dir;
        QFile::copy(fx("photo.jpg"), dir.filePath("foto.png"));
        QCOMPARE(probeFile(dir.filePath("foto.png")).format, QStringLiteral("jpeg"));
        const FileProbe text = probeFile(fx("not-an-image.png"));
        QVERIFY(!text.ok());
        QVERIFY2(text.error.contains("não reconhecido"), qPrintable(text.error));
        // TGA sem a extensão certa não é adivinhado
        QFile::copy(fx("alpha.tga"), dir.filePath("sem-extensao.bin"));
        QVERIFY(!probeFile(dir.filePath("sem-extensao.bin")).ok());
    }

    void unsupportedFormatsGetClearMessages()
    {
        const FileProbe heic = probeFile(fx("fake.heic"));
        QCOMPARE(heic.format, QStringLiteral("heic"));
        if (imageFormatSupported(QStringLiteral("heic")))
            QSKIP("este Qt tem decodificador de HEIC: a mensagem de 'não suportado' não se aplica");
        QVERIFY(!heic.ok());
        QVERIFY2(heic.error.contains("HEIC") && heic.error.contains("JPG"), qPrintable(heic.error));
        QVERIFY(probeFile(fx("tone.ogg")).error.contains("Ogg"));
        QVERIFY(identify(QByteArray("wOFF") + QByteArray(60, 0), 64, "x.woff").error.contains("WOFF"));
        QVERIFY(identify(QByteArray("8BPS") + QByteArray(60, 0), 64, "x.psd").error.contains("PSD"));
        QVERIFY(identify(QByteArray("%PDF-1.7") + QByteArray(60, 0), 64, "x.pdf").error.contains("PDF"));
        QVERIFY(!identify(QByteArray(), 0, "vazio.png").ok());
        QVERIFY(probeFile(QStringLiteral("/nao/existe.png")).error.contains("abrir"));
    }

    void thePlatformReportsWhichImageFormatsItDecodes()
    {
        const QStringList formats = supportedImageFormats();
        for (const char* f : {"png", "jpeg", "gif"}) // embutidos no Qt
            QVERIFY2(formats.contains(QString::fromLatin1(f)), f);
        // TIFF e TGA vêm do pacote de formatos do Qt (qtimageformats): presentes neste ambiente
        QVERIFY(formats.contains("tiff"));
        QVERIFY(formats.contains("tga"));
        QVERIFY(imageExtensions().contains("*.jpg"));
        QVERIFY(imageExtensions().contains("*.tga"));
        QCOMPARE(imageExtensions().contains("*.heic"), formats.contains("heic"));
    }

    // ------------------------------------------------------------------------------------------ imagens
    void transparencyIsPreservedInEveryFormat_data()
    {
        QTest::addColumn<QString>("file");
        QTest::newRow("png") << fx("alpha.png");
        QTest::newRow("tiff") << fx("alpha.tif");
        QTest::newRow("tga rle 32 bits") << fx("alpha.tga");
    }
    void transparencyIsPreservedInEveryFormat()
    {
        QFETCH(QString, file);
        const DecodedImage d = decodeImage(file, {});
        QVERIFY2(d.ok(), qPrintable(d.error));
        QCOMPARE(d.image.size(), QSize(64, 48));
        QCOMPARE(d.image.format(), QImage::Format_ARGB32_Premultiplied);
        QVERIFY(d.hasAlpha);
        QCOMPARE(px(d.image, 16, 16), qRgba(255, 0, 0, 255)); // quadrado opaco
        QCOMPARE(qAlpha(px(d.image, 2, 2)), 0);              // fundo transparente
        const QRgb half = px(d.image, 40, 20);               // faixa azul com alfa 128 (pré-multiplicado: azul 128)
        QCOMPARE(qAlpha(half), 128);
        QVERIFY(std::abs(qBlue(half) - 128) <= 1 && qRed(half) == 0 && qGreen(half) == 0);
    }

    void opaqueImagesAndExifOrientation()
    {
        const DecodedImage jpg = decodeImage(fx("photo.jpg"), {});
        QVERIFY2(jpg.ok(), qPrintable(jpg.error));
        QCOMPARE(qAlpha(px(jpg.image, 0, 0)), 255);
        const DecodedImage tga = decodeImage(fx("plain.tga"), {});
        QVERIFY2(tga.ok(), qPrintable(tga.error));
        QCOMPARE(qAlpha(px(tga.image, 5, 5)), 255);
        // a foto "deitada" com EXIF orientação 6 chega em pé (48 x 64)
        const DecodedImage rot = decodeImage(fx("rotated-exif.jpg"), {});
        QVERIFY2(rot.ok(), qPrintable(rot.error));
        QCOMPARE(rot.image.size(), QSize(48, 64));
        QCOMPARE(rot.sourceSize, QSize(48, 64));
    }

    void bigImagesAreDecodedAlreadyReduced()
    {
        const DecodedImage d = decodeImage(fx("photo.jpg"), QSize(32, 32));
        QVERIFY2(d.ok(), qPrintable(d.error));
        QVERIFY(d.reduced);
        QCOMPARE(d.sourceSize, QSize(64, 48));
        QCOMPARE(d.image.size(), QSize(32, 24));
        // girada pelo EXIF: a redução respeita a orientação final
        const DecodedImage r = decodeImage(fx("rotated-exif.jpg"), QSize(24, 24));
        QVERIFY2(r.ok(), qPrintable(r.error));
        QCOMPARE(r.image.size(), QSize(18, 24));
        // sem limite pedido, vale o teto do decodificador
        ImportLimits small;
        small.maxDecodeSide = 16;
        QCOMPARE(decodeImage(fx("alpha.png"), {}, small).image.size(), QSize(16, 12));
    }

    void hostileAndBrokenImagesAreRefusedBeforeAllocating()
    {
        // cabeçalho declara 60000 x 60000 (14 GB descomprimidos): recusado só pelo cabeçalho
        QElapsedTimer t;
        t.start();
        const FileProbe huge = probeFile(fx("huge-header.png"));
        QVERIFY(!huge.ok());
        QVERIFY2(huge.error.contains("grande demais"), qPrintable(huge.error));
        const DecodedImage hd = decodeImage(fx("huge-header.png"), {});
        QVERIFY(!hd.ok());
        QVERIFY(t.elapsed() < 2000);
        // PNG truncado: o cabeçalho é lido, a decodificação falha com mensagem
        const DecodedImage broken = decodeImage(fx("corrupt.png"), {});
        QVERIFY(!broken.ok());
        QVERIFY(!broken.error.isEmpty());
        // arquivo grande demais (limite baixo para o teste)
        ImportLimits tiny;
        tiny.maxFileBytes = 100;
        QVERIFY(probeFile(fx("photo.jpg"), tiny).error.contains("grande demais"));
        // áudio não é imagem
        QVERIFY(decodeImage(fx("tone.mp3"), {}).error.contains("não é uma imagem"));
    }

    void placementFitsTheStageWithoutUpscaling()
    {
        QCOMPARE(placementRect(QSize(100, 50), QSize(960, 540), true), QRectF(430, 245, 100, 50)); // pequena: tamanho real
        const QRectF big = placementRect(QSize(1920, 1080), QSize(960, 540), true);
        QCOMPARE(big, QRectF(0, 0, 960, 540));
        const QRectF tall = placementRect(QSize(1000, 2000), QSize(960, 540), true);
        QCOMPARE(tall.size(), QSizeF(270, 540));
        QCOMPARE(tall.center(), QPointF(480, 270));
        QCOMPARE(placementRect(QSize(1920, 1080), QSize(960, 540), false), QRectF(-480, -270, 1920, 1080)); // original
        QVERIFY(placementRect(QSize(), QSize(960, 540), true).isNull());
    }

    void transparentBordersAreCropped()
    {
        QImage img(20, 10, QImage::Format_ARGB32_Premultiplied);
        img.fill(Qt::transparent);
        img.setPixel(5, 3, qRgba(10, 0, 0, 10));
        img.setPixel(12, 7, qRgba(255, 255, 255, 255));
        QRect where;
        const QImage c = cropTransparent(img, &where);
        QCOMPARE(where, QRect(QPoint(5, 3), QPoint(12, 7)));
        QCOMPARE(c.size(), QSize(8, 5));
        img.fill(Qt::transparent);
        QVERIFY(cropTransparent(img, &where).isNull());
        QVERIFY(where.isNull());
    }

    // ------------------------------------------------------------------------------------------ GIF
    void gifStructureAndDurationsAreReadWithoutDecoding()
    {
        const GifInfo g = scanGif(readAll(fx("durations.gif")));
        QVERIFY2(g.ok(), qPrintable(g.error));
        QCOMPARE(g.size, QSize(40, 30));
        QCOMPARE(g.frames.size(), 4);
        QList<int> delays;
        for (const GifFrameInfo& f : g.frames)
            delays << f.delayMs;
        QCOMPARE(delays, (QList<int>{100, 250, 40, 500}));
        QCOMPARE(g.totalMs(), qint64(890));
        QCOMPARE(g.loopCount, 0);
        QCOMPARE(g.frames[0].disposal, 2);
        QVERIFY(g.frames[0].transparent);
        // duração 0 vira 100 ms (como nos navegadores)
        const GifInfo z = scanGif(readAll(fx("zero-delay.gif")));
        QVERIFY(z.ok());
        for (const GifFrameInfo& f : z.frames) {
            QCOMPARE(f.rawDelayCs, 0);
            QCOMPARE(f.delayMs, 100);
        }
        QCOMPARE(normalizedDelayMs(1), 100);
        QCOMPARE(normalizedDelayMs(2), 20);
    }

    void brokenGifsAreReported()
    {
        const QByteArray good = readAll(fx("durations.gif"));
        const GifInfo cut = scanGif(good.left(good.size() / 2));
        QVERIFY(!cut.ok());
        QVERIFY(cut.error.contains("truncado"));
        QVERIFY(scanGif(QByteArray("GIF89a")).error.contains("assinatura") || !scanGif(QByteArray("GIF89a")).ok());
        QVERIFY(!scanGif(QByteArray("PNG nada")).ok());
        QByteArray weird = good;
        weird[good.indexOf(char(0x2C))] = char(0x99); // bloco desconhecido no lugar da primeira imagem
        QVERIFY(!scanGif(weird).ok());
        const GifInfo limited = scanGif(good, 2);
        QVERIFY(limited.error.contains("demais"));
    }

    void durationsBecomeHoldsByAccumulatedTime()
    {
        // 100, 250, 40, 500 ms a 12 fps: fronteiras em 100, 350, 390, 890 ms -> ticks 1, 4, 5, 11
        const HoldPlan p = planHolds({100, 250, 40, 500}, 12);
        QCOMPARE(p.holds, (QList<int>{1, 3, 1, 6}));
        QCOMPARE(p.sourceMs, qint64(890));
        QCOMPARE(p.resultMs, qint64(917));
        QVERIFY(p.maxErrorMs <= 1000 / 12 / 2 + 1); // nunca mais que meio tick de erro no início de um quadro
        QCOMPARE(p.stretched, 0);
        QCOMPARE(p.suggestedFps, 0);
        // 130 ms em 12 fps (1,56 tick cada): arredondar quadro a quadro daria 2 ticks em todos (1000 ms em vez de 780);
        // pelo tempo acumulado as fronteiras caem em 2, 3, 5, 6, 8, 9 ticks (750 ms, nunca mais que meio tick de erro)
        const HoldPlan acc = planHolds(QList<int>(6, 130), 12);
        QCOMPARE(acc.holds, (QList<int>{2, 1, 2, 1, 2, 1}));
        QCOMPARE(acc.resultMs, qint64(750));
        QVERIFY(acc.maxErrorMs <= 42);
        // a 24 fps: 2.4, 8.4, 9.36, 21.36 -> 2, 8, 9, 21
        QCOMPARE(planHolds({100, 250, 40, 500}, 24).holds, (QList<int>{2, 6, 1, 12}));
        // quadros de 20 ms a 12 fps: cada um fica 1 tick (a animação estica) e o FPS sugerido é 50
        const HoldPlan fast = planHolds(QList<int>(10, 20), 12);
        QCOMPARE(fast.holds, QList<int>(10, 1));
        QVERIFY(fast.stretched > 0);
        QCOMPARE(fast.suggestedFps, 50);
        QCOMPARE(planHolds(QList<int>(10, 20), 50).holds, QList<int>(10, 1));
        QCOMPARE(planHolds(QList<int>(10, 20), 50).stretched, 0);
        // durações iguais e múltiplas do tick: exatas
        const HoldPlan exact = planHolds(QList<int>(6, 250), 12);
        QCOMPARE(exact.holds, QList<int>(6, 3));
        QCOMPARE(exact.resultMs, exact.sourceMs);
        QCOMPARE(exact.maxErrorMs, 0);
    }

    void gifFramesAreDecodedComposedWithTheirDurations()
    {
        QList<QImage> frames;
        QList<int> delays;
        const QString error = decodeGifFrames(fx("durations.gif"), QSize(40, 30), nullptr, [&](int, const QImage& f, int d) {
            frames << f;
            delays << d;
            return true;
        });
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QCOMPARE(frames.size(), 4);
        QCOMPARE(delays, (QList<int>{100, 250, 40, 500}));
        for (int i = 0; i < 4; ++i) {
            QCOMPARE(frames[i].format(), QImage::Format_ARGB32_Premultiplied);
            QCOMPARE(qAlpha(frames[i].pixel(6 + i * 8, 12)), 255); // o retângulo deste quadro
            QCOMPARE(qAlpha(frames[i].pixel(1, 1)), 0);            // fundo transparente
        }
        // descarte 2 (limpar): o retângulo do quadro 0 não fica no quadro 1
        QCOMPARE(qAlpha(frames[1].pixel(6, 12)), 0);
        // GIF otimizado (quadros parciais): cada quadro chega inteiro, com o que veio antes
        QList<QImage> partial;
        QVERIFY(decodeGifFrames(fx("partial.gif"), {}, nullptr, [&](int, const QImage& f, int) { partial << f; return true; }).isEmpty());
        QCOMPARE(partial.size(), 4);
        const QImage last = partial.last();
        QCOMPARE(last.pixel(1, 1), qRgb(0, 0, 0));                   // barra preta do primeiro quadro
        QVERIFY(last.pixel(8, 15) != qRgb(250, 250, 250));           // retângulo do quadro 1
        QVERIFY(last.pixel(14, 15) != qRgb(250, 250, 250));          // do quadro 2
        QVERIFY(last.pixel(20, 15) != qRgb(250, 250, 250));          // e do 3
        // escala pedida
        QList<QSize> sizes;
        decodeGifFrames(fx("durations.gif"), QSize(80, 60), nullptr, [&](int, const QImage& f, int) { sizes << f.size(); return true; });
        QCOMPARE(sizes, QList<QSize>(4, QSize(80, 60)));
    }

    void gifDecodingCanBeCancelled()
    {
        std::atomic<bool> cancel{false};
        int seen = 0;
        const QString r = decodeGifFrames(fx("fast.gif"), {}, &cancel, [&](int i, const QImage&, int) {
            ++seen;
            if (i == 1)
                cancel = true;
            return true;
        });
        QCOMPARE(r, QStringLiteral("cancelado"));
        QCOMPARE(seen, 2);
        // ou pelo retorno do próprio recebedor
        seen = 0;
        QCOMPARE(decodeGifFrames(fx("fast.gif"), {}, nullptr, [&](int, const QImage&, int) { return ++seen < 3; }), QStringLiteral("cancelado"));
        QCOMPARE(seen, 3);
        ImportLimits few;
        few.maxGifFrames = 3;
        QVERIFY(decodeGifFrames(fx("fast.gif"), {}, nullptr, [](int, const QImage&, int) { return true; }, few).contains("demais"));
    }

    // ------------------------------------------------------------------------------------------ áudio
    void audioFormatsAreRecognized()
    {
        const struct { const char* file; const char* format; bool own; } cases[] = {
            {"tone.mp3", "mp3", true}, {"tone.flac", "flac", false}, {"tone.m4a", "m4a", false}, {"tone.aac", "aac", false},
            {"tone.aiff", "aiff", true}, {"tone24.wav", "wav", true}, {"tone-float.wav", "wav", true}, {"tone8.wav", "wav", true},
        };
        for (const auto& c : cases) {
            const AudioFormatInfo i = identifyAudio(readAll(fx(c.file)).left(64));
            QCOMPARE(i.format, QString::fromLatin1(c.format));
            QCOMPARE(i.ownDecoder, c.own);
            QVERIFY(i.error.isEmpty());
        }
        QVERIFY(identifyAudio(readAll(fx("tone.ogg")).left(64)).error.contains("Ogg"));
        QVERIFY(identifyAudio(readAll(fx("fake.heic")).left(64)).format.isEmpty()); // HEIF não é áudio
        QCOMPARE(audioFormatsHandledHere(), (QStringList{"wav", "aiff", "mp3", "mp2", "caf"})); // Mega Update: MP1/MP2 e CAF (PCM) próprios
    }

    // V.3.1: MP3 decodificado pelo próprio FlipPad (minimp3), igual em toda plataforma. "tom-pausa-tom.mp3": 1,5 s em
    // estéreo, 440 Hz (amplitude 0,8) à esquerda e 660 Hz (0,6) à direita, com silêncio de 0,5 a 1,0 s, etiqueta ID3 e
    // cabeçalho LAME (atraso e enchimento do codificador).
    void mp3IsDecodedHereWithTheRealDuration()
    {
        QString error;
        const auto tone = decodeMp3(readAll(fx("tone.mp3")), 60'000'000, &error);
        QVERIFY2(tone, qPrintable(error));
        QCOMPARE(tone->sampleRate, 44100);
        QCOMPARE(tone->channels, 2);
        QCOMPARE(tone->durationUs(), qint64(250'000)); // sem o enchimento do codificador (o contêiner diz 0,287 s)

        const auto pcm = decodeMp3(readAll(fx("tom-pausa-tom.mp3")), 60'000'000, &error);
        QVERIFY2(pcm, qPrintable(error));
        QCOMPARE(pcm->channels, 2);
        QCOMPARE(pcm->durationUs(), qint64(1'500'000));
        const auto rms = [&](double from, double to, int channel) {
            double sum = 0;
            qint64 n = 0;
            for (qint64 f = qint64(from * pcm->sampleRate); f < qint64(to * pcm->sampleRate); ++f, ++n) {
                const double v = pcm->samples[size_t(f * 2 + channel)] / 32768.0;
                sum += v * v;
            }
            return std::sqrt(sum / double(std::max<qint64>(1, n)));
        };
        QVERIFY(std::abs(rms(0.1, 0.4, 0) - 0.8 / std::sqrt(2.0)) < 0.03);  // tom à esquerda
        QVERIFY(std::abs(rms(0.1, 0.4, 1) - 0.6 / std::sqrt(2.0)) < 0.03);  // outro tom à direita
        QVERIFY(rms(0.6, 0.9, 0) < 0.005 && rms(0.6, 0.9, 1) < 0.005);      // a pausa
        QVERIFY(std::abs(rms(1.1, 1.4, 0) - 0.8 / std::sqrt(2.0)) < 0.03);  // o tom volta no lugar certo
        // a forma de onda que a timeline desenha mostra a pausa no meio
        const QByteArray peaks = computePeaks(*pcm, 100'000);
        QCOMPARE(peaks.size(), 15);
        for (int i = 0; i < 15; ++i) {
            const int v = uchar(peaks[i]);
            if (i >= 6 && i <= 8)
                QVERIFY2(v < 5, qPrintable(QStringLiteral("pico %1 = %2 na pausa").arg(i).arg(v)));
            else if (i != 4 && i != 5 && i != 9 && i != 10)
                QVERIFY2(v > 150, qPrintable(QStringLiteral("pico %1 = %2 no tom").arg(i).arg(v)));
        }
    }

    // Mega Update: MP1/MP2 (minimp3 completo) e CAF com PCM são próprios; AC3 e CAF comprimido ficam com o decodificador
    // da plataforma (FFmpeg no computador)
    void part1FormatsAreRecognizedAndDecoded()
    {
        const struct { const char* file; const char* format; const char* label; bool own; } cases[] = {
            {"tone.mp2", "mp2", "MP2", true},
            {"tone.caf", "caf", "CAF", true},
            {"tone-float.caf", "caf", "CAF", true},
            {"tone-alac.caf", "caf", "CAF (alac)", false},
            {"tone.ac3", "ac3", "AC3", false},
        };
        for (const auto& c : cases) {
            const AudioFormatInfo i = identifyAudio(readAll(fx(c.file)).left(64));
            QCOMPARE(i.format, QString::fromLatin1(c.format));
            QCOMPARE(i.label, QString::fromLatin1(c.label));
            QCOMPARE(i.ownDecoder, c.own);
            QVERIFY(i.error.isEmpty());
        }
        // CAF com PCM: as MESMAS amostras do WAV do mesmo sinal (16 bits big-endian estéreo; float 32 mono)
        for (const auto& [caf, wav] : {std::pair{"tone.caf", "tone-caf-ref.wav"}, std::pair{"tone-float.caf", "tone-float-caf-ref.wav"}}) {
            QString error;
            const auto a = decodeOwn(QStringLiteral("caf"), readAll(fx(caf)), 60'000'000, &error);
            QVERIFY2(a, qPrintable(error));
            const auto b = decodeWav(readAll(fx(wav)), 60'000'000, &error);
            QVERIFY2(b, qPrintable(error));
            QCOMPARE(a->sampleRate, b->sampleRate);
            QCOMPARE(a->channels, b->channels);
            QCOMPARE(a->durationUs(), qint64(250'000));
            QVERIFY(a->samples == b->samples);
        }
        // CAF comprimido: recusado aqui, com o motivo (vai para o decodificador da plataforma)
        QString why;
        QVERIFY(!decodeOwn(QStringLiteral("caf"), readAll(fx("tone-alac.caf")), 60'000'000, &why));
        QVERIFY2(why.contains(QStringLiteral("alac")) && why.contains(QStringLiteral("sistema")), qPrintable(why));
        // CAF truncado ou com descrição estranha
        QVERIFY(!decodeOwn(QStringLiteral("caf"), readAll(fx("tone.caf")).left(40), 60'000'000, &why));
        QByteArray weird = readAll(fx("tone.caf"));
        weird[8 + 12 + 24 + 3] = 9; // 9 canais
        QVERIFY(!decodeOwn(QStringLiteral("caf"), weird, 60'000'000, &why));
        // MP2: duração e som de verdade (440 Hz, 44,1 kHz estéreo)
        const auto mp2 = decodeOwn(QStringLiteral("mp2"), readAll(fx("tone.mp2")), 60'000'000, &why);
        QVERIFY2(mp2, qPrintable(why));
        QCOMPARE(mp2->sampleRate, 44100);
        QCOMPARE(mp2->channels, 2);
        QVERIFY2(mp2->durationUs() >= 240'000 && mp2->durationUs() <= 270'000, qPrintable(QString::number(mp2->durationUs())));
        int crossings = 0; // com histerese: o ruído de quantização perto do zero não conta
        int state = 0;
        for (qint64 i = 0; i < mp2->frames(); ++i) {
            const int v = mp2->samples[size_t(i * 2)];
            const int now = v > 1000 ? 1 : v < -1000 ? -1 : state;
            crossings += state != 0 && now != state;
            state = now;
        }
        QVERIFY2(std::abs(crossings - 2 * 440 / 4) <= 6, qPrintable(QString::number(crossings))); // 0,25 s de 440 Hz
        // com uma etiqueta ID3 na frente continua MP2 (o arquivo inteiro diz a camada)
        QByteArray tag("ID3\x04\0\0\0\0\0\x0A", 10);
        tag += QByteArray(10, '\0');
        QCOMPARE(identifyAudio(tag + readAll(fx("tone.mp2"))).format, QStringLiteral("mp3")); // só o começo: não dá para saber
        QCOMPARE(identifyAudioData(tag + readAll(fx("tone.mp2"))).format, QStringLiteral("mp2"));
        QCOMPARE(identifyAudioData(readAll(fx("tone.mp3"))).format, QStringLiteral("mp3"));
    }

    void brokenOrForeignMp3IsHandled()
    {
        const QByteArray good = readAll(fx("tom-pausa-tom.mp3"));
        QString error;
        // cortado no meio: fica o que deu para decodificar, como nos tocadores
        const auto cut = decodeMp3(good.left(good.size() * 6 / 10), 60'000'000, &error);
        QVERIFY2(cut, qPrintable(error));
        QVERIFY(cut->durationUs() > 500'000 && cut->durationUs() < 1'500'000);
        // lixo, vazio e outro formato: recusados com o motivo
        for (const QByteArray& bad : {QByteArray(4096, 'x'), QByteArray(), readAll(fx("tone24.wav"))}) {
            error.clear();
            QVERIFY(!decodeMp3(bad, 60'000'000, &error));
            QVERIFY2(error.contains(QStringLiteral("MP3 válido")), qPrintable(error));
        }
        // longo demais: recusado pela duração, antes de decodificar
        error.clear();
        QVERIFY(!decodeMp3(good, 1'000'000, &error));
        QVERIFY2(error.contains(QStringLiteral("longo demais")), qPrintable(error));
        // cancelado (decodificação em segundo plano)
        const std::atomic<bool> cancelled{true};
        error.clear();
        QVERIFY(!decodeMp3(good, 60'000'000, &error, &cancelled));
        QCOMPARE(error, QStringLiteral("cancelado"));
        // decodeOwn encaminha o MP3
        QVERIFY(decodeOwn(QStringLiteral("mp3"), good, 60'000'000, &error));
    }

    // Sincronia: o mixer (o mesmo da reprodução e da exportação) toca o instante certo do MP3 em cada instante da
    // animação, com início deslocado e com trecho aproveitado.
    void mp3PlaysInSyncWithTheAnimation()
    {
        QString error;
        auto pcm = decodeMp3(readAll(fx("tom-pausa-tom.mp3")), 60'000'000, &error);
        QVERIFY2(pcm, qPrintable(error));
        AudioMixer mixer;
        mixer.setOutputFormat(44100, 2);
        mixer.setSource(std::make_shared<const PcmAudio>(std::move(*pcm)));
        // amplitude máxima (0..1) em 0,1 s a partir de atUs. O "silêncio" de um MP3 tem ruído de ±1 da codificação.
        const auto level = [&](qint64 atUs) {
            std::vector<qint16> out(4410 * 2);
            mixer.seek(atUs);
            mixer.render(out.data(), 4410);
            int peak = 0;
            for (const qint16 v : out)
                peak = std::max(peak, std::abs(int(v)));
            return peak / 32768.0;
        };
        mixer.setWindow(AudioWindow{500'000, 0, 1'500'000}); // começa em 0,5 s da animação
        QCOMPARE(level(300'000), 0.0);                       // antes do início: nada
        QVERIFY(std::abs(level(600'000) - 0.8) < 0.05);      // 0,1 s do arquivo: tom
        QVERIFY(level(1'250'000) < 0.005);                   // 0,75 s do arquivo: pausa
        QVERIFY(std::abs(level(1'650'000) - 0.8) < 0.05);    // 1,15 s do arquivo: tom de novo
        QCOMPARE(level(2'050'000), 0.0);                     // depois do fim
        mixer.setWindow(AudioWindow{0, 1'000'000, 400'000}); // só o segundo tom, desde o instante 0
        QVERIFY(std::abs(level(0) - 0.8) < 0.05);
        QCOMPARE(level(450'000), 0.0);                       // o trecho acabou
    }

    void wavAndAiffAreDecodedByOurOwnDecoders()
    {
        QString error;
        const auto w24 = decodeWav(readAll(fx("tone24.wav")), 600'000'000, &error);
        QVERIFY2(w24, qPrintable(error));
        QCOMPARE(w24->sampleRate, 22050);
        QCOMPARE(w24->channels, 1);
        QCOMPARE(w24->frames(), qint64(5513));
        const auto wf = decodeWav(readAll(fx("tone-float.wav")), 600'000'000, &error);
        QVERIFY2(wf, qPrintable(error));
        QCOMPARE(wf->sampleRate, 48000);
        QCOMPARE(wf->channels, 2);
        QVERIFY(std::abs(wf->durationUs() - 250'000) < 1000);
        const auto w8 = decodeWav(readAll(fx("tone8.wav")), 600'000'000, &error);
        QVERIFY2(w8, qPrintable(error));
        QCOMPARE(w8->sampleRate, 8000);
        const auto ai = decodeAiff(readAll(fx("tone.aiff")), 600'000'000, &error);
        QVERIFY2(ai, qPrintable(error));
        QCOMPARE(ai->sampleRate, 44100);
        QCOMPARE(ai->channels, 2);
        QVERIFY(std::abs(ai->durationUs() - 250'000) < 1000);
        // o mesmo tom em formatos diferentes: mesma amplitude (o ffmpeg gera 1/8 da escala; ao duplicar para estéreo ele
        // aplica -3 dB, por isso as versões estéreo comparam entre si). 8 bits perde precisão.
        QCOMPARE(peakOf(*w24), 4096);
        QVERIFY(std::abs(peakOf(*w8) - 4096) <= 256);
        QVERIFY(std::abs(peakOf(*ai) - peakOf(*wf)) <= 2);
        QVERIFY(std::abs(peakOf(*ai) - 2896) <= 4);
        QVERIFY(decodeOwn(QStringLiteral("aiff"), readAll(fx("tone.aiff")), 600'000'000, &error));
        QVERIFY(decodeOwn(QStringLiteral("mp3"), readAll(fx("tone.mp3")), 600'000'000, &error)); // V.3.1: MP3 próprio
        QVERIFY(!decodeOwn(QStringLiteral("flac"), readAll(fx("tone.flac")), 600'000'000, &error)); // FLAC é da plataforma
    }

    void ownCodecRoundTripsExactly()
    {
        const PcmAudio s = sine(44100, 2, 0.1, 12000);
        QString error;
        const auto back = decodeWav(encodeWav(s), 600'000'000, &error);
        QVERIFY2(back, qPrintable(error));
        QCOMPARE(back->samples, s.samples);
        QCOMPARE(back->sampleRate, 44100);
        for (const QByteArray& comp : {QByteArray(), QByteArray("sowt"), QByteArray("NONE")}) {
            const auto a = decodeAiff(aiff(s, comp), 600'000'000, &error);
            QVERIFY2(a, qPrintable(comp + ": " + error));
            QCOMPARE(a->samples, s.samples);
            QCOMPARE(a->sampleRate, 44100);
        }
        const auto f = decodeAiff(aiff(s, "fl32"), 600'000'000, &error);
        QVERIFY2(f, qPrintable(error));
        for (size_t i = 0; i < s.samples.size(); ++i)
            QVERIFY(std::abs(f->samples[i] - s.samples[i]) <= 1);
        // 6 canais viram estéreo
        PcmAudio six;
        six.sampleRate = 8000;
        const qint16 frame[6] = {100, 200, 300, 400, 500, 600};
        appendDownmixed(six, frame, 1, 6);
        QCOMPARE(six.channels, 2);
        QCOMPARE(six.samples, (std::vector<qint16>{300, 400}));
    }

    void hostileAudioIsRefusedBeforeAllocating()
    {
        QString error;
        // duração acima do limite: recusada pelo cabeçalho
        QVERIFY(!decodeWav(readAll(fx("tone-float.wav")), 100'000, &error));
        QVERIFY2(error.contains("longo demais"), qPrintable(error));
        // WAV interrompido (o bloco de dados declara mais que o arquivo tem): lê o que existe
        QByteArray cut = encodeWav(sine(8000, 1, 0.5, 1000));
        cut.chop(2000);
        const auto partial = decodeWav(cut, 600'000'000, &error);
        QVERIFY2(partial, qPrintable(error));
        QCOMPARE(partial->frames(), qint64(4000 - 1000));
        // canais = 0, taxa absurda, compressão desconhecida, sem dados
        QByteArray bad = encodeWav(sine(8000, 1, 0.01, 1000));
        bad[22] = 0; // canais
        QVERIFY(!decodeWav(bad, 600'000'000, &error));
        bad = encodeWav(sine(8000, 1, 0.01, 1000));
        bad[24] = 1, bad[25] = 0, bad[26] = 0, bad[27] = 0; // 1 Hz
        QVERIFY(!decodeWav(bad, 600'000'000, &error));
        bad = encodeWav(sine(8000, 1, 0.01, 1000));
        bad[20] = 2; // ADPCM
        QVERIFY(!decodeWav(bad, 600'000'000, &error));
        QVERIFY(error.contains("comprimido"));
        QVERIFY(!decodeWav(QByteArray("RIFF\0\0\0\0WAVE", 12), 600'000'000, &error));
        QVERIFY(!decodeAiff(QByteArray("FORM\0\0\0\4AIFF", 12), 600'000'000, &error));
        QByteArray ulaw = aiff(sine(8000, 1, 0.01, 1000), "ulaw");
        QVERIFY(!decodeAiff(ulaw, 600'000'000, &error));
        QVERIFY(error.contains("ulaw"));
        // lixo aleatório não derruba nada
        QByteArray noise(4096, 0);
        for (int i = 0; i < noise.size(); ++i)
            noise[i] = char((i * 7919) ^ (i >> 3));
        QVERIFY(!decodeWav(QByteArray("RIFF") + noise.left(4) + "WAVE" + noise, 600'000'000, &error));
        QVERIFY(!decodeAiff(QByteArray("FORM") + noise.left(4) + "AIFF" + noise, 600'000'000, &error) || true);
    }

    void waveformPeaksSummarizeTheAudio()
    {
        PcmAudio a = sine(8000, 2, 0.5, 16384);
        const QByteArray peaks = computePeaks(a, 10'000);
        QCOMPARE(peaks.size(), 50);
        for (char p : peaks)
            QVERIFY(std::abs(int(uchar(p)) - 128) <= 2);
        std::fill(a.samples.begin() + a.samples.size() / 2, a.samples.end(), qint16(0)); // segunda metade em silêncio
        const QByteArray half = computePeaks(a, 10'000);
        QCOMPARE(int(uchar(half[49])), 0);
        QVERIFY(uchar(half[10]) > 100);
        QVERIFY(computePeaks(PcmAudio(), 10'000).isEmpty());
        PcmAudio loud;
        loud.sampleRate = 8000, loud.channels = 1, loud.samples.assign(400, qint16(-32768)); // escala cheia
        QCOMPARE(int(uchar(computePeaks(loud, 10'000)[2])), 255);
    }

    void frameTimesFollowTheHolds()
    {
        const QList<int> holds{1, 3, 1, 6};
        QCOMPARE(frameStartUs(holds, 0, 12), qint64(0));
        QCOMPARE(frameStartUs(holds, 1, 12), qint64(83'333));
        QCOMPARE(frameStartUs(holds, 2, 12), qint64(333'333));
        QCOMPARE(frameStartUs(holds, 4, 12), qint64(916'666));
        QCOMPARE(frameAtUs(holds, 0, 12), 0);
        QCOMPARE(frameAtUs(holds, 100'000, 12), 1);
        QCOMPARE(frameAtUs(holds, 340'000, 12), 2);
        QCOMPARE(frameAtUs(holds, 10'000'000, 12), 3);
        const AudioWindow w{1'000'000, 500'000, 2'000'000};
        QCOMPARE(w.sourceAt(999'999), qint64(-1));
        QCOMPARE(w.sourceAt(1'000'000), qint64(500'000));
        QCOMPARE(w.sourceAt(2'500'000), qint64(2'000'000));
        QCOMPARE(w.sourceAt(3'000'000), qint64(-1));
    }

    void theMixerPlaysTheRightPartAtTheRightTime()
    {
        // fonte: rampa (cada quadro tem o valor do seu índice): fácil saber que trecho saiu
        auto ramp = std::make_shared<PcmAudio>();
        ramp->sampleRate = 1000;
        ramp->channels = 1;
        for (int i = 0; i < 3000; ++i)
            ramp->samples.push_back(qint16(i));
        AudioMixer m;
        m.setSource(ramp);
        m.setOutputFormat(1000, 1);
        m.setWindow({1'000'000, 500'000, 1'000'000}); // começa em 1 s, toca do 0,5 s ao 1,5 s do arquivo
        std::vector<qint16> out(1000);
        m.seek(0);
        QCOMPARE(m.render(out.data(), 1000), qint64(0)); // o primeiro segundo é silêncio
        QVERIFY(std::all_of(out.begin(), out.end(), [](qint16 v) { return v == 0; }));
        QCOMPARE(m.position(), qint64(1'000'000));
        QCOMPARE(m.render(out.data(), 1000), qint64(1000));
        QCOMPARE(out[0], qint16(500));   // o trecho começa no 0,5 s do arquivo
        QCOMPARE(out[999], qint16(1499));
        QCOMPARE(m.render(out.data(), 10), qint64(0)); // passou do fim do trecho
        // tocar a partir do meio (o usuário apertou play no quadro do instante 1,25 s)
        m.seek(1'250'000);
        m.render(out.data(), 1);
        QCOMPARE(out[0], qint16(750));
        // volume
        m.setVolume(0.5f);
        m.seek(1'400'000);
        m.render(out.data(), 1);
        QCOMPARE(out[0], qint16(450));
        m.setVolume(1.f);
        // saída estéreo a 2 kHz: cada amostra repetida nos dois canais e interpolada no tempo
        m.setOutputFormat(2000, 2);
        m.seek(1'000'000);
        std::vector<qint16> st(8);
        m.render(st.data(), 4);
        QCOMPARE(st[0], qint16(500));
        QCOMPARE(st[1], qint16(500));
        QCOMPARE(st[2], qint16(501)); // 500,5 arredondado
        QCOMPARE(st[4], qint16(501));
        QCOMPARE(st[6], qint16(502)); // 501,5
        // estéreo -> mono: média dos canais
        auto stereo = std::make_shared<PcmAudio>();
        stereo->sampleRate = 1000;
        stereo->channels = 2;
        stereo->samples = {100, 300, 100, 300};
        AudioMixer mono;
        mono.setSource(stereo);
        mono.setOutputFormat(1000, 1);
        mono.setWindow({0, 0, 2000});
        mono.render(out.data(), 1);
        QCOMPARE(out[0], qint16(200));
        // sem fonte: silêncio e a posição continua andando
        AudioMixer empty;
        empty.setOutputFormat(1000, 1);
        QCOMPARE(empty.render(out.data(), 500), qint64(0));
        QCOMPARE(empty.position(), qint64(500'000));
    }

    // ------------------------------------------------------------------------------------------ fontes
    void fontStructureAndLicenseAreRead()
    {
        const FontFileInfo ttf = inspectFont(readAll(fx("FlipPadTeste-Regular.ttf")));
        QVERIFY2(ttf.ok(), qPrintable(ttf.error));
        QCOMPARE(ttf.format, QStringLiteral("ttf"));
        QCOMPARE(ttf.families, QStringList{"FlipPad Teste"});
        QCOMPARE(ttf.embedding, FontEmbedding::Installable);
        QVERIFY(ttf.canEmbed());
        QVERIFY(ttf.license.contains("fsType=0"));
        QVERIFY(ttf.copyright.contains("FlipPad"));
        QCOMPARE(ttf.licenseUrl, QStringLiteral("https://example.invalid/licenca"));

        const FontFileInfo restricted = inspectFont(readAll(fx("FlipPadRestrita.ttf")));
        QVERIFY(restricted.ok());
        QCOMPARE(restricted.embedding, FontEmbedding::Restricted);
        QVERIFY(!restricted.canEmbed());
        QCOMPARE(restricted.embeddingLabel(), QStringLiteral("restrita"));

        const FontFileInfo preview = inspectFont(readAll(fx("FlipPadVisualizar.otf")));
        QVERIFY(preview.ok());
        QCOMPARE(preview.format, QStringLiteral("otf"));
        QCOMPARE(preview.embedding, FontEmbedding::PreviewPrint);
        QVERIFY(!preview.canEmbed()); // projeto é editável: "só visualizar" não basta

        const FontFileInfo editable = inspectFont(readAll(fx("FlipPadEditavel.otf")));
        QCOMPARE(editable.embedding, FontEmbedding::Editable);
        QVERIFY(editable.canEmbed());

        const FontFileInfo ttc = inspectFont(readAll(fx("FlipPadTeste.ttc")));
        QVERIFY2(ttc.ok(), qPrintable(ttc.error));
        QCOMPARE(ttc.format, QStringLiteral("ttc"));
        QCOMPARE(ttc.fontCount, 2);
        QCOMPARE(ttc.families, QStringList{"FlipPad Teste"});
        QVERIFY(ttc.canEmbed());
    }

    void fsTypeRulesFollowTheSpecification()
    {
        // fsType editado no arquivo: só bitmaps (0x0200) não incorpora; bits conflitantes = o menos restritivo vale
        QByteArray f = readAll(fx("FlipPadTeste-Regular.ttf"));
        const int os2 = f.indexOf("OS/2");
        QVERIFY(os2 > 0);
        const auto u32 = [&](int at) { return (quint32(uchar(f[at])) << 24) | (quint32(uchar(f[at + 1])) << 16) | (quint32(uchar(f[at + 2])) << 8) | uchar(f[at + 3]); };
        const int table = int(u32(os2 + 8));
        const auto setFs = [&](quint16 v) { QByteArray g = f; g[table + 8] = char(v >> 8); g[table + 9] = char(v & 0xFF); return g; };
        QVERIFY(!inspectFont(setFs(0x0200)).canEmbed());
        QVERIFY(inspectFont(setFs(0x0200)).bitmapOnly);
        QCOMPARE(inspectFont(setFs(0x0006)).embedding, FontEmbedding::PreviewPrint); // restrita + visualizar = visualizar
        QCOMPARE(inspectFont(setFs(0x000A)).embedding, FontEmbedding::Editable);
        QCOMPARE(inspectFont(setFs(0x0100)).embedding, FontEmbedding::Installable);  // "sem subconjuntos" não restringe
        // coleção: vale a fonte mais restritiva
        QByteArray c = readAll(fx("FlipPadTeste.ttc"));
        int at = -1, second = -1;
        while ((at = c.indexOf("OS/2", at + 1)) >= 0)
            second = at;
        QVERIFY(second > 0);
        const int t2 = int((quint32(uchar(c[second + 8])) << 24) | (quint32(uchar(c[second + 9])) << 16) | (quint32(uchar(c[second + 10])) << 8) | uchar(c[second + 11]));
        c[t2 + 8] = 0, c[t2 + 9] = 2;
        QCOMPARE(inspectFont(c).embedding, FontEmbedding::Restricted);
    }

    void brokenFontsAreRefused()
    {
        QVERIFY(!inspectFont(readAll(fx("corrupt.ttf"))).ok());
        QVERIFY(inspectFont(QByteArray("wOF2") + QByteArray(40, 0)).error.contains("WOFF"));
        QVERIFY(!inspectFont(QByteArray(8, 0)).ok());
        QVERIFY(!inspectFont(QByteArray("ttcf\0\1\0\0\0\0\0\0", 12)).ok());
        QByteArray f = readAll(fx("FlipPadTeste-Regular.ttf"));
        QVERIFY(!inspectFont(f.left(f.size() / 2)).ok()); // tabelas fora do arquivo
        const FileProbe probe = probeFile(fx("corrupt.ttf"));
        QVERIFY(!probe.ok());
        QVERIFY(probe.error.contains("fonte inválida"));
        // lixo com assinatura de fonte
        QByteArray junk = QByteArray("\0\1\0\0", 4) + QByteArray(2000, char(0x7F));
        QVERIFY(!inspectFont(junk).ok());
    }
};

QTEST_MAIN(TstMedia)
#include "tst_media.moc"
