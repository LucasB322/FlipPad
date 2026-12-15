// V.3 fase 8 — arquivos REAIS (adaptador FFmpeg + codificadores próprios) conferidos por leitores INDEPENDENTES do
// código que os gravou: ffprobe e ffmpeg de linha de comando (outro processo), MediaInfo (outra biblioteca de análise)
// e Pillow (outro decodificador de GIF, PNG, TIFF, TGA, BMP e JPEG). Sem uma ferramenta, o caso que depende dela é pulado.
#include <atomic>
#include <algorithm>
#include <functional>
#include <cmath>

#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>

#include "ExportFixtures.h"
#include "drawing/Paper.h"
#include "export/ExportPipeline.h"
#include "ffmpeg/FfmpegBackend.h"

using namespace flippad;
using namespace flippad::testing;

namespace {

QByteArray run(const QString& program, const QStringList& args, int timeoutMs = 60000, int* exitCode = nullptr)
{
    QProcess p;
    p.start(program, args);
    if (!p.waitForFinished(timeoutMs)) {
        p.kill();
        p.waitForFinished();
    }
    if (exitCode)
        *exitCode = p.exitCode();
    return p.readAllStandardOutput();
}

bool has(const QString& tool)
{
    return !QStandardPaths::findExecutable(tool).isEmpty();
}

QJsonObject ffprobe(const QString& file)
{
    return QJsonDocument::fromJson(run(QStringLiteral("ffprobe"), {"-v", "error", "-count_packets", "-show_streams", "-show_format", "-of", "json", file})).object();
}

QJsonObject stream(const QJsonObject& probe, const QString& type)
{
    for (const QJsonValue& v : probe.value("streams").toArray())
        if (v.toObject().value("codec_type").toString() == type)
            return v.toObject();
    return {};
}

QJsonObject mediainfoTrack(const QString& file, const QString& type)
{
    const QJsonObject root = QJsonDocument::fromJson(run(QStringLiteral("mediainfo"), {"--Output=JSON", file})).object();
    for (const QJsonValue& v : root.value("media").toObject().value("track").toArray())
        if (v.toObject().value("@type").toString() == type)
            return v.toObject();
    return {};
}

// Quadros decodificados pelo ffmpeg de linha de comando, em RGBA.
QList<QImage> decodeFrames(const QString& file, QSize size)
{
    const QByteArray raw = run(QStringLiteral("ffmpeg"), {"-v", "error", "-i", file, "-f", "rawvideo", "-pix_fmt", "rgba", "-"}, 120000);
    const qsizetype frameBytes = qsizetype(size.width()) * size.height() * 4;
    QList<QImage> out;
    for (qsizetype at = 0; at + frameBytes <= raw.size(); at += frameBytes)
        out << QImage(reinterpret_cast<const uchar*>(raw.constData() + at), size.width(), size.height(), QImage::Format_RGBA8888).copy();
    return out;
}

std::vector<qint16> decodeAudio(const QString& file)
{
    const QByteArray raw = run(QStringLiteral("ffmpeg"), {"-v", "error", "-i", file, "-map", "0:a", "-f", "s16le", "-ac", "2", "-ar", "48000", "-"});
    std::vector<qint16> out(size_t(raw.size() / 2));
    std::memcpy(out.data(), raw.constData(), out.size() * 2);
    return out;
}

QJsonObject pillow(const QString& kind, const QString& file, const QList<QPoint>& points = {})
{
    QStringList args{QStringLiteral(FLIPPAD_TEST_TOOLS_DIR "/inspect_media.py"), kind, file};
    for (const QPoint& p : points)
        args << QStringLiteral("%1,%2").arg(p.x()).arg(p.y());
    return QJsonDocument::fromJson(run(QStringLiteral("python3"), args)).object();
}

QRgb rgbaAt(const QJsonArray& pixels, int i)
{
    const QJsonArray c = pixels.at(i).toArray();
    return qRgba(c.at(0).toInt(), c.at(1).toInt(), c.at(2).toInt(), c.at(3).toInt());
}

int frameIn(const QImage& img, int frames, double scale = 1.0)
{
    for (int i = 0; i < frames; ++i) {
        const QPoint p(int((16 + 24 * i) * scale), int(16 * scale));
        if (p.x() < img.width() && colorDistance(img.pixel(p), frameColor(i).rgb()) < 48)
            return i;
    }
    return -1;
}

double psnr(const QImage& a, const QImage& b)
{
    double se = 0;
    const QImage x = a.convertToFormat(QImage::Format_RGB32), y = b.convertToFormat(QImage::Format_RGB32);
    for (int j = 0; j < x.height(); ++j)
        for (int i = 0; i < x.width(); ++i) {
            const QRgb p = x.pixel(i, j), q = y.pixel(i, j);
            const int dr = qRed(p) - qRed(q), dg = qGreen(p) - qGreen(q), db = qBlue(p) - qBlue(q);
            se += dr * dr + dg * dg + db * db;
        }
    const double mse = se / (3.0 * x.width() * x.height());
    return mse <= 0 ? 99 : 10 * std::log10(255.0 * 255.0 / mse);
}

QStringList leftovers(const QString& dir)
{
    return QDir(dir).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot);
}

} // namespace

