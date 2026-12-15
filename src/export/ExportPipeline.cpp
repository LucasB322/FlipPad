#include "export/ExportPipeline.h"
#include <functional>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <deque>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <thread>

#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QRandomGenerator>

#include "export/ImageEncoders.h"
#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif
#include "media/AudioMixer.h"

#include <QHash>
#include "media/GifImport.h"
#include "media/TgaDecoder.h"

namespace flippad {

QList<int> ExportSnapshot::holds() const
{
    QList<int> out;
    out.reserve(scene.frames.size());
    for (const AnimationFrame& f : scene.frames)
        out << std::max(1, f.holdCount());
    return out;
}

QList<FrameId> ExportSnapshot::frameIds() const
{
    QList<FrameId> out;
    out.reserve(scene.frames.size());
    for (const AnimationFrame& f : scene.frames)
        out << f.id();
    return out;
}

// ------------------------------------------------------------------ o que é possível

bool exportTransparencyAvailable(const ExportSettings& s, const MediaCapabilities* caps, QString* reason)
{
    const auto no = [&](const QString& why) {
        if (reason)
            *reason = why;
        return false;
    };
    switch (s.kind) {
    case ExportKind::Gif:
        return true; // binária (limiar de alfa)
    case ExportKind::Image:
    case ExportKind::ImageSequence:
        if (imageFormatHasAlpha(s.imageFormat))
            return true;
        return no(s.imageFormat == ImageFormat::Jpg ? QStringLiteral("JPG não tem canal alfa.")
                                                    : QStringLiteral("BMP é gravado em 24 bits, sem canal alfa."));
    case ExportKind::Video: {
        const VideoEncoderInfo* enc = caps ? caps->encoderFor(s.video.codec) : nullptr;
        if (s.video.codec == VideoCodec::H264)
            return no(QStringLiteral("H.264 não tem canal alfa. Use ProRes 4444 (MOV)."));
        if (!enc || !enc->alpha)
            return no(s.video.codec == VideoCodec::Hevc
                          ? QStringLiteral("O encoder HEVC deste aparelho não grava alfa. Use ProRes 4444 (MOV).")
                          : QStringLiteral("O encoder ProRes deste aparelho não grava alfa."));
        if (s.video.codec == VideoCodec::ProRes && !proresProfileHasAlpha(s.video.proresProfile))
            return no(QStringLiteral("Só os perfis ProRes 4444 e 4444 XQ têm canal alfa."));
        return true;
    }
    }
    return false;
}

bool exportLoops(const ExportSettings& s)
{
    return s.kind == ExportKind::Gif && (s.gif.loopCount == 0 || s.gif.loopCount > 1);
}

bool exportUsesEvenSize(const ExportSettings& s)
{
    return s.kind == ExportKind::Video;
}

QString validateExport(const ExportSettings& s, const MediaCapabilities* caps, const ExportSnapshot& snap, QStringList* notes)
{
    if (snap.scene.frames.isEmpty())
        return QStringLiteral("O projeto não tem quadros.");
    const QSize doc(snap.settings.canvasWidth, snap.settings.canvasHeight);
    const QSize out = exportSize(doc, s.resolution, exportUsesEvenSize(s));
    if (s.resolution.preset == ResolutionPreset::Custom && s.resolution.customWidth <= 0 && s.resolution.customHeight <= 0)
        return QStringLiteral("Informe a largura ou a altura da resolução personalizada.");
    if (notes && (out.width() > doc.width() || out.height() > doc.height()))
        *notes << QStringLiteral("Maior que o documento (%1 × %2): o desenho é ampliado e pode ficar suave.").arg(doc.width()).arg(doc.height());
    if (s.transparent) {
        QString why;
        if (!exportTransparencyAvailable(s, caps, &why))
            return why;
    }
    switch (s.kind) {
    case ExportKind::Image:
    case ExportKind::ImageSequence:
        if (!imageFormatAvailable(s.imageFormat))
            return QStringLiteral("%1 não pode ser gravado neste aparelho.").arg(imageFormatName(s.imageFormat));
        break;
    case ExportKind::Gif:
        if (s.gif.paletteMode == GifPaletteMode::Custom) {
            const int max = s.transparent ? 255 : 256;
            if (s.gif.customPalette.size() < 2)
                return QStringLiteral("A paleta personalizada precisa de pelo menos 2 cores.");
            if (s.gif.customPalette.size() > max)
                return QStringLiteral("A paleta personalizada tem %1 cores; o máximo é %2%3.")
                    .arg(s.gif.customPalette.size()).arg(max).arg(s.transparent ? QStringLiteral(" (uma vaga fica para a transparência)") : QString());
        } else if (s.gif.colors < GifSettings::kMinColors || s.gif.colors > GifSettings::kMaxColors) {
            return QStringLiteral("O GIF tem de 2 a 256 cores.");
        }
        if (notes) {
            int clamped = 0;
            gifDelaysCs(buildPlan(snap.holds(), s.playback, exportLoops(s)), snap.frameIds(), snap.settings.framesPerSecond, s.gif.timing,
                        s.gif.customDelayMs, s.gif.defaultCustomDelayMs, &clamped);
            if (clamped > 0)
                *notes << QStringLiteral("%1 passo(s) com menos de 20 ms ficam com 20 ms (o mínimo que os navegadores respeitam).").arg(clamped);
        }
        break;
    case ExportKind::Video: {
        if (!caps)
            return QStringLiteral("Vídeo não está disponível nesta compilação (sem FFmpeg).");
        if (!caps->encoderFor(s.video.codec))
            return QStringLiteral("%1 não está disponível neste aparelho.").arg(videoCodecName(s.video.codec));
        if (!caps->supports(s.video.container, s.video.codec))
            return QStringLiteral("%1 não pode ser gravado em %2.").arg(videoCodecName(s.video.codec), videoContainerName(s.video.container));
        const bool audio = s.includeAudio && !snap.scene.audio.clips.isEmpty() && s.video.audio != AudioCodec::None;
        if (audio) {
            if (!caps->supports(s.video.container, s.video.codec, s.video.audio))
                return QStringLiteral("%1 não pode ir num %2.").arg(audioCodecName(s.video.audio), videoContainerName(s.video.container));
            for (const AudioClip& clip : snap.scene.audio.clips) {
                const MediaAsset* a = findAsset(snap.scene.assets, clip.assetId);
                const QString fmt = a ? a->format : QString();
                const bool own = a && media::identifyAudio(a->data.left(64)).ownDecoder;
                if (!own && !caps->decodableAudio.contains(fmt))
                    return QStringLiteral("O áudio \"%1\" (%2) não pode ser lido para exportar neste aparelho. Exporte sem áudio.")
                        .arg(a ? a->name : clip.assetId, fmt.toUpper());
            }
        } else if (notes && s.includeAudio && s.video.audio != AudioCodec::None && snap.scene.audio.clips.isEmpty()) {
            *notes << QStringLiteral("O projeto não tem faixa de áudio: o vídeo sai sem som.");
        }
        if (notes && audio && s.playback == ExportPlayback::PingPong)
            *notes << QStringLiteral("No Ping Pong o áudio toca na ida e fica em silêncio na volta.");
        break;
    }
    }
    return {};
}

// ------------------------------------------------------------------ quadros

namespace {

bool transparentFor(const ExportSettings& s, const MediaCapabilities* caps)
{
    return s.transparent && exportTransparencyAvailable(s, caps);
}

} // namespace

ExportFrameSource::ExportFrameSource(const ExportSnapshot& snapshot, const ExportSettings& settings)
    : settings_(settings)
    , plan_(buildPlan(snapshot.holds(), settings.playback, exportLoops(settings)))
    , frameIds_(snapshot.frameIds())
    , size_(exportSize(QSize(snapshot.settings.canvasWidth, snapshot.settings.canvasHeight), settings.resolution, exportUsesEvenSize(settings)))
    // o vídeo só chega aqui com transparência se o encoder tiver alfa (validateExport); imagem/GIF decidem pelo formato
    , transparent_(settings.kind == ExportKind::Video ? settings.transparent : transparentFor(settings, nullptr))
    , fps_(snapshot.settings.framesPerSecond)
    , renderer_(std::make_unique<OfflineRenderer>(snapshot.settings, snapshot.scene))
{
}

QList<int> ExportFrameSource::gifDelays(int* clamped) const
{
    return gifDelaysCs(plan_, frameIds_, fps_, settings_.gif.timing, settings_.gif.customDelayMs, settings_.gif.defaultCustomDelayMs, clamped);
}

QImage ExportFrameSource::finished(int frameIndex) const
{
    return finishFrame(renderer_->render(frameIndex, false), size_, transparent_);
}

const GifPalette& ExportFrameSource::gifPalette() const
{
    if (!palette_) {
        QList<QImage> samples;
        const int n = renderer_->frameCount();
        if (settings_.gif.paletteMode == GifPaletteMode::Adaptive && n > 0) {
            const int k = std::min(n, 16);
            int last = -1;
            for (int i = 0; i < k; ++i) {
                const int f = k == 1 ? 0 : int(std::lround(double(i) * (n - 1) / (k - 1)));
                if (f == last)
                    continue;
                last = f;
                samples << gifPaletteSample(finished(f));
            }
        }
        palette_ = buildGifPalette(samples, settings_.gif, transparent_);
    }
    return *palette_;
}

const GifQuantizer& ExportFrameSource::gifQuantizer() const
{
    if (!quantizer_)
        quantizer_ = std::make_unique<GifQuantizer>(gifPalette(), settings_.gif.dither, settings_.gif.ditherStrength, transparent_,
                                                    settings_.gif.alphaThreshold);
    return *quantizer_;
}

QImage ExportFrameSource::preview(int frameIndex) const
{
    const QImage img = finished(frameIndex);
    if (settings_.kind == ExportKind::Gif) {
        const GifQuantizer& q = gifQuantizer();
        return q.toImage(q.indices(img), img.size());
    }
    if ((settings_.kind == ExportKind::Image || settings_.kind == ExportKind::ImageSequence) && settings_.imageFormat == ImageFormat::Jpg) {
        QString error;
        const QByteArray bytes = encodeImage(img, ImageFormat::Jpg, settings_.jpegQuality, false, &error);
        QImage decoded;
        if (decoded.loadFromData(bytes, "JPG"))
            return decoded.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    }
    return img;
}

QImage ExportFrameSource::thumbnail(int frameIndex, int height) const
{
    const QImage composed = renderer_->render(frameIndex, false);
    const int h = std::max(8, height);
    const int w = std::max(8, int(std::lround(double(h) * size_.width() / std::max(1, size_.height()))));
    return finishFrame(composed, QSize(w, h), transparent_);
}

// ------------------------------------------------------------------ áudio

std::optional<ExportAudio> prepareExportAudio(const ExportSnapshot& snap, MediaBackend* backend, QString* error)
{
    if (snap.scene.audio.clips.isEmpty())
        return std::nullopt;
    QHash<QString, std::shared_ptr<const media::PcmAudio>> decoded; // cada ativo uma vez, mesmo usado em vários clipes
    for (const AudioClip& clip : snap.scene.audio.clips) {
        if (decoded.contains(clip.assetId))
            continue;
        const MediaAsset* asset = findAsset(snap.scene.assets, clip.assetId);
        if (!asset)
            continue;
        std::optional<media::PcmAudio> pcm;
        QString why;
        if (media::identifyAudio(asset->data.left(64)).ownDecoder)
            pcm = media::decodeOwn(asset->format, asset->data, MediaAsset::kMaxDurationUs, &why);
        else if (backend)
            pcm = backend->decodeAudio(asset->data, MediaAsset::kMaxDurationUs, &why);
        else
            why = QStringLiteral("sem decodificador para %1").arg(asset->format.toUpper());
        if (!pcm || pcm->isEmpty()) {
            if (error)
                *error = QStringLiteral("Não foi possível ler o áudio \"%1\" do projeto (%2).").arg(asset->name, why);
            return std::nullopt;
        }
        decoded.insert(clip.assetId, std::make_shared<const media::PcmAudio>(std::move(*pcm)));
    }
    ExportAudio a;
    a.voices = media::voicesFor(snap.scene.audio, snap.holds(), snap.settings.framesPerSecond,
                                [&](const QString& id) { return decoded.value(id); });
    return a;
}

std::vector<qint16> renderExportAudio(const ExportAudio& audio, const QList<PlanStep>& plan, const QList<int>& holds, int fps, int rate)
{
    Q_UNUSED(holds);
    const int channels = 2;
    const qint64 totalTicks = planTicks(plan);
    const qint64 totalFrames = std::llround(double(totalTicks) * rate / std::max(1, fps));
    std::vector<qint16> out(size_t(totalFrames * channels), 0);
    media::AudioMixer mixer;
    mixer.setVoices(audio.voices);
    mixer.setOutputFormat(rate, channels);
    mixer.seek(0);
    qint64 tick = 0;
    for (const PlanStep& s : plan) {
        const qint64 from = std::llround(double(tick) * rate / fps);
        tick += s.ticks;
        const qint64 to = std::min(totalFrames, std::llround(double(tick) * rate / fps));
        if (!s.reversed && to > from) // a ida é contínua no tempo do projeto; a volta do Ping Pong fica em silêncio
            mixer.render(out.data() + from * channels, to - from);
    }
    return out;
}

// ------------------------------------------------------------------ fila de renderização

namespace {

struct RenderedStep {
    int step = 0;
    QImage image;       // vídeo/sequência: quadro final
    QByteArray indices; // GIF: índices da paleta
};

class RenderQueue {
public:
    explicit RenderQueue(size_t capacity) : capacity_(std::max<size_t>(1, capacity)) {}
    bool push(RenderedStep item, const std::atomic_bool& stop)
    {
        std::unique_lock lock(mutex_);
        while (queue_.size() >= capacity_ && !closed_ && !stop)
            notFull_.wait_for(lock, std::chrono::milliseconds(20));
        if (closed_ || stop)
            return false;
        queue_.push_back(std::move(item));
        notEmpty_.notify_one();
        return true;
    }
    std::optional<RenderedStep> pop(const std::atomic_bool& stop)
    {
        std::unique_lock lock(mutex_);
        while (queue_.empty() && !closed_ && !stop)
            notEmpty_.wait_for(lock, std::chrono::milliseconds(20));
        if (stop || queue_.empty())
            return std::nullopt;
        RenderedStep item = std::move(queue_.front());
        queue_.pop_front();
        notFull_.notify_one();
        return item;
    }
    void close()
    {
        std::lock_guard lock(mutex_);
        closed_ = true;
        notEmpty_.notify_all();
        notFull_.notify_all();
    }

private:
    std::mutex mutex_;
    std::condition_variable notFull_, notEmpty_;
    std::deque<RenderedStep> queue_;
    size_t capacity_;
    bool closed_ = false;
};

QString tempSibling(const QString& finalPath)
{
    const QFileInfo fi(finalPath);
    const QString token = QString::number(QRandomGenerator::global()->generate64() & 0xFFFFFFFFFFull, 16);
    return fi.absoluteDir().filePath(QStringLiteral(".%1.flippad-part-%2").arg(fi.fileName(), token));
}

// Troca atômica: o arquivo final passa a ser o temporário de uma vez (no mesmo volume). Um arquivo antigo de mesmo nome
// é substituído só aqui, no fim, com a saída já validada. Sem std::filesystem (no Android depende do NDK/API e no iOS
// exige iOS 13): rename() do POSIX substitui o destino atomicamente; no Windows, MoveFileExW com REPLACE_EXISTING.
bool atomicRename(const QString& from, const QString& to, QString* error)
{
#ifdef Q_OS_WIN
    const bool ok = MoveFileExW(reinterpret_cast<const wchar_t*>(QDir::toNativeSeparators(from).utf16()),
                                reinterpret_cast<const wchar_t*>(QDir::toNativeSeparators(to).utf16()),
                                MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
    const QString why = ok ? QString() : QStringLiteral("erro %1 do Windows").arg(GetLastError());
#else
    const bool ok = std::rename(QFile::encodeName(from).constData(), QFile::encodeName(to).constData()) == 0;
    const QString why = ok ? QString() : QString::fromLocal8Bit(std::strerror(errno));
#endif
    if (!ok && error)
        *error = QStringLiteral("Não foi possível finalizar %1: %2").arg(QDir::toNativeSeparators(to), why);
    return ok;
}

void removePath(const QString& path)
{
    const QFileInfo fi(path);
    if (fi.isDir())
        QDir(path).removeRecursively();
    else if (fi.exists() || fi.isSymLink())
        QFile::remove(path);
}

QString videoCodecId(VideoCodec c)
{
    switch (c) {
    case VideoCodec::H264: return QStringLiteral("h264");
    case VideoCodec::Hevc: return QStringLiteral("hevc");
    case VideoCodec::ProRes: return QStringLiteral("prores");
    }
    return {};
}

// Releitura de uma imagem gravada (não confia no que acabou de escrever): tamanho e decodificação completos.
QString checkImageFile(const QString& path, ImageFormat format, QSize expected)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return QStringLiteral("o arquivo não pode ser reaberto");
    const QByteArray bytes = f.readAll();
    QImage img;
    if (format == ImageFormat::Tga) {
        QString why;
        img = media::decodeTga(bytes, qint64(expected.width()) * expected.height(), &why);
        if (img.isNull())
            return QStringLiteral("o TGA não decodifica (%1)").arg(why);
    } else {
        QBuffer buffer;
        buffer.setData(bytes);
        QImageReader reader(&buffer);
        img = reader.read();
        if (img.isNull())
            return QStringLiteral("a imagem não decodifica (%1)").arg(reader.errorString());
    }
    if (img.size() != expected)
        return QStringLiteral("tamanho %1 × %2, esperado %3 × %4").arg(img.width()).arg(img.height()).arg(expected.width()).arg(expected.height());
    return {};
}

size_t queueCapacity(QSize size)
{
    const qint64 frameBytes = std::max<qint64>(1, qint64(size.width()) * size.height() * 4);
    return size_t(std::clamp<qint64>((256LL << 20) / frameBytes, 1, 4));
}

} // namespace

// ------------------------------------------------------------------ pipeline

ExportOutcome runExport(const ExportJob& job, MediaBackend* backend, const std::atomic_bool& cancel,
                        const std::function<void(const ExportProgressInfo&)>& progress)
{
    ExportOutcome out;
    const ExportSettings& s = job.settings;
    const auto report = [&](ExportStage stage, int done, int total) {
        if (progress)
            progress({stage, done, total});
    };
    const auto fail = [&](const QString& message) {
        out.ok = false;
        out.error = message;
        // a causa mais comum de falha no meio do caminho: o destino sumiu (pendrive removido, pasta apagada)
        if (!job.target.isEmpty() && !QFileInfo::exists(QFileInfo(job.target).absolutePath()))
            out.error = QStringLiteral("A pasta de destino deixou de existir durante a exportação (%1).").arg(message);
        return out;
    };
    report(ExportStage::Preparing, 0, 1);
    const MediaCapabilities* caps = backend ? &backend->capabilities() : nullptr;
    if (const QString problem = validateExport(s, caps, job.snapshot, &out.notes); !problem.isEmpty())
        return fail(problem);
    if (job.target.isEmpty())
        return fail(QStringLiteral("Nenhum destino escolhido."));
    const QFileInfo targetInfo(job.target);
    const QString dir = targetInfo.absolutePath();
    if (!QDir().mkpath(dir))
        return fail(QStringLiteral("Não foi possível criar a pasta %1.").arg(QDir::toNativeSeparators(dir)));

    ExportFrameSource source(job.snapshot, s);
    const QSize size = source.outputSize();
    const QList<PlanStep> plan = source.plan();
    const int fps = source.fps();
    const QList<int> holds = job.snapshot.holds();

    // ---------- uma imagem (quadro atual): sem fila
    if (s.kind == ExportKind::Image) {
        const int frame = std::clamp(job.snapshot.currentFrame, 0, int(job.snapshot.scene.frames.size()) - 1);
        report(ExportStage::Rendering, 0, 1);
        const QImage img = source.finished(frame);
        if (img.isNull())
            return fail(QStringLiteral("Memória insuficiente para %1 × %2.").arg(size.width()).arg(size.height()));
        QString error;
        const QByteArray bytes = encodeImage(img, s.imageFormat, s.jpegQuality, source.transparentOutput(), &error);
        if (bytes.isEmpty())
            return fail(error);
        if (cancel) {
            out.cancelled = true;
            return out;
        }
        const QString temp = tempSibling(job.target);
        QFile f(temp);
        if (!f.open(QIODevice::WriteOnly) || f.write(bytes) != bytes.size() || !f.flush()) {
            const QString why = f.errorString();
            f.close();
            removePath(temp);
            return fail(QStringLiteral("Não foi possível gravar %1: %2").arg(QDir::toNativeSeparators(job.target), why));
        }
        f.close();
        report(ExportStage::Validating, 1, 1);
        if (const QString bad = checkImageFile(temp, s.imageFormat, size); !bad.isEmpty()) {
            removePath(temp);
            return fail(QStringLiteral("A imagem gravada não confere: %1.").arg(bad));
        }
        report(ExportStage::Finalizing, 1, 1);
        if (!atomicRename(temp, job.target, &error)) {
            removePath(temp);
            return fail(error);
        }
        out.ok = true;
        out.path = job.target;
        out.files = out.encodedFrames = 1;
        out.bytes = bytes.size();
        return out;
    }

    // ---------- preparo: áudio, paleta, temporário, codificador
    std::optional<ExportAudio> audio;
    std::vector<qint16> pcm;
    const bool wantAudio = s.kind == ExportKind::Video && s.includeAudio && !job.snapshot.scene.audio.clips.isEmpty()
                           && s.video.audio != AudioCodec::None;
    if (wantAudio) {
        QString error;
        audio = prepareExportAudio(job.snapshot, backend, &error);
        if (!audio)
            return fail(error);
        pcm = renderExportAudio(*audio, plan, holds, fps);
    }
    if (cancel) {
        out.cancelled = true;
        return out;
    }
    if (s.kind == ExportKind::Gif)
        source.gifPalette(); // amostras dos quadros: antes da fila (a thread de renderização só lê)

    const bool sequence = s.kind == ExportKind::ImageSequence;
    if (sequence && QFileInfo::exists(job.target) && !QDir(job.target).isEmpty())
        return fail(QStringLiteral("A pasta %1 já existe e não está vazia.").arg(QDir::toNativeSeparators(job.target)));
    const QString temp = tempSibling(job.target);
    if (sequence && !QDir().mkpath(temp))
        return fail(QStringLiteral("Não foi possível criar a pasta %1.").arg(QDir::toNativeSeparators(temp)));

    std::unique_ptr<MediaWriter> writer;
    QFile gifFile;
    std::unique_ptr<GifWriter> gif;
    QList<int> delays;
    const int totalTicks = planTicks(plan);
    int total = 0;
    QString error;
    if (s.kind == ExportKind::Video) {
        writer = backend->createWriter();
        VideoEncodeParams p;
        p.path = temp;
        p.container = s.video.container;
        p.codec = s.video.codec;
        p.encoder = caps->encoderFor(s.video.codec)->encoder;
        p.proresProfile = s.video.proresProfile;
        p.quality = s.video.quality;
        p.size = size;
        p.fps = fps;
        p.alpha = source.transparentOutput();
        p.audio = wantAudio ? s.video.audio : AudioCodec::None;
        if (!writer->open(p, &error)) {
            writer->abort();
            removePath(temp);
            return fail(error);
        }
        total = totalTicks;
    } else if (s.kind == ExportKind::Gif) {
        gifFile.setFileName(temp);
        if (!gifFile.open(QIODevice::WriteOnly))
            return fail(QStringLiteral("Não foi possível gravar %1: %2").arg(QDir::toNativeSeparators(job.target), gifFile.errorString()));
        gif = std::make_unique<GifWriter>(&gifFile, size, source.gifPalette(), s.gif.loopCount < 0 ? 1 : s.gif.loopCount);
        delays = source.gifDelays();
        total = int(plan.size());
    } else {
        total = s.expandHolds ? totalTicks : int(plan.size());
    }

    // ---------- fila: uma thread compõe e filtra; esta codifica
    std::atomic_bool stop{false};
    RenderQueue queue(queueCapacity(size));
    QString renderError;
    const bool gifKind = s.kind == ExportKind::Gif;
    const bool videoKind = s.kind == ExportKind::Video;
    std::thread producer([&] {
        for (int i = 0; i < plan.size() && !stop && !cancel; ++i) {
            RenderedStep item;
            item.step = i;
            QImage img = source.finished(plan[i].frame);
            if (img.isNull()) {
                renderError = QStringLiteral("Memória insuficiente para %1 × %2.").arg(size.width()).arg(size.height());
                break;
            }
            if (gifKind)
                item.indices = source.gifQuantizer().indices(img);
            else if (videoKind)
                item.image = img.convertToFormat(QImage::Format_ARGB32); // alfa reto para o codificador
            else
                item.image = std::move(img);
            if (!queue.push(std::move(item), stop))
                break;
        }
        queue.close();
    });

    const int digits = std::max(4, int(QString::number(std::max(1, total)).size()));
    QStringList written, distinct;
    int done = 0;
    qint64 tick = 0;
    bool failed = false;
    report(ExportStage::Rendering, 0, total);
    for (int expected = 0; expected < plan.size(); ++expected) {
        std::optional<RenderedStep> item = queue.pop(cancel);
        if (!item || cancel)
            break;
        const PlanStep& step = plan[item->step];
        if (videoKind) {
            for (int t = 0; t < step.ticks && !failed; ++t) {
                if (!writer->writeVideo(item->image, &error)) {
                    failed = true;
                    break;
                }
                if (wantAudio) {
                    const qint64 from = std::llround(double(tick) * 48000 / fps);
                    const qint64 to = std::min<qint64>(qint64(pcm.size() / 2), std::llround(double(tick + 1) * 48000 / fps));
                    if (to > from && !writer->writeAudio(pcm.data() + from * 2, to - from, &error)) {
                        failed = true;
                        break;
                    }
                }
                ++tick;
                report(ExportStage::Rendering, ++done, total);
                if (cancel)
                    break;
            }
        } else if (gifKind) {
            if (!gif->addFrame(item->indices, delays.value(item->step, 10))) {
                error = gif->error();
                failed = true;
            }
            report(ExportStage::Rendering, ++done, total);
        } else { // sequência de imagens
            const QByteArray bytes = encodeImage(item->image, s.imageFormat, s.jpegQuality, source.transparentOutput(), &error);
            if (bytes.isEmpty()) {
                failed = true;
            } else {
                const int copies = s.expandHolds ? step.ticks : 1;
                for (int c = 0; c < copies && !failed; ++c) {
                    const QString name = QStringLiteral("%1-%2.%3").arg(job.sequencePrefix).arg(done + 1, digits, 10, QLatin1Char('0')).arg(imageFormatSuffix(s.imageFormat));
                    QFile f(QDir(temp).filePath(name));
                    if (!f.open(QIODevice::WriteOnly) || f.write(bytes) != bytes.size()) {
                        error = QStringLiteral("Não foi possível gravar %1: %2").arg(name, f.errorString());
                        failed = true;
                        break;
                    }
                    written << name;
                    if (c == 0)
                        distinct << name;
                    out.bytes += bytes.size();
                    report(ExportStage::Rendering, ++done, total);
                }
            }
        }
        if (failed || cancel)
            break;
    }
    stop = true;
    producer.join();
    if (!failed && !renderError.isEmpty()) {
        error = renderError;
        failed = true;
    }
    const auto discard = [&] {
        if (writer)
            writer->abort();
        if (gifFile.isOpen())
            gifFile.close();
        removePath(temp);
    };
    if (cancel) {
        discard();
        out.cancelled = true;
        return out;
    }
    if (failed) {
        discard();
        return fail(error.isEmpty() ? QStringLiteral("A exportação falhou.") : error);
    }
    if (done < total) {
        discard();
        return fail(QStringLiteral("A exportação parou antes do fim (%1 de %2).").arg(done).arg(total));
    }

    // ---------- fechamento e validação da saída
    report(ExportStage::Validating, 0, 1);
    if (videoKind) {
        if (!writer->finish(&error)) {
            discard();
            return fail(error);
        }
        writer.reset();
        out.probe = backend->probe(temp);
        const MediaProbe& p = out.probe;
        QStringList bad;
        if (!p.ok)
            bad << p.error;
        else {
            if (p.videoCodec != videoCodecId(s.video.codec))
                bad << QStringLiteral("codec %1").arg(p.videoCodec);
            if (p.size != size)
                bad << QStringLiteral("tamanho %1 × %2").arg(p.size.width()).arg(p.size.height());
            if (p.videoFrames != totalTicks)
                bad << QStringLiteral("%1 quadros em vez de %2").arg(p.videoFrames).arg(totalTicks);
            if (std::abs(p.fps - fps) > 0.01)
                bad << QStringLiteral("%1 fps").arg(p.fps);
            if (source.transparentOutput() && !p.alpha)
                bad << QStringLiteral("sem canal alfa (%1)").arg(p.pixelFormat);
            if (wantAudio) {
                if (p.audioCodec.isEmpty())
                    bad << QStringLiteral("sem áudio");
                else if (std::abs(p.audioSeconds - double(totalTicks) / fps) > 0.1)
                    bad << QStringLiteral("áudio com %1 s").arg(p.audioSeconds, 0, 'f', 3);
            }
        }
        if (!bad.isEmpty()) {
            discard();
            return fail(QStringLiteral("O vídeo gravado não confere na releitura: %1.").arg(bad.join(QStringLiteral(", "))));
        }
        out.encodedFrames = int(p.videoFrames);
        out.bytes = QFileInfo(temp).size();
    } else if (gifKind) {
        const bool ok = gif->finish();
        const QString why = gif->error();
        gifFile.close();
        if (!ok) {
            discard();
            return fail(why);
        }
        QFile f(temp);
        f.open(QIODevice::ReadOnly);
        const media::GifInfo info = media::scanGif(f.readAll(), 100000);
        qint64 cs = 0;
        for (const media::GifFrameInfo& fr : info.frames)
            cs += fr.rawDelayCs;
        qint64 expectedCs = 0;
        for (int d : delays)
            expectedCs += d;
        if (!info.ok() || info.size != size || cs != expectedCs) {
            discard();
            return fail(QStringLiteral("O GIF gravado não confere na releitura (%1).").arg(info.error.isEmpty() ? QStringLiteral("duração ou tamanho") : info.error));
        }
        out.encodedFrames = int(info.frames.size());
        out.bytes = QFileInfo(temp).size();
    } else {
        // cada quadro codificado é relido por inteiro; as cópias de uma exposição têm os mesmos bytes (conferido o tamanho)
        for (const QString& name : std::as_const(distinct)) {
            if (const QString bad = checkImageFile(QDir(temp).filePath(name), s.imageFormat, size); !bad.isEmpty()) {
                discard();
                return fail(QStringLiteral("%1 não confere na releitura: %2.").arg(name, bad));
            }
        }
        if (out.bytes != [&] { qint64 b = 0; for (const QString& n : std::as_const(written)) b += QFileInfo(QDir(temp).filePath(n)).size(); return b; }()) {
            discard();
            return fail(QStringLiteral("A sequência gravada não confere na releitura (tamanho dos arquivos)."));
        }
        out.files = int(written.size());
        out.encodedFrames = out.files;
    }

    // ---------- finalização atômica
    report(ExportStage::Finalizing, 1, 1);
    if (sequence && QFileInfo::exists(job.target))
        QDir().rmdir(job.target); // vazia (conferido no início)
    if (!atomicRename(temp, job.target, &error)) {
        discard();
        return fail(error);
    }
    out.ok = true;
    out.path = job.target;
    if (!sequence)
        out.files = 1;
    return out;
}

} // namespace flippad
