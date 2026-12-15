#include "app/ExportController.h"
#include <algorithm>

#include <mutex>
#include <numeric>

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QFuture>
#include <QPromise>
#include <QQmlEngine>
#include <QQuickImageProvider>
#include <QStandardPaths>
#include <QThreadPool>

#ifdef FLIPPAD_HAS_FFMPEG
#include "ffmpeg/FfmpegBackend.h"
#endif
#include "domain/TsanAnnotations.h"

namespace flippad {

std::shared_ptr<MediaBackend> createPlatformMediaBackend()
{
#ifdef FLIPPAD_HAS_FFMPEG
#ifndef FLIPPAD_PRORES_SOFTWARE
#define FLIPPAD_PRORES_SOFTWARE 1
#endif
    return std::shared_ptr<MediaBackend>(createFfmpegBackend(FLIPPAD_PRORES_SOFTWARE != 0));
#else
    return nullptr;
#endif
}

// ------------------------------------------------------------------ prévia compartilhada

struct ExportController::Store {
    std::mutex mutex;
    QImage preview;
    QHash<int, QImage> thumbs; // por quadro do projeto
    QList<int> stepFrames;     // passo -> quadro do projeto
    std::atomic<quint64> latestPreview{0};
    std::atomic<quint64> latestThumbs{0};
    std::atomic<quint64> readyPreview{0}; // última prévia pronta (geração)
    int handoff = 0;                      // ficha das marcas de entrega para o ThreadSanitizer
    // usados só na thread da prévia (um trabalho por vez)
    std::unique_ptr<ExportFrameSource> source;
    std::shared_ptr<const ExportSnapshot> sourceSnapshot;
    ExportSettings sourceSettings;
    std::unique_ptr<ExportFrameSource> thumbSource;
    std::shared_ptr<const ExportSnapshot> thumbSnapshot;
    ExportSettings thumbSettings;
};

namespace {

class ExportImageProvider : public QQuickImageProvider {
public:
    explicit ExportImageProvider(std::shared_ptr<ExportController::Store> store)
        : QQuickImageProvider(QQuickImageProvider::Image)
        , store_(std::move(store))
    {
    }
    QImage requestImage(const QString& id, QSize* size, const QSize& requested) override
    {
        QImage img;
        const QStringList parts = id.split(QLatin1Char('/'));
        if (parts.value(0) == QLatin1String("checker")) { // só da interface: atrás da prévia, nunca no arquivo
            img = QImage(16, 16, QImage::Format_RGB32);
            img.fill(QColor(0xEE, 0xEE, 0xEE));
            for (int y = 0; y < 16; ++y)
                for (int x = 0; x < 16; ++x)
                    if ((x < 8) != (y < 8))
                        img.setPixel(x, y, qRgb(0xC8, 0xC8, 0xC8));
        } else if (store_) {
            std::lock_guard lock(store_->mutex);
            if (parts.value(0) == QLatin1String("preview")) {
                img = store_->preview;
            } else if (parts.value(0) == QLatin1String("thumb")) {
                const int step = parts.value(2).toInt();
                img = store_->thumbs.value(store_->stepFrames.value(step, -1));
            }
        }
        if (img.isNull()) {
            img = QImage(1, 1, QImage::Format_ARGB32_Premultiplied);
            img.fill(Qt::transparent);
        }
        if (size)
            *size = img.size();
        if (requested.isValid() && !requested.isEmpty() && (img.width() > requested.width() || img.height() > requested.height()))
            img = img.scaled(requested, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        return img;
    }

private:
    std::shared_ptr<ExportController::Store> store_;
};

template <typename E>
struct Names {
    E value;
    const char* id;
};

constexpr Names<ExportKind> kKinds[] = {{ExportKind::Video, "video"}, {ExportKind::Gif, "gif"}, {ExportKind::Image, "image"}, {ExportKind::ImageSequence, "sequence"}};
constexpr Names<ImageFormat> kFormats[] = {{ImageFormat::Png, "png"}, {ImageFormat::Jpg, "jpg"}, {ImageFormat::Tiff, "tiff"}, {ImageFormat::Tga, "tga"}, {ImageFormat::Bmp, "bmp"}, {ImageFormat::Webp, "webp"}};
constexpr Names<ResolutionPreset> kPresets[] = {{ResolutionPreset::Document, "document"}, {ResolutionPreset::P480, "480p"}, {ResolutionPreset::P720, "720p"},
                                                {ResolutionPreset::P1080, "1080p"}, {ResolutionPreset::P2160, "4k"}, {ResolutionPreset::Custom, "custom"}};
constexpr Names<ExportPlayback> kPlayback[] = {{ExportPlayback::OneShot, "oneshot"}, {ExportPlayback::PingPong, "pingpong"}};
constexpr Names<VideoContainer> kContainers[] = {{VideoContainer::Mp4, "mp4"}, {VideoContainer::Mov, "mov"}};
constexpr Names<VideoCodec> kCodecs[] = {{VideoCodec::H264, "h264"}, {VideoCodec::Hevc, "hevc"}, {VideoCodec::ProRes, "prores"}};
constexpr Names<AudioCodec> kAudio[] = {{AudioCodec::None, "none"}, {AudioCodec::Aac, "aac"}, {AudioCodec::Pcm, "pcm"}};
constexpr Names<ProResProfile> kProfiles[] = {{ProResProfile::Proxy, "proxy"}, {ProResProfile::Lt, "lt"}, {ProResProfile::Standard, "422"},
                                              {ProResProfile::Hq, "hq"}, {ProResProfile::P4444, "4444"}, {ProResProfile::P4444Xq, "4444xq"}};
constexpr Names<ExportQuality> kQualities[] = {{ExportQuality::Low, "low"}, {ExportQuality::Medium, "medium"}, {ExportQuality::High, "high"}, {ExportQuality::Max, "max"}};
constexpr Names<GifDither> kDither[] = {{GifDither::None, "none"}, {GifDither::FloydSteinberg, "floyd"}, {GifDither::Ordered, "ordered"}};

template <typename E, size_t N>
QString idOf(const Names<E> (&table)[N], E value)
{
    for (const auto& n : table)
        if (n.value == value)
            return QString::fromLatin1(n.id);
    return {};
}

template <typename E, size_t N>
bool valueOf(const Names<E> (&table)[N], const QString& id, E* out)
{
    for (const auto& n : table)
        if (id == QLatin1String(n.id)) {
            *out = n.value;
            return true;
        }
    return false;
}

QVariantMap entry(const QString& id, const QString& label, bool enabled = true, const QString& note = {})
{
    return {{QStringLiteral("id"), id}, {QStringLiteral("label"), label}, {QStringLiteral("enabled"), enabled}, {QStringLiteral("note"), note}};
}

QString seconds(double s)
{
    return QLocale(QLocale::Portuguese, QLocale::Brazil).toString(s, 'f', s < 10 ? 2 : 1) + QStringLiteral(" s");
}

ExportSettings withoutDelays(ExportSettings s)
{
    s.gif.customDelayMs.clear(); // as durações não mudam a imagem
    s.gif.timing = GifTiming::Auto;
    s.gif.defaultCustomDelayMs = 100;
    return s;
}

} // namespace

// ------------------------------------------------------------------ controlador

struct ExportController::Job {
    std::atomic_bool cancel{false};
    QFuture<void> future;
    std::atomic<int> stage{0}, done{0}, total{0};
    std::atomic_bool progressPosted{false};
    ExportOutcome outcome;   // escrito pela thread de trabalho ANTES do aviso de fim (marca RELEASE/ACQUIRE)
    ExportSettings settings; // escrito na thread da interface antes de começar
};

ExportController::ExportController(EditorController* editor, QObject* parent)
    : QObject(parent)
    , editor_(editor)
    , backend_(createPlatformMediaBackend())
    , store_(std::make_shared<Store>())
    , previewPool_(std::make_unique<QThreadPool>())
    , job_(std::make_unique<Job>())
{
    previewPool_->setMaxThreadCount(1); // um trabalho por vez: as fontes de quadros da prévia são de uma thread só
    QString pictures = QStandardPaths::writableLocation(QStandardPaths::MoviesLocation);
    if (pictures.isEmpty())
        pictures = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    if (pictures.isEmpty())
        pictures = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    exportFolder_ = pictures + QStringLiteral("/FlipPad");
    previewTimer_.setSingleShot(true);
    previewTimer_.setInterval(60);
    connect(&previewTimer_, &QTimer::timeout, this, &ExportController::requestPreview);
    settings_.kind = ExportKind::Gif; // vira Vídeo quando as capacidades chegarem (se houver encoder)
    takeSnapshot();
    if (backend_) {
        const auto backend = backend_;
        capsFuture_ = std::async(std::launch::async, [this, backend] {
            backend->capabilities(); // abre cada encoder candidato (fora da thread da interface)
            QMetaObject::invokeMethod(this, "onCapabilitiesDetected", Qt::QueuedConnection);
        });
    } else {
        capsReady_ = true;
    }
    normalize();
    refreshInfo();
}

void ExportController::onCapabilitiesDetected()
{
    if (!capsReady_)
        waitForCapabilities(); // já calculadas: não espera nada
}

void ExportController::waitForCapabilities()
{
    if (capsReady_)
        return;
    if (backend_)
        backend_->capabilities(); // bloqueia só se a detecção ainda estiver rodando
    capsReady_ = true;
    if (!kindChosen_ && backend_ && !backend_->capabilities().video.isEmpty())
        settings_.kind = ExportKind::Video;
    normalize();
    refreshInfo();
    emit optionsChanged();
}

ExportController::~ExportController()
{
    store_->latestPreview = 0;
    store_->latestThumbs = 0;
    previewPool_->clear();
    previewPool_->waitForDone();
    if (capsFuture_.valid())
        capsFuture_.wait();
    if (job_->future.isValid())
        job_->future.waitForFinished();
}

void ExportController::setMediaBackend(std::shared_ptr<MediaBackend> backend)
{
    if (capsFuture_.valid())
        capsFuture_.wait();
    backend_ = std::move(backend);
    capsReady_ = false;
    waitForCapabilities();
    normalize();
    refreshInfo();
    emit optionsChanged();
}

void ExportController::installImageProvider(QQmlEngine* engine, ExportController* controller)
{
    engine->addImageProvider(QStringLiteral("flipexport"), new ExportImageProvider(controller ? controller->store_ : nullptr));
}

const MediaCapabilities* ExportController::caps() const
{
    return backend_ && capsReady_ ? &backend_->capabilities() : nullptr; // nunca espera a detecção aqui
}

void ExportController::takeSnapshot()
{
    const AnimationDocument* doc = editor_->document();
    auto snap = std::make_shared<ExportSnapshot>();
    snap->settings = doc->settings();
    snap->scene = doc->scene();
    snap->currentFrame = doc->currentIndex();
    snapshot_ = std::move(snap);
}

void ExportController::open()
{
    waitForCapabilities();
    editor_->engine()->endStroke(); // o traço em andamento entra no instantâneo
    takeSnapshot();
    if (!open_) {
        open_ = true;
        emit openChanged();
    }
    previewStep_ = std::clamp(snapshot_->currentFrame, 0, std::max(0, int(snapshot_->scene.frames.size()) - 1));
    emit previewStepChanged();
    normalize();
    refreshInfo();
    emit optionsChanged();
    requestThumbnails();
    requestPreview();
}

void ExportController::close()
{
    if (!open_)
        return;
    open_ = false;
    store_->latestPreview = 0;
    store_->latestThumbs = 0;
    emit openChanged();
}

QVariantMap ExportController::options() const
{
    const ExportSettings& s = settings_;
    QString loop = s.gif.loopCount == 0 ? QStringLiteral("forever") : s.gif.loopCount < 0 || s.gif.loopCount == 1 ? QStringLiteral("once") : QStringLiteral("count");
    return {
        {"kind", idOf(kKinds, s.kind)},
        {"imageFormat", idOf(kFormats, s.imageFormat)},
        {"jpegQuality", s.jpegQuality},
        {"expandHolds", s.expandHolds},
        {"resolution", idOf(kPresets, s.resolution.preset)},
        {"customWidth", s.resolution.customWidth},
        {"customHeight", s.resolution.customHeight},
        {"playback", idOf(kPlayback, s.playback)},
        {"transparent", s.transparent},
        {"includeAudio", s.includeAudio},
        {"container", idOf(kContainers, s.video.container)},
        {"codec", idOf(kCodecs, s.video.codec)},
        {"proresProfile", idOf(kProfiles, s.video.proresProfile)},
        {"quality", idOf(kQualities, s.video.quality)},
        {"audioCodec", idOf(kAudio, s.video.audio)},
        {"gifColors", s.gif.colors},
        {"gifPaletteMode", s.gif.paletteMode == GifPaletteMode::Custom ? QStringLiteral("custom") : QStringLiteral("adaptive")},
        {"gifPalette", gifPaletteText_},
        {"gifAlphaThreshold", s.gif.alphaThreshold},
        {"gifTiming", s.gif.timing == GifTiming::Custom ? QStringLiteral("custom") : QStringLiteral("auto")},
        {"gifDefaultDelay", s.gif.defaultCustomDelayMs},
        {"gifLoop", loop},
        {"gifLoopCount", std::max(2, s.gif.loopCount)},
        {"gifDither", idOf(kDither, s.gif.dither)},
        {"gifDitherStrength", int(std::lround(s.gif.ditherStrength * 100))},
        {"fileName", fileName_},
    };
}

void ExportController::set(const QString& key, const QVariant& value)
{
    ExportSettings& s = settings_;
    const QString str = value.toString();
    const int n = value.toInt();
    const ExportSettings before = withoutDelays(s);
    if (key == QLatin1String("kind")) {
        valueOf(kKinds, str, &s.kind);
        kindChosen_ = true;
    }
    else if (key == QLatin1String("imageFormat"))
        valueOf(kFormats, str, &s.imageFormat);
    else if (key == QLatin1String("jpegQuality"))
        s.jpegQuality = std::clamp(n, 1, 100);
    else if (key == QLatin1String("expandHolds"))
        s.expandHolds = value.toBool();
    else if (key == QLatin1String("resolution")) {
        const QSize current = snapshot_ ? exportSize(QSize(snapshot_->settings.canvasWidth, snapshot_->settings.canvasHeight), s.resolution,
                                                     exportUsesEvenSize(s))
                                        : QSize();
        valueOf(kPresets, str, &s.resolution.preset);
        if (s.resolution.preset == ResolutionPreset::Custom && s.resolution.customWidth <= 0 && s.resolution.customHeight <= 0)
            s.resolution.customWidth = current.width(); // começa do tamanho que estava valendo
    }
    else if (key == QLatin1String("customWidth")) { // a outra medida sai da proporção
        s.resolution.customWidth = std::clamp(n, 0, kMaxExportSide);
        s.resolution.customHeight = 0;
        s.resolution.preset = ResolutionPreset::Custom;
    } else if (key == QLatin1String("customHeight")) {
        s.resolution.customHeight = std::clamp(n, 0, kMaxExportSide);
        s.resolution.customWidth = 0;
        s.resolution.preset = ResolutionPreset::Custom;
    } else if (key == QLatin1String("playback"))
        valueOf(kPlayback, str, &s.playback);
    else if (key == QLatin1String("transparent"))
        s.transparent = value.toBool();
    else if (key == QLatin1String("includeAudio"))
        s.includeAudio = value.toBool();
    else if (key == QLatin1String("container"))
        valueOf(kContainers, str, &s.video.container);
    else if (key == QLatin1String("codec"))
        valueOf(kCodecs, str, &s.video.codec);
    else if (key == QLatin1String("proresProfile"))
        valueOf(kProfiles, str, &s.video.proresProfile);
    else if (key == QLatin1String("quality"))
        valueOf(kQualities, str, &s.video.quality);
    else if (key == QLatin1String("audioCodec"))
        valueOf(kAudio, str, &s.video.audio);
    else if (key == QLatin1String("gifColors"))
        s.gif.colors = std::clamp(n, GifSettings::kMinColors, GifSettings::kMaxColors);
    else if (key == QLatin1String("gifPaletteMode"))
        s.gif.paletteMode = str == QLatin1String("custom") ? GifPaletteMode::Custom : GifPaletteMode::Adaptive;
    else if (key == QLatin1String("gifPalette")) {
        gifPaletteText_ = str;
        s.gif.customPalette = parsePalette(str);
    } else if (key == QLatin1String("gifAlphaThreshold"))
        s.gif.alphaThreshold = std::clamp(n, 1, 255);
    else if (key == QLatin1String("gifTiming"))
        s.gif.timing = str == QLatin1String("custom") ? GifTiming::Custom : GifTiming::Auto;
    else if (key == QLatin1String("gifDefaultDelay"))
        s.gif.defaultCustomDelayMs = std::clamp(n, 10, 60000);
    else if (key == QLatin1String("gifLoop"))
        s.gif.loopCount = str == QLatin1String("forever") ? 0 : str == QLatin1String("once") ? -1 : std::max(2, s.gif.loopCount);
    else if (key == QLatin1String("gifLoopCount"))
        s.gif.loopCount = std::clamp(n, 2, 1000);
    else if (key == QLatin1String("gifDither"))
        valueOf(kDither, str, &s.gif.dither);
    else if (key == QLatin1String("gifDitherStrength"))
        s.gif.ditherStrength = std::clamp(n, 0, 100) / 100.0;
    else if (key == QLatin1String("fileName"))
        fileName_ = str.trimmed();
    normalize();
    refreshInfo();
    emit optionsChanged();
    const ExportSettings after = withoutDelays(s);
    if (!(before == after) && open_) {
        if (before.transparent != after.transparent || before.kind != after.kind || before.imageFormat != after.imageFormat ||
            before.playback != after.playback || before.gif.loopCount != after.gif.loopCount)
            requestThumbnails();
        schedulePreview();
    }
}

void ExportController::setSettings(const ExportSettings& settings)
{
    settings_ = settings;
    gifPaletteText_ = paletteToText(settings.gif.customPalette);
    normalize();
    refreshInfo();
    emit optionsChanged();
    if (open_) {
        requestThumbnails();
        schedulePreview();
    }
}

void ExportController::normalize()
{
    ExportSettings& s = settings_;
    const MediaCapabilities* c = caps();
    if (s.kind == ExportKind::Video && (!c || c->video.isEmpty()))
        s.kind = ExportKind::Gif;
    if ((s.kind == ExportKind::Image || s.kind == ExportKind::ImageSequence) && !imageFormatAvailable(s.imageFormat))
        s.imageFormat = ImageFormat::Png;
    if (c && !c->video.isEmpty()) {
        if (!c->supports(s.video.container, s.video.codec)) { // o codec escolhido não vai neste contêiner: o primeiro que vai
            for (const VideoEncoderInfo& e : c->video)
                if (c->supports(s.video.container, e.codec)) {
                    s.video.codec = e.codec;
                    break;
                }
        }
        if (!c->supports(s.video.container, s.video.codec)) // nenhum: troca o contêiner
            for (VideoContainer k : {VideoContainer::Mp4, VideoContainer::Mov})
                if (c->supports(k, s.video.codec))
                    s.video.container = k;
        if (s.video.audio != AudioCodec::None && !c->supports(s.video.container, s.video.codec, s.video.audio))
            s.video.audio = c->supports(s.video.container, s.video.codec, AudioCodec::Aac) ? AudioCodec::Aac
                            : c->supports(s.video.container, s.video.codec, AudioCodec::Pcm) ? AudioCodec::Pcm
                                                                                              : AudioCodec::None;
    }
    if (s.transparent && !exportTransparencyAvailable(s, c))
        s.transparent = false;
    if (snapshot_)
        plan_ = buildPlan(snapshot_->holds(), s.playback, exportLoops(s));
    {
        std::lock_guard lock(store_->mutex);
        store_->stepFrames.clear();
        for (const PlanStep& p : plan_)
            store_->stepFrames << p.frame;
    }
    if (previewStep_ >= plan_.size()) {
        previewStep_ = std::max(0, int(plan_.size()) - 1);
        emit previewStepChanged();
    }
}

void ExportController::refreshInfo()
{
    const ExportSettings& s = settings_;
    const MediaCapabilities* c = caps();
    QVariantMap i;
    const bool video = c && !c->video.isEmpty();
    i["videoAvailable"] = video;
    i["capabilitiesReady"] = capsReady_;
    i["videoReason"] = !backend_ ? QStringLiteral("Esta compilação não tem FFmpeg: exporte GIF ou imagens.")
                       : !capsReady_ ? QStringLiteral("Verificando os codecs deste aparelho…")
                       : !video  ? QStringLiteral("Nenhum encoder de vídeo funciona neste aparelho.")
                                 : QString();
    i["backend"] = c ? c->backend : QString();
    const QSize doc = snapshot_ ? QSize(snapshot_->settings.canvasWidth, snapshot_->settings.canvasHeight) : QSize();
    const QSize out = exportSize(doc, s.resolution, exportUsesEvenSize(s));
    i["documentWidth"] = doc.width();
    i["documentHeight"] = doc.height();
    i["outputWidth"] = out.width();
    i["outputHeight"] = out.height();
    i["upscaled"] = out.width() > doc.width() || out.height() > doc.height();
    QString why;
    i["transparencyAvailable"] = exportTransparencyAvailable(s, c, &why);
    i["transparencyReason"] = why;
    QVariantList containers, codecs, profiles, audio, formats;
    if (video) {
        for (VideoContainer k : c->containers)
            containers << entry(idOf(kContainers, k), videoContainerName(k));
        for (VideoCodec k : {VideoCodec::H264, VideoCodec::Hevc, VideoCodec::ProRes})
            if (const VideoEncoderInfo* e = c->encoderFor(k)) // só o que existe de verdade aparece
                codecs << entry(idOf(kCodecs, k), videoCodecName(k), c->supports(s.video.container, k),
                                c->supports(s.video.container, k) ? e->encoder : QStringLiteral("só em MOV"));
        if (const VideoEncoderInfo* p = c->encoderFor(VideoCodec::ProRes))
            for (ProResProfile k : p->profiles)
                profiles << entry(idOf(kProfiles, k), proresProfileName(k), true, proresProfileHasAlpha(k) ? QStringLiteral("alfa") : QString());
        for (AudioCodec k : {AudioCodec::None, AudioCodec::Aac, AudioCodec::Pcm})
            if (k == AudioCodec::None || (k == AudioCodec::Aac ? c->aac : c->pcm))
                audio << entry(idOf(kAudio, k), audioCodecName(k), c->supports(s.video.container, s.video.codec, k),
                               k == AudioCodec::Pcm && s.video.container == VideoContainer::Mp4 ? QStringLiteral("só em MOV") : QString());
    }
    for (ImageFormat f : {ImageFormat::Png, ImageFormat::Jpg, ImageFormat::Webp, ImageFormat::Tiff, ImageFormat::Tga, ImageFormat::Bmp})
        if (imageFormatAvailable(f))
            formats << entry(idOf(kFormats, f), imageFormatName(f), true, imageFormatHasAlpha(f) ? QStringLiteral("alfa") : QString());
    i["containers"] = containers;
    i["codecs"] = codecs;
    i["proresProfiles"] = profiles;
    i["audioCodecs"] = audio;
    i["imageFormats"] = formats;
    const bool hasTrack = snapshot_ && !snapshot_->scene.audio.clips.isEmpty();
    i["hasAudioTrack"] = hasTrack;
    QString audioName;
    if (hasTrack) {
        const QList<AudioClip>& clips = snapshot_->scene.audio.clips;
        const MediaAsset* first = findAsset(snapshot_->scene.assets, clips.first().assetId);
        audioName = clips.size() == 1 && first ? first->name : QStringLiteral("%1 clipes de áudio").arg(clips.size());
    }
    i["audioName"] = audioName;
    const int fps = snapshot_ ? snapshot_->settings.framesPerSecond : 12;
    i["fps"] = fps;
    i["frameCount"] = snapshot_ ? int(snapshot_->scene.frames.size()) : 0;
    i["stepCount"] = int(plan_.size());
    const int ticks = planTicks(plan_);
    i["ticks"] = ticks;
    double total = double(ticks) / std::max(1, fps);
    QList<int> delays;
    if (s.kind == ExportKind::Gif && snapshot_) {
        delays = gifDelaysCs(plan_, snapshot_->frameIds(), fps, s.gif.timing, s.gif.customDelayMs, s.gif.defaultCustomDelayMs);
        total = std::accumulate(delays.begin(), delays.end(), 0) / 100.0;
    }
    i["durationText"] = seconds(total);
    int outputs = ticks;
    if (s.kind == ExportKind::Gif)
        outputs = int(plan_.size());
    else if (s.kind == ExportKind::ImageSequence && !s.expandHolds)
        outputs = int(plan_.size());
    else if (s.kind == ExportKind::Image)
        outputs = 1;
    i["outputCount"] = outputs;
    i["summary"] = s.kind == ExportKind::Image ? QStringLiteral("%1 × %2 · 1 imagem").arg(out.width()).arg(out.height())
                   : s.kind == ExportKind::ImageSequence ? QStringLiteral("%1 × %2 · %3 imagens").arg(out.width()).arg(out.height()).arg(outputs)
                   : QStringLiteral("%1 × %2 · %3 quadros · %4").arg(out.width()).arg(out.height()).arg(outputs).arg(seconds(total));
    QStringList notes;
    const QString error = snapshot_ ? validateExport(s, c, *snapshot_, &notes) : QStringLiteral("Sem projeto.");
    i["error"] = error;
    i["notes"] = notes.join(QLatin1Char('\n'));
    i["canExport"] = error.isEmpty() && !busy_;
    QString paletteError;
    const QList<QRgb> pal = parsePalette(gifPaletteText_, &paletteError);
    i["gifPaletteCount"] = int(pal.size());
    i["gifPaletteError"] = paletteError;
    // passo selecionado
    const PlanStep step = plan_.value(previewStep_);
    i["stepFrame"] = step.frame + 1;
    i["stepReversed"] = step.reversed;
    i["stepDelayMs"] = delays.isEmpty() ? int(std::lround(step.ticks * 1000.0 / fps)) : delays.value(previewStep_) * 10;
    i["target"] = QDir::toNativeSeparators(targetFor(s));
    if (i != info_) {
        info_ = i;
        emit infoChanged();
    }
}

QString ExportController::stepLabel(int step) const
{
    if (step < 0 || step >= plan_.size())
        return {};
    const PlanStep& p = plan_[step];
    QString label = QString::number(p.frame + 1);
    if (settings_.kind == ExportKind::Gif && snapshot_) {
        const QList<int> d = gifDelaysCs(plan_, snapshot_->frameIds(), snapshot_->settings.framesPerSecond, settings_.gif.timing,
                                         settings_.gif.customDelayMs, settings_.gif.defaultCustomDelayMs);
        label += QStringLiteral(" · %1 ms").arg(d.value(step) * 10);
    } else if (p.ticks > 1) {
        label += QStringLiteral(" · ×%1").arg(p.ticks);
    }
    return label;
}

bool ExportController::stepReversed(int step) const
{
    return plan_.value(step).reversed;
}

void ExportController::setPreviewStep(int step)
{
    step = std::clamp(step, 0, std::max(0, int(plan_.size()) - 1));
    if (step == previewStep_)
        return;
    previewStep_ = step;
    emit previewStepChanged();
    refreshInfo();
    if (open_)
        schedulePreview();
}

void ExportController::setStepDelay(int ms)
{
    if (!snapshot_ || plan_.isEmpty())
        return;
    const int frame = plan_.value(previewStep_).frame;
    settings_.gif.timing = GifTiming::Custom;
    settings_.gif.customDelayMs.insert(snapshot_->scene.frames.at(frame).id(), std::clamp(ms, 10, 60000));
    refreshInfo();
    emit optionsChanged();
}

void ExportController::setAllDelays(int ms)
{
    settings_.gif.timing = GifTiming::Custom;
    settings_.gif.customDelayMs.clear();
    settings_.gif.defaultCustomDelayMs = std::clamp(ms, 10, 60000);
    refreshInfo();
    emit optionsChanged();
}

void ExportController::resetDelays()
{
    settings_.gif.timing = GifTiming::Auto;
    settings_.gif.customDelayMs.clear();
    refreshInfo();
    emit optionsChanged();
}

// ------------------------------------------------------------------ prévia (segundo plano)

void ExportController::schedulePreview()
{
    previewPending_ = true;
    emit previewChanged();
    previewTimer_.start();
}

void ExportController::requestPreview()
{
    if (!open_ || !snapshot_ || plan_.isEmpty())
        return;
    const quint64 gen = ++previewGeneration_;
    store_->latestPreview = gen;
    previewPending_ = true;
    emit previewChanged();
    const auto store = store_;
    const auto snap = snapshot_;
    const ExportSettings settings = withoutDelays(settings_);
    const int frame = plan_.value(previewStep_).frame;
    FLIPPAD_TSAN_RELEASE(&store_->handoff); // a tarefa (montada aqui) é lida na outra thread
    previewPool_->start([this, store, snap, settings, frame, gen] {
        FLIPPAD_TSAN_ACQUIRE(&store->handoff);
        if (store->latestPreview != gen)
            return;
        if (!store->source || store->sourceSnapshot != snap || !(store->sourceSettings == settings)) {
            store->source = std::make_unique<ExportFrameSource>(*snap, settings);
            store->sourceSnapshot = snap;
            store->sourceSettings = settings;
        }
        const QImage img = store->source->preview(frame);
        if (store->latestPreview != gen)
            return;
        {
            std::lock_guard lock(store->mutex);
            store->preview = img;
        }
        store->readyPreview = gen;
        QMetaObject::invokeMethod(this, "onPreviewReady", Qt::QueuedConnection);
    });
}

void ExportController::onPreviewReady()
{
    if (store_->readyPreview == previewGeneration_)
        previewPending_ = false;
    ++previewRevision_;
    emit previewChanged();
}

void ExportController::onThumbsReady()
{
    ++thumbRevision_;
    emit thumbsChanged();
}

void ExportController::requestThumbnails()
{
    if (!open_ || !snapshot_)
        return;
    const quint64 gen = ++thumbGeneration_;
    store_->latestThumbs = gen;
    const auto store = store_;
    const auto snap = snapshot_;
    ExportSettings settings = withoutDelays(settings_);
    settings.resolution = {}; // miniaturas: a proporção é a do documento em qualquer resolução
    FLIPPAD_TSAN_RELEASE(&store_->handoff);
    previewPool_->start([this, store, snap, settings, gen] {
        FLIPPAD_TSAN_ACQUIRE(&store->handoff);
        if (store->latestThumbs != gen)
            return;
        if (!store->thumbSource || store->thumbSnapshot != snap || !(store->thumbSettings == settings)) {
            store->thumbSource = std::make_unique<ExportFrameSource>(*snap, settings);
            store->thumbSnapshot = snap;
            store->thumbSettings = settings;
        }
        const int n = int(snap->scene.frames.size());
        QElapsedTimer since;
        since.start();
        for (int i = 0; i < n; ++i) {
            if (store->latestThumbs != gen)
                return;
            const QImage t = store->thumbSource->thumbnail(i, 72);
            {
                std::lock_guard lock(store->mutex);
                store->thumbs.insert(i, t);
            }
            if (i == n - 1 || since.elapsed() > 150) { // a barra vai aparecendo enquanto as miniaturas ficam prontas
                since.restart();
                QMetaObject::invokeMethod(this, "onThumbsReady", Qt::QueuedConnection);
            }
        }
    });
}

bool ExportController::waitForPreview(int timeoutMs)
{
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < timeoutMs) {
        QCoreApplication::sendPostedEvents();
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        if (!previewPending_ && !previewTimer_.isActive() && previewPool_->activeThreadCount() == 0) {
            QCoreApplication::sendPostedEvents();
            return true;
        }
    }
    return false;
}

QImage ExportController::previewImage() const
{
    std::lock_guard lock(store_->mutex);
    return store_->preview;
}

QImage ExportController::thumbnailForStep(int step) const
{
    std::lock_guard lock(store_->mutex);
    return store_->thumbs.value(store_->stepFrames.value(step, -1));
}

// ------------------------------------------------------------------ exportar

QString ExportController::baseName() const
{
    QString name = fileName_.isEmpty() ? editor_->projectName() : fileName_;
    for (QChar& c : name) // só letras, dígitos, espaço, ponto, traço e sublinhado
        if (!(c.isLetterOrNumber() || c == QLatin1Char(' ') || c == QLatin1Char('.') || c == QLatin1Char('-') || c == QLatin1Char('_')))
            c = QLatin1Char('_');
    name = name.trimmed();
    return name.isEmpty() ? QStringLiteral("Animação") : name;
}

QString ExportController::uniquePath(const QString& path, bool folder) const
{
    if (!QFileInfo::exists(path))
        return path;
    const QFileInfo fi(path);
    const QString stem = folder ? fi.fileName() : fi.completeBaseName();
    const QString suffix = folder || fi.suffix().isEmpty() ? QString() : QLatin1Char('.') + fi.suffix();
    for (int n = 2; n < 10000; ++n) {
        const QString candidate = fi.absoluteDir().filePath(QStringLiteral("%1 (%2)%3").arg(stem).arg(n).arg(suffix));
        if (!QFileInfo::exists(candidate))
            return candidate;
    }
    return path;
}

QString ExportController::targetFor(const ExportSettings& s) const
{
    const QDir dir(exportFolder_);
    const QString base = baseName();
    switch (s.kind) {
    case ExportKind::Video: return uniquePath(dir.filePath(base + QLatin1Char('.') + videoContainerSuffix(s.video.container)), false);
    case ExportKind::Gif: return uniquePath(dir.filePath(base + QStringLiteral(".gif")), false);
    case ExportKind::Image: {
        const int frame = snapshot_ ? snapshot_->currentFrame + 1 : 1;
        return uniquePath(dir.filePath(QStringLiteral("%1 - quadro %2.%3").arg(base).arg(frame, 4, 10, QLatin1Char('0')).arg(imageFormatSuffix(s.imageFormat))), false);
    }
    case ExportKind::ImageSequence: return uniquePath(dir.filePath(base + QStringLiteral(" - quadros")), true);
    }
    return {};
}

QString ExportController::targetPath() const
{
    return targetFor(settings_);
}

void ExportController::setExportFolder(const QString& folder)
{
    if (folder == exportFolder_ || folder.isEmpty())
        return;
    exportFolder_ = folder;
    emit exportFolderChanged();
    refreshInfo();
}

void ExportController::setTransparentBackground(bool transparent)
{
    pngTransparent_ = transparent;
    set(QStringLiteral("transparent"), transparent);
}

bool ExportController::startExport()
{
    waitForCapabilities();
    editor_->engine()->endStroke();
    takeSnapshot(); // o estado atual do projeto (consistente: copiado de uma vez, nesta thread)
    normalize();
    refreshInfo();
    return start(settings_, targetFor(settings_));
}

bool ExportController::exportCurrentFrame()
{
    editor_->engine()->endStroke();
    takeSnapshot();
    ExportSettings s = settings_;
    s.kind = ExportKind::Image;
    s.imageFormat = ImageFormat::Png;
    s.transparent = transparentBackground();
    return start(s, targetFor(s));
}

bool ExportController::exportSequence()
{
    editor_->engine()->endStroke();
    takeSnapshot();
    ExportSettings s = settings_;
    s.kind = ExportKind::ImageSequence;
    s.imageFormat = ImageFormat::Png;
    s.playback = ExportPlayback::OneShot;
    s.transparent = transparentBackground();
    return start(s, targetFor(s));
}

bool ExportController::start(const ExportSettings& settings, const QString& target)
{
    if (busy_ || !snapshot_)
        return false;
    QStringList notes;
    if (const QString problem = validateExport(settings, caps(), *snapshot_, &notes); !problem.isEmpty()) {
        status_ = tr("Não dá para exportar: %1").arg(problem);
        emit statusChanged();
        return false;
    }
    ExportJob job;
    job.snapshot = *snapshot_;
    job.settings = settings;
    job.target = target;
    job_->cancel = false;
    busy_ = true;
    progress_ = 0;
    stageText_ = tr("Preparando…");
    status_.clear();
    emit busyChanged();
    emit progressChanged();
    emit statusChanged();
    refreshInfo();
    auto promise = std::make_shared<QPromise<void>>();
    job_->future = promise->future();
    job_->settings = settings;
    job_->progressPosted = false;
    promise->start();
    const auto backend = backend_;
    Job* state = job_.get(); // vive até o destrutor, que espera esta tarefa
    FLIPPAD_TSAN_RELEASE(state);
    QThreadPool::globalInstance()->start([this, promise, backend, job, state] {
        FLIPPAD_TSAN_ACQUIRE(state);
        ExportOutcome r = runExport(job, backend.get(), state->cancel, [this, state](const ExportProgressInfo& p) {
            state->stage = int(p.stage);
            state->done = p.done;
            state->total = p.total;
            if (!state->progressPosted.exchange(true)) // um aviso por vez: a interface lê o valor mais recente
                QMetaObject::invokeMethod(this, "onExportProgress", Qt::QueuedConnection);
        });
        state->outcome = std::move(r);
        FLIPPAD_TSAN_RELEASE(state); // o resultado vai para a thread da interface
        QMetaObject::invokeMethod(this, "onExportFinished", Qt::QueuedConnection);
        promise->finish();
    });
    return true;
}

void ExportController::onExportProgress()
{
    job_->progressPosted = false;
    onProgress(job_->stage, job_->done, job_->total);
}

void ExportController::onExportFinished()
{
    FLIPPAD_TSAN_ACQUIRE(job_.get());
    onFinished(job_->outcome, job_->settings);
}

void ExportController::cancel()
{
    if (busy_)
        job_->cancel = true;
}

void ExportController::waitForFinished()
{
    if (job_->future.isValid())
        job_->future.waitForFinished();
    QCoreApplication::sendPostedEvents(this, QEvent::MetaCall);
}

void ExportController::onProgress(int stage, int done, int total)
{
    if (!busy_)
        return;
    switch (ExportStage(stage)) {
    case ExportStage::Preparing: stageText_ = tr("Preparando…"); break;
    case ExportStage::Rendering: stageText_ = tr("Renderizando e codificando: %1 de %2").arg(done).arg(total); break;
    case ExportStage::Validating: stageText_ = tr("Conferindo o arquivo…"); break;
    case ExportStage::Finalizing: stageText_ = tr("Finalizando…"); break;
    }
    progress_ = ExportStage(stage) == ExportStage::Rendering && total > 0 ? 0.95 * done / total
                : ExportStage(stage) == ExportStage::Validating                ? 0.97
                : ExportStage(stage) == ExportStage::Finalizing                ? 0.99
                                                                               : 0.0;
    emit progressChanged();
}

void ExportController::onFinished(const ExportOutcome& r, const ExportSettings& settings)
{
    busy_ = false;
    QString message;
    if (r.ok) {
        lastPath_ = r.path;
        lastFolder_ = settings.kind == ExportKind::ImageSequence ? r.path : QFileInfo(r.path).absolutePath();
        const QString where = QDir::toNativeSeparators(r.path);
        switch (settings.kind) {
        case ExportKind::Video: message = tr("Vídeo salvo em %1").arg(where); break;
        case ExportKind::Gif: message = tr("GIF salvo em %1").arg(where); break;
        case ExportKind::Image: message = tr("Imagem salva em %1").arg(where); break;
        case ExportKind::ImageSequence: message = tr("%1 imagens salvas em %2").arg(r.files).arg(where); break;
        }
        if (!r.notes.isEmpty())
            message += QLatin1Char('\n') + r.notes.join(QLatin1Char('\n'));
        progress_ = 1.0;
    } else if (r.cancelled) {
        message = tr("Exportação cancelada (nenhum arquivo ficou pela metade).");
        progress_ = 0;
    } else {
        message = tr("A exportação falhou: %1").arg(r.error);
        progress_ = 0;
    }
    stageText_.clear();
    status_ = message;
    emit progressChanged();
    emit statusChanged();
    emit busyChanged();
    refreshInfo();
    emit finished(r.ok, message);
}

} // namespace flippad