class TstExportFiles : public QObject {
    Q_OBJECT
    std::unique_ptr<MediaBackend> backend_ = createFfmpegBackend(true);
    QTemporaryDir dir_;

    ExportOutcome exportTo(const ExportDoc& d, const ExportSettings& s, const QString& name, std::atomic_bool* cancelFlag = nullptr,
                           const std::function<void(const ExportProgressInfo&)>& progress = {})
    {
        ExportJob job;
        job.snapshot = d.snapshot();
        job.settings = s;
        job.target = dir_.filePath(name);
        std::atomic_bool local{false};
        return runExport(job, backend_.get(), cancelFlag ? *cancelFlag : local, progress);
    }
    void needTools(const QStringList& tools)
    {
        for (const QString& t : tools)
            if (!has(t))
                QSKIP(qPrintable(QStringLiteral("%1 não instalado").arg(t)));
    }

private slots:
    void initTestCase()
    {
        QElapsedTimer t;
        t.start();
        const MediaCapabilities& caps = backend_->capabilities();
        qInfo("%s (capacidades em %lld ms)", qPrintable(caps.backend), t.elapsed());
        for (const VideoEncoderInfo& e : caps.video)
            qInfo("  vídeo: %s%s", qPrintable(e.label), e.alpha ? " (alfa)" : "");
        qInfo("  áudio: AAC=%s PCM=%s", caps.aac ? qPrintable(caps.aacEncoder) : "não", caps.pcm ? "sim" : "não");
    }

    void onlyEncodersThatReallyOpenAreAdvertised()
    {
        needTools({"ffmpeg", "ffprobe"});
        const MediaCapabilities& caps = backend_->capabilities();
        QVERIFY(!caps.video.isEmpty());
        const QString listed = QString::fromUtf8(run(QStringLiteral("ffmpeg"), {"-hide_banner", "-encoders"}));
        for (const VideoEncoderInfo& e : caps.video)
            QVERIFY2(listed.contains(QLatin1Char(' ') + e.encoder + QLatin1Char(' ')), qPrintable(e.encoder));
        // sem GPU NVIDIA/Intel neste ambiente: os encoders de GPU existem na biblioteca mas NÃO abrem -> recusados
        qInfo("abriram: %s; recusados: %s", qPrintable(caps.workingEncoders.join(", ")), qPrintable(caps.rejectedEncoders.join(", ")));
        if (listed.contains(QLatin1String(" h264_nvenc ")))
            QVERIFY2(caps.rejectedEncoders.contains(QStringLiteral("h264_nvenc")), "NVENC sem placa deveria ter sido recusado");
        for (const VideoEncoderInfo& e : caps.video) {
            QVERIFY2(!caps.rejectedEncoders.contains(e.encoder), qPrintable(e.encoder));
            QVERIFY(caps.workingEncoders.contains(e.encoder));
        }
        for (const QString& r : caps.rejectedEncoders)
            QVERIFY(!caps.workingEncoders.contains(r));
        // combinações: ProRes só em MOV; PCM só em MOV (as que o FlipPad oferece)
        QVERIFY(!caps.supports(VideoContainer::Mp4, VideoCodec::ProRes));
        QVERIFY(!caps.supports(VideoContainer::Mp4, VideoCodec::H264, AudioCodec::Pcm));
        if (caps.pcm)
            QVERIFY(caps.supports(VideoContainer::Mov, VideoCodec::H264, AudioCodec::Pcm));
        // e cada codec anunciado grava de verdade, em cada contêiner em que é oferecido
        ExportDoc d(QSize(64, 48), 2);
        d.markFrames(8);
        for (const VideoEncoderInfo& e : caps.video)
            for (VideoContainer c : {VideoContainer::Mp4, VideoContainer::Mov}) {
                if (!caps.supports(c, e.codec))
                    continue;
                ExportSettings s;
                s.kind = ExportKind::Video;
                s.video.codec = e.codec;
                s.video.container = c;
                const QString name = QStringLiteral("%1.%2").arg(e.encoder, videoContainerSuffix(c));
                const ExportOutcome r = exportTo(d, s, name);
                QVERIFY2(r.ok, qPrintable(name + ": " + r.error));
                const QString codec = stream(ffprobe(dir_.filePath(name)), "video").value("codec_name").toString();
                QCOMPARE(codec, e.codec == VideoCodec::H264 ? QStringLiteral("h264") : e.codec == VideoCodec::Hevc ? QStringLiteral("hevc") : QStringLiteral("prores"));
            }
    }

    void mp4H264WithAacIsReadIdenticallyByFfprobeAndMediaInfo()
    {
        needTools({"ffmpeg", "ffprobe", "mediainfo"});
        if (!backend_->capabilities().encoderFor(VideoCodec::H264))
            QSKIP("sem H.264");
        ExportDoc d(QSize(320, 180), 8);
        d.markFrames();
        d.doc.setFrameHold(3, 4);
        QVERIFY(setSingleAudio(d.doc, trackFromWav(clickWav(2.0, 0.2), 2.0, 0)));
        ExportSettings s;
        s.kind = ExportKind::Video;
        s.resolution = {ResolutionPreset::Custom, 640, 0};
        const ExportOutcome r = exportTo(d, s, QStringLiteral("h264.mp4"));
        QVERIFY2(r.ok, qPrintable(r.error));
        const QString file = dir_.filePath(QStringLiteral("h264.mp4"));
        const int ticks = 11; // 8 quadros, um deles com 4 ticks
        const QJsonObject probe = ffprobe(file);
        const QJsonObject v = stream(probe, "video"), a = stream(probe, "audio");
        QCOMPARE(v.value("codec_name").toString(), QStringLiteral("h264"));
        QCOMPARE(v.value("width").toInt(), 640);
        QCOMPARE(v.value("height").toInt(), 360);
        QCOMPARE(v.value("pix_fmt").toString(), QStringLiteral("yuv420p"));
        QCOMPARE(v.value("r_frame_rate").toString(), QStringLiteral("12/1"));
        QCOMPARE(v.value("nb_read_packets").toString().toInt(), ticks);
        QCOMPARE(v.value("color_space").toString(), QStringLiteral("bt709"));
        QCOMPARE(a.value("codec_name").toString(), QStringLiteral("aac"));
        QCOMPARE(a.value("sample_rate").toString(), QStringLiteral("48000"));
        QVERIFY(std::abs(probe.value("format").toObject().value("duration").toString().toDouble() - ticks / 12.0) < 0.03);
        // MediaInfo (outra implementação de leitura do MP4) concorda
        const QJsonObject mv = mediainfoTrack(file, "Video"), ma = mediainfoTrack(file, "Audio");
        QCOMPARE(mv.value("Format").toString(), QStringLiteral("AVC"));
        QCOMPARE(mv.value("Width").toString(), QStringLiteral("640"));
        QCOMPARE(mv.value("Height").toString(), QStringLiteral("360"));
        QCOMPARE(mv.value("FrameRate").toString().toDouble(), 12.0);
        QCOMPARE(mv.value("FrameCount").toString().toInt(), ticks);
        QCOMPARE(ma.value("Format").toString(), QStringLiteral("AAC"));
        QVERIFY(std::abs(ma.value("Duration").toString().toDouble() - ticks / 12.0) < 0.05);
        // os quadros decodificados vêm na ordem certa, com as exposições
        const QList<QImage> frames = decodeFrames(file, QSize(640, 360));
        QCOMPARE(frames.size(), ticks);
        QList<int> order;
        for (const QImage& f : frames)
            order << frameIn(f, 8, 2.0);
        QCOMPARE(order, (QList<int>{0, 1, 2, 3, 3, 3, 3, 4, 5, 6, 7}));
    }

    void hevcPingPongDecodesForwardThenBackWithTheAppleTag()
    {
        needTools({"ffmpeg", "ffprobe"});
        if (!backend_->capabilities().encoderFor(VideoCodec::Hevc))
            QSKIP("sem HEVC");
        ExportDoc d(QSize(160, 64), 5);
        d.markFrames();
        ExportSettings s;
        s.kind = ExportKind::Video;
        s.video.codec = VideoCodec::Hevc;
        s.playback = ExportPlayback::PingPong;
        const ExportOutcome r = exportTo(d, s, QStringLiteral("hevc.mp4"));
        QVERIFY2(r.ok, qPrintable(r.error));
        const QString file = dir_.filePath(QStringLiteral("hevc.mp4"));
        QCOMPARE(stream(ffprobe(file), "video").value("codec_tag_string").toString(), QStringLiteral("hvc1"));
        QList<int> order;
        for (const QImage& f : decodeFrames(file, QSize(160, 64)))
            order << frameIn(f, 5);
        QCOMPARE(order, (QList<int>{0, 1, 2, 3, 4, 3, 2, 1, 0})); // a ponta (4) não se repete
    }

    void proresWithAlphaKeepsTransparencyAndNeverThePaper()
    {
        needTools({"ffmpeg", "ffprobe", "mediainfo"});
        const VideoEncoderInfo* prores = backend_->capabilities().encoderFor(VideoCodec::ProRes);
        if (!prores || !prores->alpha)
            QSKIP("sem ProRes com alfa");
        ExportDoc d(QSize(128, 64), 3);
        d.markFrames();
        ExportSettings s;
        s.kind = ExportKind::Video;
        s.video.container = VideoContainer::Mov;
        s.video.codec = VideoCodec::ProRes;
        s.video.proresProfile = ProResProfile::P4444;
        s.transparent = true;
        ExportOutcome r = exportTo(d, s, QStringLiteral("alfa.mov"));
        QVERIFY2(r.ok, qPrintable(r.error));
        QString file = dir_.filePath(QStringLiteral("alfa.mov"));
        const QJsonObject v = stream(ffprobe(file), "video");
        QVERIFY2(v.value("pix_fmt").toString().startsWith(QLatin1String("yuva444p")), qPrintable(v.value("pix_fmt").toString()));
        QCOMPARE(mediainfoTrack(file, "Video").value("Format").toString(), QStringLiteral("ProRes"));
        QVERIFY(mediainfoTrack(file, "Video").value("Format_Profile").toString().contains(QLatin1String("4444")));
        QList<QImage> frames = decodeFrames(file, QSize(128, 64));
        QCOMPARE(frames.size(), 3);
        for (int i = 0; i < 3; ++i) {
            QCOMPARE(qAlpha(frames[i].pixel(100, 50)), 0);      // fundo: transparente, sem papel
            QCOMPARE(qAlpha(frames[i].pixel(16 + 24 * i, 16)), 255);
            QVERIFY(colorDistance(frames[i].pixel(16 + 24 * i, 16), frameColor(i).rgb()) <= 6);
        }
        // sem transparência (422 HQ): opaco, com o papel
        s.transparent = false;
        s.video.proresProfile = ProResProfile::Hq;
        r = exportTo(d, s, QStringLiteral("opaco.mov"));
        QVERIFY2(r.ok, qPrintable(r.error));
        file = dir_.filePath(QStringLiteral("opaco.mov"));
        QVERIFY(!stream(ffprobe(file), "video").value("pix_fmt").toString().startsWith(QLatin1String("yuva")));
        frames = decodeFrames(file, QSize(128, 64));
        QCOMPARE(qAlpha(frames[0].pixel(100, 50)), 255);
        QVERIFY(colorDistance(frames[0].pixel(100, 50), paperColor().rgb()) <= 3);
    }

    void audioStaysInSyncWithTheFrames_data()
    {
        QTest::addColumn<int>("container");
        QTest::addColumn<int>("codec");
        QTest::addColumn<int>("toleranceSamples");
        QTest::newRow("MP4 + AAC") << int(VideoContainer::Mp4) << int(AudioCodec::Aac) << 144; // 3 ms
        QTest::newRow("MOV + PCM") << int(VideoContainer::Mov) << int(AudioCodec::Pcm) << 1;
    }
    void audioStaysInSyncWithTheFrames()
    {
        needTools({"ffmpeg", "ffprobe"});
        QFETCH(int, container);
        QFETCH(int, codec);
        QFETCH(int, toleranceSamples);
        if (!backend_->capabilities().encoderFor(VideoCodec::H264))
            QSKIP("sem H.264");
        // 24 quadros a 12 fps; o quadro 6 (0,5 s) é um clarão branco; o áudio começa no quadro 6 e o clique está a 50 ms
        // depois do início aproveitado do arquivo (trecho começa em 0,25 s; clique do arquivo em 0,30 s) -> 0,55 s
        ExportDoc d(QSize(96, 64), 24);
        d.fill(6, QRect(0, 0, 96, 64), QColor(255, 255, 255));
        for (int i = 0; i < 24; ++i)
            if (i != 6)
                d.fill(i, QRect(0, 0, 96, 64), QColor(20, 20, 20));
        AudioTrack t = trackFromWav(clickWav(2.0, 0.30), 2.0, 6);
        t.trimStartUs = 250'000;
        QVERIFY(setSingleAudio(d.doc, t));
        ExportSettings s;
        s.kind = ExportKind::Video;
        s.video.container = VideoContainer(container);
        s.video.audio = AudioCodec(codec);
        const QString name = QStringLiteral("sync-%1.%2").arg(codec).arg(videoContainerSuffix(s.video.container));
        const ExportOutcome r = exportTo(d, s, name);
        QVERIFY2(r.ok, qPrintable(r.error));
        const QString file = dir_.filePath(name);
        const std::vector<qint16> pcm = decodeAudio(file);
        const qint64 onset = firstLoudFrame(pcm.data(), qint64(pcm.size() / 2), 2);
        QVERIFY2(std::abs(onset - 26400) <= toleranceSamples, qPrintable(QStringLiteral("clique na amostra %1 (esperado 26400)").arg(onset)));
        // o vídeo: o clarão é exatamente o 7º quadro decodificado (instante 0,5 s)
        const QList<QImage> frames = decodeFrames(file, QSize(96, 64));
        QCOMPARE(frames.size(), 24);
        for (int i = 0; i < 24; ++i)
            QCOMPARE(qGray(frames[i].pixel(48, 32)) > 128, i == 6);
        // a duração do áudio é a do vídeo (2 s)
        QVERIFY2(std::abs(double(pcm.size() / 2) / 48000.0 - 2.0) < 0.03, qPrintable(QString::number(double(pcm.size() / 2) / 48000.0)));
        QCOMPARE(stream(ffprobe(file), "audio").value("codec_name").toString(),
                 codec == int(AudioCodec::Aac) ? QStringLiteral("aac") : QStringLiteral("pcm_s16le"));
    }

    void theFrameRateIsWrittenExactly_data()
    {
        QTest::addColumn<int>("fps");
        QTest::newRow("5 fps") << 5;
        QTest::newRow("24 fps") << 24;
        QTest::newRow("60 fps") << 60;
    }
    void theFrameRateIsWrittenExactly()
    {
        needTools({"ffprobe", "mediainfo"});
        QFETCH(int, fps);
        ExportDoc d(QSize(64, 64), 7, fps);
        d.markFrames(8);
        ExportSettings s;
        s.kind = ExportKind::Video;
        const QString name = QStringLiteral("fps%1.mp4").arg(fps);
        const ExportOutcome r = exportTo(d, s, name);
        QVERIFY2(r.ok, qPrintable(r.error));
        const QJsonObject v = stream(ffprobe(dir_.filePath(name)), "video");
        QCOMPARE(v.value("r_frame_rate").toString(), QStringLiteral("%1/1").arg(fps));
        QCOMPARE(v.value("avg_frame_rate").toString(), QStringLiteral("%1/1").arg(fps));
        QCOMPARE(v.value("nb_read_packets").toString().toInt(), 7);
        QCOMPARE(mediainfoTrack(dir_.filePath(name), "Video").value("FrameRate").toString().toDouble(), double(fps));
    }

    void higherQualityMeansHigherFidelityAndLargerFiles()
    {
        needTools({"ffmpeg"});
        if (!backend_->capabilities().encoderFor(VideoCodec::H264))
            QSKIP("sem H.264");
        // conteúdo difícil: degradê + ruído determinístico
        ExportDoc d(QSize(256, 144), 2);
        QImage noise(256, 144, QImage::Format_ARGB32_Premultiplied);
        quint32 seed = 1;
        for (int y = 0; y < 144; ++y)
            for (int x = 0; x < 256; ++x) {
                seed = seed * 1664525u + 1013904223u;
                const int n = int(seed >> 27);
                noise.setPixel(x, y, qRgb(std::min(255, x + n), std::min(255, y + n), std::min(255, (x + y) / 2 + n)));
            }
        for (int f = 0; f < 2; ++f) {
            Stroke st;
            st.id = d.doc.allocateStrokeId();
            st.brush.tool = ToolType::Fill;
            st.brush.engine = BrushEngine::Dab;
            st.patch = StrokeRenderer::makePatch(noise, QPoint(0, 0), noise.rect());
            d.doc.setCel(d.doc.frameAt(f).id(), d.topLayer(), CelContent::create(d.doc.allocateContentId(), {st}));
        }
        ExportSettings s;
        s.kind = ExportKind::Video;
        const QImage reference = ExportFrameSource(d.snapshot(), s).finished(0);
        QMap<int, double> fidelity;
        QMap<int, qint64> bytes;
        for (ExportQuality q : {ExportQuality::Low, ExportQuality::Max}) {
            s.video.quality = q;
            const QString name = QStringLiteral("q%1.mp4").arg(int(q));
            const ExportOutcome r = exportTo(d, s, name);
            QVERIFY2(r.ok, qPrintable(r.error));
            fidelity[int(q)] = psnr(decodeFrames(dir_.filePath(name), QSize(256, 144)).first(), reference);
            bytes[int(q)] = r.bytes;
        }
        qInfo("H.264 PSNR: baixa %.1f dB (%lld bytes), máxima %.1f dB (%lld bytes)", fidelity[0], bytes[0], fidelity[3], bytes[3]);
        QVERIFY(fidelity[3] > fidelity[0] + 3.0);
        QVERIFY(fidelity[3] > 38.0);
        QVERIFY(bytes[3] > bytes[0]);
    }

    void gifsAreReadByPillowWithDurationsLoopPingPongPaletteAndTransparency()
    {
        if (!has(QStringLiteral("python3")) || pillow("image", QStringLiteral(FLIPPAD_TEST_TOOLS_DIR "/../data/import/alpha.png")).isEmpty())
            QSKIP("Pillow indisponível");
        ExportDoc d(QSize(128, 48), 4, 10);
        d.markFrames();
        d.doc.setFrameHold(1, 3);
        ExportSettings s;
        s.kind = ExportKind::Gif;
        s.playback = ExportPlayback::PingPong;
        s.transparent = true;
        s.gif.colors = 8;
        s.gif.loopCount = 0;
        ExportOutcome r = exportTo(d, s, QStringLiteral("pp.gif"));
        QVERIFY2(r.ok, qPrintable(r.error));
        QList<QPoint> points;
        for (int i = 0; i < 4; ++i)
            points << QPoint(16 + 24 * i, 16);
        points << QPoint(120, 44); // fundo
        QJsonObject g = pillow("gif", dir_.filePath(QStringLiteral("pp.gif")), points);
        QCOMPARE(g.value("n_frames").toInt(), 6); // 0 1 2 3 2 1
        QCOMPARE(g.value("loop").toInt(), 0);
        QVERIFY(g.value("distinct_colors").toInt() <= 7);
        const QList<int> expectMs{100, 300, 100, 100, 100, 300};
        const QList<int> expectFrame{0, 1, 2, 3, 2, 1};
        const QJsonArray frames = g.value("frames").toArray();
        for (int i = 0; i < 6; ++i) {
            const QJsonObject f = frames.at(i).toObject();
            QCOMPARE(f.value("duration").toInt(), expectMs[i]);
            const QJsonArray px = f.value("pixels").toArray();
            QCOMPARE(qAlpha(rgbaAt(px, 4)), 0);                      // fundo transparente, sem papel nem xadrez
            QCOMPARE(qAlpha(rgbaAt(px, expectFrame[i])), 255);       // o bloco do quadro certo aparece...
            for (int k = 0; k < 4; ++k)
                if (k != expectFrame[i])
                    QCOMPARE(qAlpha(rgbaAt(px, k)), 0);              // ...e os outros não ficaram por trás (descarte)
        }
        // durações personalizadas + tocar uma vez + paleta personalizada (todas as cores no arquivo vêm dela)
        s.playback = ExportPlayback::OneShot;
        s.transparent = false;
        s.gif.timing = GifTiming::Custom;
        s.gif.customDelayMs = {{d.doc.frameAt(0).id(), 1000}, {d.doc.frameAt(2).id(), 70}};
        s.gif.defaultCustomDelayMs = 200;
        s.gif.loopCount = -1;
        s.gif.paletteMode = GifPaletteMode::Custom;
        s.gif.customPalette = parsePalette(QStringLiteral("#000000 #ffffff #ff0000 #00ff00 #0000ff #ffff00"));
        s.gif.dither = GifDither::Ordered;
        s.gif.ditherStrength = 0.6;
        r = exportTo(d, s, QStringLiteral("custom.gif"));
        QVERIFY2(r.ok, qPrintable(r.error));
        g = pillow("gif", dir_.filePath(QStringLiteral("custom.gif")), points);
        QVERIFY(!g.contains("loop") || g.value("loop").isNull());
        QList<int> ms;
        for (const QJsonValue& f : g.value("frames").toArray())
            ms << f.toObject().value("duration").toInt();
        QCOMPARE(ms, (QList<int>{1000, 200, 70, 200}));
        const QStringList allowed{"#000000", "#ffffff", "#ff0000", "#00ff00", "#0000ff", "#ffff00"};
        for (const QJsonValue& c : g.value("colors").toArray())
            QVERIFY2(allowed.contains(c.toString()), qPrintable(c.toString()));
    }

    void imagesAreReadByPillowAtTheChosenResolution()
    {
        if (!has(QStringLiteral("python3")) || pillow("image", QStringLiteral(FLIPPAD_TEST_TOOLS_DIR "/../data/import/alpha.png")).isEmpty())
            QSKIP("Pillow indisponível");
        ExportDoc d(QSize(320, 180), 2);
        d.markFrames();
        struct Case {
            ImageFormat format;
            ResolutionPreset preset;
            QSize size;
            bool alpha;
        };
        const QList<Case> cases = {{ImageFormat::Png, ResolutionPreset::P2160, QSize(3840, 2160), true},
                                   {ImageFormat::Tiff, ResolutionPreset::P480, QSize(853, 480), true},
                                   {ImageFormat::Tga, ResolutionPreset::P720, QSize(1280, 720), true},
                                   {ImageFormat::Bmp, ResolutionPreset::Document, QSize(320, 180), false},
                                   {ImageFormat::Jpg, ResolutionPreset::P1080, QSize(1920, 1080), false}};
        for (const Case& c : cases) {
            if (!imageFormatAvailable(c.format))
                continue;
            ExportSettings s;
            s.kind = ExportKind::Image;
            s.imageFormat = c.format;
            s.resolution = {c.preset, 0, 0};
            s.transparent = c.alpha;
            const QString name = QStringLiteral("img.%1").arg(imageFormatSuffix(c.format));
            const ExportOutcome r = exportTo(d, s, name);
            QVERIFY2(r.ok, qPrintable(name + ": " + r.error));
            const double k = double(c.size.height()) / 180.0;
            const QJsonObject info = pillow("image", dir_.filePath(name), {QPoint(int(16 * k), int(16 * k)), QPoint(c.size.width() - 3, c.size.height() - 3)});
            QVERIFY2(!info.isEmpty(), qPrintable(name));
            QCOMPARE(info.value("size").toArray().at(0).toInt(), c.size.width());
            QCOMPARE(info.value("size").toArray().at(1).toInt(), c.size.height());
            const QJsonArray px = info.value("pixels").toArray();
            QVERIFY2(colorDistance(rgbaAt(px, 0), frameColor(0).rgb()) <= 8, qPrintable(name));
            if (c.alpha)
                QCOMPARE(qAlpha(rgbaAt(px, 1)), 0);
            else
                QVERIFY2(qAlpha(rgbaAt(px, 1)) == 255 && colorDistance(rgbaAt(px, 1), paperColor().rgb()) <= 6, qPrintable(name));
            if (c.format == ImageFormat::Bmp)
                QCOMPARE(info.value("mode").toString(), QStringLiteral("RGB"));
        }
    }

    void cancellingARealEncodeLeavesNoTrace()
    {
        if (!backend_->capabilities().encoderFor(VideoCodec::H264))
            QSKIP("sem H.264");
        QTemporaryDir sub;
        ExportDoc d(QSize(640, 360), 60);
        d.markFrames();
        ExportJob job;
        job.snapshot = d.snapshot();
        job.settings.kind = ExportKind::Video;
        job.settings.resolution = {ResolutionPreset::P1080, 0, 0};
        job.target = sub.filePath(QStringLiteral("longo.mp4"));
        std::atomic_bool cancel{false};
        const ExportOutcome r = runExport(job, backend_.get(), cancel, [&](const ExportProgressInfo& p) {
            if (p.stage == ExportStage::Rendering && p.done == 15)
                cancel = true;
        });
        QVERIFY(r.cancelled);
        QVERIFY(leftovers(sub.path()).isEmpty());
    }

    void aFolderThatDisappearsMidwayIsReportedAndTheNextExportRecovers()
    {
        if (!backend_->capabilities().encoderFor(VideoCodec::H264))
            QSKIP("sem H.264");
        QTemporaryDir root;
        const QString folder = root.filePath(QStringLiteral("destino"));
        QVERIFY(QDir().mkpath(folder));
        ExportDoc d(QSize(320, 180), 40);
        d.markFrames();
        ExportJob job;
        job.snapshot = d.snapshot();
        job.settings.kind = ExportKind::Video;
        job.target = QDir(folder).filePath(QStringLiteral("v.mp4"));
        std::atomic_bool cancel{false};
        bool removed = false;
        ExportOutcome r = runExport(job, backend_.get(), cancel, [&](const ExportProgressInfo& p) {
            if (!removed && p.stage == ExportStage::Rendering && p.done == 5) {
                removed = QDir(folder).removeRecursively(); // o pendrive saiu, a pasta foi apagada...
            }
        });
        QVERIFY(removed);
        QVERIFY(!r.ok && !r.cancelled);
        QVERIFY2(!r.error.isEmpty(), "sem mensagem de erro");
        qInfo("mensagem: %s", qPrintable(r.error));
        QVERIFY(!QFileInfo::exists(job.target));
        // recuperação: com a pasta de volta, a mesma exportação conclui
        QVERIFY(QDir().mkpath(folder));
        r = runExport(job, backend_.get(), cancel);
        QVERIFY2(r.ok, qPrintable(r.error));
        QCOMPARE(leftovers(folder), QStringList{QStringLiteral("v.mp4")});
    }

    void audioFromCompressedFormatsIsDecodedByTheAdapter()
    {
        needTools({"ffmpeg"});
        // um MP3 de verdade (gerado pelo ffmpeg) entra no vídeo pelo decodificador do adaptador
        const QString mp3 = dir_.filePath(QStringLiteral("tom.mp3"));
        int code = -1;
        run(QStringLiteral("ffmpeg"), {"-v", "error", "-y", "-f", "lavfi", "-i", "sine=frequency=440:duration=1", "-ac", "2", mp3}, 60000, &code);
        QFile f(mp3);
        if (code != 0 || !f.open(QIODevice::ReadOnly))
            QSKIP("ffmpeg não gerou o MP3");
        QString error;
        const auto pcm = backend_->decodeAudio(f.readAll(), 60'000'000, &error);
        QVERIFY2(pcm, qPrintable(error));
        QCOMPARE(pcm->channels, 2);
        QVERIFY(std::abs(pcm->durationUs() - 1'000'000) < 60'000);
        QVERIFY(!backend_->decodeAudio(QByteArray("isto não é áudio"), 1'000'000, &error));
    }
};

QTEST_MAIN(TstExportFiles)
#include "tst_exportfiles.moc"
