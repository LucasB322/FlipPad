#include "app/ImportController.h"

#include <algorithm>
#include <cmath>

#include <QCoreApplication>
#include <QFile>
#include <QImageReader>
#include <QBuffer>
#include <QFileInfo>
#include <QSet>
#include <QThread>
#include <QUrl>
#include <QVariantMap>

#include "app/AudioController.h"
#include "app/EditorController.h"
#include "app/SelectionController.h"
#include "app/StageController.h"
#include "app/TextController.h"
#include "domain/Language.h"
#include "domain/Media.h"
#include "drawing/MediaRasterizer.h"
#include "drawing/StrokeRenderer.h"
#ifdef FLIPPAD_HAS_FFMPEG
#include "ffmpeg/FfmpegVideo.h"
#endif
#include "history/BatchCommands.h"
#include "history/Commands.h"
#include "media/ImageImport.h"
#include "persistence/ProjectSerializer.h"

namespace flippad {

namespace {

QString localPath(const QString& pathOrUrl)
{
    const QUrl url(pathOrUrl);
    return url.isLocalFile() ? url.toLocalFile() : pathOrUrl;
}

QString megabytes(qint64 bytes)
{
    if (bytes < 1024 * 1024)
        return QStringLiteral("%1 KB").arg(std::max<qint64>(1, (bytes + 1023) / 1024));
    return bytes >= 10 * 1024 * 1024 ? QStringLiteral("%1 MB").arg(bytes / (1024 * 1024))
                                     : QStringLiteral("%1 MB").arg(localNumber(double(bytes) / (1024 * 1024), 1));
}

QString seconds(qint64 ms)
{
    return QStringLiteral("%1 s").arg(localNumber(double(ms) / 1000.0, 2));
}

} // namespace

// Trabalho de decodificação de um GIF (roda numa thread; o resultado é lido na thread da interface depois do fim).
struct ImportController::GifJob {
    QString path;
    QSize target;
    QPoint offset; // onde o canto da imagem fica no quadro
    QRect limit;   // área de trabalho
    std::atomic<bool> cancel{false};
    std::atomic<int> done{0};
    int total = 0;
    struct Frame {
        RasterPatch patch;   // vazio = quadro todo transparente
        bool sameAsPrevious = false;
        int delayMs = 100;
    };
    QList<Frame> frames;
    QString error;
};

ImportController::ImportController(EditorController* editor, StageController* stage, SelectionController* selection,
                                   TextController* text, AudioController* audio, QObject* parent)
    : QObject(parent)
    , editor_(editor)
    , stage_(stage)
    , selection_(selection)
    , text_(text)
    , audio_(audio)
{
    onLanguageChange(this, &ImportController::languageChanged);
    onLanguageChange(this, [this] { setStatus(QString()); }); // um aviso antigo não fica no idioma de antes
    onLanguageChange(this, &ImportController::stateChanged);
    onLanguageChange(this, &ImportController::optionsChanged);
    progressTimer_.setInterval(50);
    connect(&progressTimer_, &QTimer::timeout, this, [this] {
        if (job_ && job_->total > 0) {
            progress_ = double(job_->done.load()) / job_->total;
            emit progressChanged();
        }
    });
    connect(editor_, &EditorController::sessionChanged, this, [this] {
        if (mode_ == QLatin1String("decoding") && job_)
            job_->cancel = true;
        reset();
    });
}

ImportController::~ImportController()
{
    if (job_)
        job_->cancel = true;
    if (worker_) {
        worker_->wait();
        delete worker_;
    }
}

AnimationDocument* ImportController::doc() const
{
    return editor_->document();
}

void ImportController::setMode(const QString& mode)
{
    if (mode == mode_)
        return;
    mode_ = mode;
    emit stateChanged();
}

void ImportController::setStatus(const QString& text)
{
    if (text == status_)
        return;
    status_ = text;
    emit statusChanged();
}

void ImportController::reset()
{
    path_.clear();
    summary_.clear();
    video_ = MediaAsset();
    confirmText_.clear();
    gif_ = media::GifInfo();
    progress_ = 0;
    progressTimer_.stop();
    if (!worker_)
        job_.reset();
    setMode(QString());
    emit stateChanged();
    emit optionsChanged();
}

QString ImportController::fileName() const
{
    return QFileInfo(path_).fileName();
}

// ------------------------------------------------------------------------------------------------ menu
QVariantList ImportController::addOptions() const
{
    const QStringList images = media::supportedImageFormats();
    QStringList labels;
    for (const QString& f : images)
        if (f != QLatin1String("webp") && f != QLatin1String("bmp"))
            labels << (f == QLatin1String("jpeg") ? QStringLiteral("JPG") : f.toUpper());
    const bool mobile =
#if defined(Q_OS_ANDROID) || defined(Q_OS_IOS)
        true;
#else
        false;
#endif
    QVariantList out;
    const auto add = [&](const QString& id, const QString& label, const QString& note, bool available) {
        QVariantMap m;
        m[QStringLiteral("id")] = id;
        m[QStringLiteral("label")] = label;
        m[QStringLiteral("note")] = note;
        m[QStringLiteral("available")] = available;
        out.append(m);
    };
    add(QStringLiteral("photo"), tr("Foto"), mobile ? tr("da galeria do aparelho") : labels.join(QStringLiteral(", ")), !images.isEmpty());
    add(QStringLiteral("file"), tr("Arquivo"), videoSupported() ? tr("imagem, GIF, vídeo, áudio ou fonte") : tr("imagem, GIF, áudio ou fonte"), true);
    add(QStringLiteral("gif"), tr("GIF animado"), tr("vira quadros do flipbook"), images.contains(QStringLiteral("gif")));
    add(QStringLiteral("video"), tr("Vídeo"),
        videoSupported() ? tr("MP4 ou MOV: camada para rotoscopia, com o áudio separado")
                         : tr("ainda não neste aparelho (só nas versões para computador)"),
        videoSupported());
    add(QStringLiteral("text"), tr("Texto"), tr("no quadro ou na camada"), true);
    const bool playback = audio_ && audio_->canPlay();
    add(QStringLiteral("audio"), tr("Áudio"),
        audio_ ? (playback ? audio_->formatsLabel() : tr("%1 (sem saída de som neste aparelho)").arg(audio_->formatsLabel())) : QString(),
        audio_ != nullptr);
    return out;
}

QStringList ImportController::filtersFor(const QString& kind) const
{
    const QString images = media::imageExtensions().join(QLatin1Char(' '));
    const QString audio = QStringLiteral("*.mp3 *.mp2 *.wav *.aif *.aiff *.aifc *.caf *.flac *.aac *.m4a *.ac3");
    const QString fonts = QStringLiteral("*.otf *.ttf *.ttc");
    const QString all = tr("Todos os arquivos (*)");
    if (kind == QLatin1String("photo") || kind == QLatin1String("brushTip"))
        return {tr("Imagens (%1)").arg(images), all};
    if (kind == QLatin1String("gif"))
        return {tr("GIF animado (*.gif)"), all};
    if (kind == QLatin1String("audio"))
        return {tr("Áudio (%1)").arg(audio), all};
    if (kind == QLatin1String("font"))
        return {tr("Fontes (%1)").arg(fonts), all};
    const QString video = QStringLiteral("*.mp4 *.mov *.m4v");
    if (kind == QLatin1String("video"))
        return {tr("Vídeo (%1)").arg(video), all};
    if (!videoSupported())
        return {tr("Tudo o que o FlipPad importa (%1 %2 %3)").arg(images, audio, fonts), tr("Imagens (%1)").arg(images),
                tr("Áudio (%1)").arg(audio), tr("Fontes (%1)").arg(fonts), all};
    return {tr("Tudo o que o FlipPad importa (%1 %2 %3 %4)").arg(images, video, audio, fonts), tr("Imagens (%1)").arg(images),
            tr("Vídeo (%1)").arg(video), tr("Áudio (%1)").arg(audio), tr("Fontes (%1)").arg(fonts), all};
}

// ------------------------------------------------------------------------------------------------ abrir
bool ImportController::openFile(const QString& pathOrUrl, const QString& kind)
{
    if (mode_ == QLatin1String("decoding"))
        return false;
    reset();
    setStatus(QString());
    const QString path = localPath(pathOrUrl);
    const media::FileProbe probe = media::probeFile(path);
    if (!probe.ok()) {
        setStatus(tr("Não foi possível importar \"%1\": %2").arg(QFileInfo(path).fileName(), probe.error));
        return false;
    }
    probe_ = probe;
    path_ = path;
    switch (probe.kind) {
    case media::FileKind::Video: {
        if (kind == QLatin1String("photo") || kind == QLatin1String("gif") || kind == QLatin1String("audio")) {
            setStatus(tr("\"%1\" é um vídeo: use Adicionar → Vídeo.").arg(fileName()));
            path_.clear();
            return false;
        }
        if (!videoSupported()) {
            setStatus(tr("Vídeo ainda não funciona neste aparelho: precisa do FFmpeg, que vem nas versões para computador."));
            path_.clear();
            return false;
        }
#ifdef FLIPPAD_HAS_FFMPEG
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly)) {
            setStatus(tr("Não foi possível abrir \"%1\".").arg(fileName()));
            path_.clear();
            return false;
        }
        const QByteArray bytes = f.readAll();
        const VideoProbe v = probeVideoData(bytes);
        if (!v.ok) {
            setStatus(tr("Não foi possível importar \"%1\": %2").arg(fileName(), v.error));
            path_.clear();
            return false;
        }
        video_ = MediaAsset();
        video_.id = mediaAssetId(bytes);
        video_.kind = MediaKind::Video;
        video_.name = QFileInfo(path).completeBaseName().left(MediaAsset::kMaxNameLength);
        video_.format = v.format;
        video_.data = bytes;
        video_.durationUs = v.durationUs;
        video_.width = v.width;
        video_.height = v.height;
        video_.frameRate = v.frameRate;
        video_.hasAudio = v.hasAudio;
        QString why;
        if (!validateAsset(video_, &why)) {
            setStatus(tr("Não foi possível importar \"%1\": %2").arg(fileName(), why));
            video_ = MediaAsset();
            path_.clear();
            return false;
        }
        summary_ = tr("%1 %2 × %3, %4, %5 fps%6")
                       .arg(probe.label)
                       .arg(v.width)
                       .arg(v.height)
                       .arg(seconds(int(v.durationUs / 1000)))
                       .arg(localNumber(v.frameRate, 2))
                       .arg(v.hasAudio ? tr(", com áudio") : tr(", sem áudio"));
        setMode(QStringLiteral("video"));
        emit optionsChanged();
        return true;
#else
        return false; // sem o FFmpeg: videoSupported() já recusou acima
#endif
    }
    case media::FileKind::Audio:
        if (kind == QLatin1String("photo") || kind == QLatin1String("gif")) {
            setStatus(tr("\"%1\" é um arquivo de áudio: use Adicionar → Áudio.").arg(fileName()));
            path_.clear();
            return false;
        }
        path_.clear();
        if (!audio_)
            return false;
        return audio_->importAudio(path);
    case media::FileKind::Font:
        path_.clear();
        if (!text_)
            return false;
        return text_->importFont(path);
    case media::FileKind::AnimatedGif: {
        if (kind == QLatin1String("audio")) {
            setStatus(tr("\"%1\" não é um arquivo de áudio.").arg(fileName()));
            path_.clear();
            return false;
        }
        QFile f(path);
        f.open(QIODevice::ReadOnly);
        gif_ = media::scanGif(f.readAll());
        if (gif_.frames.isEmpty()) {
            setStatus(tr("GIF inválido: %1").arg(gif_.error));
            path_.clear();
            return false;
        }
        summary_ = tr("GIF animado %1 × %2, %3 quadros, %4").arg(gif_.size.width()).arg(gif_.size.height()).arg(gif_.frames.size()).arg(seconds(gif_.totalMs()));
        gifFit_ = gif_.size.width() > editor_->canvasWidth() || gif_.size.height() > editor_->canvasHeight();
        gifScale_ = 100;
        gifLayer_ = 0;
        gifReplace_ = false;
        gifAt_ = doc()->currentIndex() + 1;
        gifAdjustFps_ = false;
        setMode(QStringLiteral("gif"));
        emit optionsChanged();
        return true;
    }
    case media::FileKind::Image:
        if (kind == QLatin1String("audio")) {
            setStatus(tr("\"%1\" não é um arquivo de áudio.").arg(fileName()));
            path_.clear();
            return false;
        }
        summary_ = tr("%1 %2 × %3").arg(probe.label).arg(probe.size.width()).arg(probe.size.height());
        newLayer_ = false;
        imageLayer_ = true;
        allFrames_ = false;
        fit_ = true;
        setMode(QStringLiteral("image"));
        emit optionsChanged();
        return true;
    case media::FileKind::Unknown:
        break;
    }
    setStatus(tr("Formato não suportado."));
    path_.clear();
    return false;
}

// ------------------------------------------------------------------------------------------------ vídeo
bool ImportController::videoSupported() const
{
    return MediaRasterizer::videoSupported();
}

void ImportController::setVideoFrames(bool v)
{
    if (v == videoFrames_)
        return;
    videoFrames_ = v;
    emit optionsChanged();
}

void ImportController::setVideoAudio(bool v)
{
    if (v == videoAudio_)
        return;
    videoAudio_ = v;
    emit optionsChanged();
}

bool ImportController::placeVideo()
{
    if (mode_ != QLatin1String("video") || video_.data.isEmpty() || !editor_->prepareForEdit())
        return false;
    AnimationDocument* d = doc();
    const QString id = d->addAsset(video_); // fora do histórico: sem uso, não é salvo
    if (id.isEmpty()) {
        setStatus(tr("O vídeo não pôde ser guardado no projeto."));
        return false;
    }
    const int start = d->currentIndex();
    const int fps = std::max(1, d->framesPerSecond());
    auto sequence = std::make_unique<SequenceCommand>(later("Importar vídeo"));
    // quadros até o fim do vídeo (vazios, exposição 1): a rotoscopia desenha um por um
    int added = 0;
    if (videoFrames_) {
        qint64 ticks = 0;
        for (int i = start; i < d->frameCount(); ++i)
            ticks += d->frameAt(i).holdCount();
        const qint64 needed = (video_.durationUs * fps + 999'999) / 1'000'000;
        const int room = ProjectSerializer::kMaxFrames - d->frameCount(); // o projeto ainda precisa caber no arquivo
        added = int(std::clamp<qint64>(needed - ticks, 0, std::max(0, room)));
        for (int i = 0; i < added; ++i)
            sequence->append(std::make_unique<AddFrameCommand>(d, d->allocateFrameId(), d->frameCount() + i));
    }
    Layer l;
    l.id = d->allocateLayerId();
    l.name = video_.name.isEmpty() ? tr("Vídeo") : video_.name.left(Layer::kMaxNameLength);
    l.kind = LayerKind::Character;
    l.content = LayerContent::Video;
    l.media.assetId = id;
    l.media.startFrame = start;
    l.media.frameCount = 0;
    l.media.trimStartUs = 0;
    l.media.trimEndUs = video_.durationUs;
    const double scale = std::min(double(editor_->canvasWidth()) / video_.width, double(editor_->canvasHeight()) / video_.height);
    l.media.scaleX = l.media.scaleY = std::clamp(scale, MediaPlacement::kMinScale, MediaPlacement::kMaxScale);
    l.media.x = editor_->canvasWidth() / 2.0;
    l.media.y = editor_->canvasHeight() / 2.0;
    sequence->append(std::make_unique<AddLayerCommand>(d, l, d->currentLayerIndex() + 1));
    // o áudio do vídeo numa faixa, começando no mesmo quadro (o clipe aponta para o MESMO arquivo: nada é copiado)
    QString audioNote;
    std::optional<AudioArrangement> withAudio;
    if (videoAudio_ && video_.hasAudio && audio_) {
        withAudio = audio_->withVideoAudio(l, &audioNote);
        if (withAudio && !validateArrangement(*withAudio, d->assets(), &audioNote))
            withAudio.reset();
        if (withAudio)
            sequence->append(std::make_unique<SetAudioCommand>(d, d->audio(), *withAudio, QString()));
    }
    editor_->undoStack()->push(std::move(sequence)); // um passo: desfazer tira camada, quadros e som juntos
    if (!d->layerById(l.id)) {
        setStatus(tr("A camada de vídeo não pôde ser criada."));
        return false;
    }
    editor_->selectFrame(start); // os quadros novos não levam a agulha para o fim: ela fica no começo do vídeo
    if (withAudio)
        audio_->selectClip(qint64(withAudio->clips.last().id));
    QStringList notes;
    if (added > 0)
        notes << tr("%1 quadros novos para cobrir a duração").arg(added);
    if (!audioNote.isEmpty())
        notes << tr("o áudio não foi separado: %1").arg(audioNote);
    reset();
    setStatus(notes.isEmpty() ? QString() : tr("Vídeo importado: %1.").arg(notes.join(QStringLiteral("; "))));
    return true;
}

// ------------------------------------------------------------------------------------------------ imagem
void ImportController::setImageLayer(bool v)
{
    if (v == imageLayer_)
        return;
    imageLayer_ = v;
    emit optionsChanged();
}

void ImportController::setNewLayer(bool v)
{
    if (v == newLayer_ && !imageLayer_)
        return;
    imageLayer_ = false; // escolher onde desenhar = desenhar nos pixels
    newLayer_ = v;
    if (!v)
        allFrames_ = false;
    emit optionsChanged();
}

void ImportController::setAllFrames(bool v)
{
    if (v == allFrames_ && !imageLayer_)
        return;
    imageLayer_ = false;
    allFrames_ = v;
    if (v)
        newLayer_ = true; // "em todos os quadros" é sempre numa camada nova (o mesmo conteúdo compartilhado)
    emit optionsChanged();
}

void ImportController::setFitToStage(bool v)
{
    if (v == fit_)
        return;
    fit_ = v;
    emit optionsChanged();
}

bool ImportController::placeImage()
{
    if (mode_ != QLatin1String("image") || !selection_)
        return false;
    const QSize stageSize(editor_->canvasWidth(), editor_->canvasHeight());
    // nunca decodifica maior que a área de trabalho inteira (Stage + Backstage): o resto seria memória desperdiçada
    const QRect ws = editor_->engine()->workspaceRect();
    const QSize maxSize = fit_ ? stageSize.expandedTo(QSize(1, 1)) * 2 : ws.size().expandedTo(stageSize);
    const media::DecodedImage decoded = media::decodeImage(path_, maxSize);
    if (!decoded.ok()) {
        setStatus(tr("Não foi possível importar \"%1\": %2").arg(fileName(), decoded.error));
        reset();
        return false;
    }
    // o retângulo inicial usa o tamanho ORIGINAL (uma foto reduzida na decodificação continua do tamanho certo)
    const QRectF target = media::placementRect(decoded.sourceSize, stageSize, fit_);
    const QString name = QFileInfo(path_).completeBaseName();
    bool fellBack = false;
    if (imageLayer_) { // Mega Update: camada de imagem com o arquivo original (formatos que o Qt lê: PNG, JPG, WebP...)
        QFile f(path_);
        QByteArray bytes;
        if (f.open(QIODevice::ReadOnly) && f.size() <= MediaAsset::kMaxImageBytes)
            bytes = f.readAll();
        QBuffer buffer(&bytes);
        buffer.open(QIODevice::ReadOnly);
        const QByteArray qtFormat = QImageReader::imageFormat(&buffer);
        if (!bytes.isEmpty() && !qtFormat.isEmpty()) {
            MediaAsset asset;
            asset.id = mediaAssetId(bytes);
            asset.kind = MediaKind::Image;
            asset.name = name.left(MediaAsset::kMaxNameLength);
            asset.format = QString::fromLatin1(qtFormat).toLower().left(16);
            asset.data = bytes;
            asset.width = decoded.sourceSize.width();
            asset.height = decoded.sourceSize.height();
            QString why;
            if (validateAsset(asset, &why)) {
                if (!selection_->beginMediaPlacement(asset, decoded.image, target, name)) {
                    setStatus(selection_->status());
                    return false;
                }
                setStatus(QString());
                reset();
                return true;
            }
        }
        // o arquivo não serve como camada de imagem (grande demais ou formato que só o FlipPad decodifica, como TGA):
        // entra desenhado numa camada nova, como antes
        imageLayer_ = false;
        newLayer_ = true;
        fellBack = true;
    }
    const bool ok = selection_->beginPlacement(decoded.image, target, newLayer_, allFrames_, name);
    if (!ok) {
        setStatus(selection_->status());
        return false;
    }
    QString note = decoded.reduced ? tr("A imagem (%1 × %2) foi carregada reduzida, no tamanho que o Stage usa.")
                                         .arg(decoded.sourceSize.width()).arg(decoded.sourceSize.height())
                                   : QString();
    if (fellBack)
        note = tr("\"%1\" entrou como desenho numa camada nova (este formato não fica como camada de imagem). %2")
                   .arg(fileName(), note).trimmed();
    setStatus(note);
    reset();
    return true;
}

// ------------------------------------------------------------------------------------------------ GIF: opções
void ImportController::setGifFit(bool v)
{
    if (v == gifFit_)
        return;
    gifFit_ = v;
    emit optionsChanged();
}

void ImportController::setGifScale(int percent)
{
    percent = std::clamp(percent, 5, 400);
    if (percent == gifScale_)
        return;
    gifScale_ = percent;
    emit optionsChanged();
}

QVariantList ImportController::layerChoices() const
{
    QVariantList out;
    QVariantMap fresh;
    fresh[QStringLiteral("id")] = qulonglong(0);
    fresh[QStringLiteral("name")] = tr("Camada nova");
    out.append(fresh);
    const AnimationDocument* d = doc();
    for (int i = d->layerCount() - 1; i >= 0; --i) { // de cima para baixo, como no painel
        QVariantMap m;
        m[QStringLiteral("id")] = qulonglong(d->layerAt(i).id);
        m[QStringLiteral("name")] = d->layerAt(i).name + (d->layerAt(i).locked ? tr(" (bloqueada)") : QString());
        out.append(m);
    }
    return out;
}

void ImportController::setGifLayer(qulonglong id)
{
    if (id == gifLayer_ || (id != 0 && !doc()->layerById(LayerId(id))))
        return;
    gifLayer_ = id;
    emit optionsChanged();
}

void ImportController::setGifReplace(bool v)
{
    if (v == gifReplace_)
        return;
    gifReplace_ = v;
    gifAt_ = std::min(gifAt_, gifAtMax() - 1);
    emit optionsChanged();
}

int ImportController::gifAtMax() const
{
    return gifReplace_ ? doc()->frameCount() : doc()->frameCount() + 1;
}

void ImportController::setGifAt(int frameNumber)
{
    const int index = std::clamp(frameNumber, 1, gifAtMax()) - 1;
    if (index == gifAt_)
        return;
    gifAt_ = index;
    emit optionsChanged();
}

void ImportController::setGifAdjustFps(bool v)
{
    if (v == gifAdjustFps_)
        return;
    gifAdjustFps_ = v;
    emit optionsChanged();
}

int ImportController::gifSuggestedFps() const
{
    QList<int> delays;
    for (const media::GifFrameInfo& f : gif_.frames)
        delays << f.delayMs;
    return media::planHolds(delays, editor_->fps()).suggestedFps;
}

QSize ImportController::gifTargetSize() const
{
    if (gif_.size.isEmpty())
        return {};
    const QSize stageSize(editor_->canvasWidth(), editor_->canvasHeight());
    if (gifFit_)
        return gif_.size.width() > stageSize.width() || gif_.size.height() > stageSize.height()
                   ? gif_.size.scaled(stageSize, Qt::KeepAspectRatio).expandedTo(QSize(1, 1))
                   : gif_.size;
    return QSize(std::max(1, int(std::lround(gif_.size.width() * gifScale_ / 100.0))),
                 std::max(1, int(std::lround(gif_.size.height() * gifScale_ / 100.0))));
}

qint64 ImportController::gifEstimatedBytes() const
{
    const QSize s = gifTargetSize();
    return qint64(s.width()) * s.height() * 4 * gif_.frames.size();
}

qint64 ImportController::patchBudgetBytes() const
{
    // o projeto aceita no máximo kMaxTotalPatchPixels em pixels prontos (para poder ser reaberto): desconta o que já há
    qint64 used = 0;
    QSet<const CelContent*> seen;
    const AnimationDocument* d = doc();
    for (int i = 0; i < d->frameCount(); ++i)
        for (const CelPtr& cel : d->frameAt(i).cels())
            if (cel && !seen.contains(cel.get())) {
                seen.insert(cel.get());
                for (const Stroke& s : cel->strokes())
                    used += qint64(s.patch.size.width()) * s.patch.size.height();
            }
    return std::min(kGifMemoryBudget, std::max<qint64>(0, ProjectSerializer::kMaxTotalPatchPixels - used) * 4);
}

QString ImportController::gifInfo() const
{
    if (gif_.frames.isEmpty())
        return QString();
    QList<int> delays;
    for (const media::GifFrameInfo& f : gif_.frames)
        delays << f.delayMs;
    const int fps = gifAdjustFps_ && gifSuggestedFps() > 0 ? gifSuggestedFps() : editor_->fps();
    const media::HoldPlan plan = media::planHolds(delays, fps);
    const QSize s = gifTargetSize();
    return tr("%1 quadros · %2 × %3 · original %4 → %5 a %6 fps · até %7 de memória")
        .arg(gif_.frames.size()).arg(s.width()).arg(s.height()).arg(seconds(plan.sourceMs), seconds(plan.resultMs)).arg(fps)
        .arg(megabytes(gifEstimatedBytes()));
}

QString ImportController::gifWarning() const
{
    if (gif_.frames.isEmpty())
        return QString();
    QStringList w;
    if (gifEstimatedBytes() > patchBudgetBytes())
        w << tr("Grande demais para importar nesta escala (limite %1): reduza a escala.").arg(megabytes(patchBudgetBytes()));
    QList<int> delays;
    for (const media::GifFrameInfo& f : gif_.frames)
        delays << f.delayMs;
    const media::HoldPlan plan = media::planHolds(delays, editor_->fps());
    if (plan.stretched > 0 && !gifAdjustFps_)
        w << tr("%1 quadros duram menos que 1/%2 s: a animação fica mais longa. A %3 fps as durações se mantêm.")
                 .arg(plan.stretched).arg(editor_->fps()).arg(plan.suggestedFps);
    if (gifReplace_)
        w << tr("Sobre quadros existentes, eles mantêm a duração deles (só os quadros novos seguem o GIF).");
    if (doc()->frameCount() + (gifReplace_ ? 0 : int(gif_.frames.size())) > ProjectSerializer::kMaxFrames)
        w << tr("O projeto passaria de %1 quadros.").arg(ProjectSerializer::kMaxFrames);
    return w.join(QLatin1Char('\n'));
}

// ------------------------------------------------------------------------------------------------ GIF: importar
bool ImportController::startGif()
{
    if (mode_ != QLatin1String("gif") || worker_)
        return false;
    if (gifEstimatedBytes() > patchBudgetBytes()) {
        const double maxScale = std::sqrt(double(patchBudgetBytes()) / std::max<qint64>(1, gifEstimatedBytes()));
        setStatus(tr("O GIF ocuparia %1 (limite %2). Reduza a escala para %3% ou menos.")
                      .arg(megabytes(gifEstimatedBytes()), megabytes(patchBudgetBytes()))
                      .arg(std::max(5, int(std::floor(maxScale * (gifFit_ ? 100.0 * gifTargetSize().width() / gif_.size.width() : gifScale_))))));
        return false;
    }
    if (doc()->frameCount() + (gifReplace_ ? 0 : int(gif_.frames.size())) > ProjectSerializer::kMaxFrames) {
        setStatus(tr("O projeto passaria de %1 quadros.").arg(ProjectSerializer::kMaxFrames));
        return false;
    }
    if (gifLayer_ != 0) {
        const Layer* l = doc()->layerById(LayerId(gifLayer_));
        if (!l || l->locked) {
            setStatus(tr("A camada escolhida está bloqueada: escolha outra ou uma camada nova."));
            return false;
        }
    }
    auto job = std::make_shared<GifJob>();
    job->path = path_;
    job->target = gifTargetSize();
    job->offset = QPoint((editor_->canvasWidth() - job->target.width()) / 2, (editor_->canvasHeight() - job->target.height()) / 2);
    job->limit = editor_->engine()->workspaceRect();
    job->total = int(gif_.frames.size());
    QList<int> delays;
    for (const media::GifFrameInfo& f : gif_.frames)
        delays << f.delayMs;
    job_ = job;
    progress_ = 0;
    emit progressChanged();
    setMode(QStringLiteral("decoding"));
    worker_ = QThread::create([job, delays] {
        const QString error = media::decodeGifFrames(job->path, job->target, &job->cancel, [&](int index, const QImage& frame, int qtDelay) {
            GifJob::Frame out;
            out.delayMs = index < delays.size() ? delays[index] : qtDelay; // a duração lida da estrutura (mesma regra dos navegadores)
            QRect crop;
            const QImage part = media::cropTransparent(frame, &crop);
            QRect rect = crop.translated(job->offset);
            if (!part.isNull() && !(rect &= job->limit).isEmpty())
                out.patch = StrokeRenderer::makePatch(frame, job->offset, rect);
            if (!job->frames.isEmpty()) {
                const RasterPatch& prev = job->frames.last().patch;
                out.sameAsPrevious = prev == out.patch; // quadros repetidos compartilham o mesmo conteúdo
                if (out.sameAsPrevious)
                    out.patch = prev;
            }
            job->frames.append(out);
            job->done = index + 1;
            return true;
        });
        if (error != QLatin1String("cancelado"))
            job->error = error;
        if (job->frames.isEmpty() && job->error.isEmpty() && !job->cancel)
            job->error = tr("nenhum quadro foi lido");
    });
    connect(worker_, &QThread::finished, this, &ImportController::onGifDecoded);
    progressTimer_.start();
    worker_->start(QThread::LowPriority);
    return true;
}

bool ImportController::waitForGif(int timeoutMs)
{
    if (!worker_)
        return true;
    if (!worker_->wait(timeoutMs))
        return false;
    QCoreApplication::processEvents(); // entrega o "finished" (onGifDecoded)
    QCoreApplication::sendPostedEvents(this);
    if (worker_)
        onGifDecoded();
    return true;
}

void ImportController::onGifDecoded()
{
    if (!worker_)
        return;
    worker_->wait();
    worker_->deleteLater();
    worker_ = nullptr;
    progressTimer_.stop();
    const std::shared_ptr<GifJob> job = job_;
    if (!job)
        return;
    progress_ = 1;
    emit progressChanged();
    if (job->cancel) {
        job_.reset();
        reset();
        setStatus(tr("Importação do GIF cancelada: nada foi alterado."));
        emit finished(false);
        return;
    }
    if (!job->error.isEmpty() && job->frames.isEmpty()) {
        job_.reset();
        reset();
        setStatus(tr("O GIF não pôde ser importado: %1").arg(job->error));
        emit finished(false);
        return;
    }
    if (!job->error.isEmpty())
        setStatus(tr("O GIF está danificado depois do quadro %1: os quadros lidos foram mantidos.").arg(job->frames.size()));
    // sobre quadros existentes com desenho: precisa de confirmação
    if (gifReplace_ && gifLayer_ != 0) {
        int conflicts = 0;
        const AnimationDocument* d = doc();
        for (int i = 0; i < job->frames.size() && gifAt_ + i < d->frameCount(); ++i)
            if (d->frameAt(gifAt_ + i).cel(LayerId(gifLayer_)))
                ++conflicts;
        if (conflicts > 0) {
            const Layer* l = d->layerById(LayerId(gifLayer_));
            confirmText_ = (conflicts == 1 ? tr("1 quadro da camada \"%1\" já tem desenho e será substituído pelo GIF. Substituir?")
                                            : tr("%n quadros da camada \"%1\" já têm desenho e serão substituídos pelo GIF. Substituir?", nullptr, conflicts))
                               .arg(l ? l->name : QString());
            setMode(QStringLiteral("confirm"));
            emit stateChanged();
            return;
        }
    }
    const bool ok = applyGif();
    emit finished(ok);
}

bool ImportController::confirmReplace()
{
    if (mode_ != QLatin1String("confirm") || !job_)
        return false;
    const bool ok = applyGif();
    emit finished(ok);
    return ok;
}

bool ImportController::applyGif()
{
    const std::shared_ptr<GifJob> job = job_;
    if (!job || !editor_->prepareForEdit()) {
        reset();
        return false;
    }
    AnimationDocument* d = doc();
    if (gifAdjustFps_ && gifSuggestedFps() > 0)
        editor_->setFps(gifSuggestedFps()); // o FPS não entra no histórico (regra do editor)
    QList<int> delays;
    for (const GifJob::Frame& f : job->frames)
        delays << f.delayMs;
    const media::HoldPlan plan = media::planHolds(delays, d->framesPerSecond());
    LayerId layerId = LayerId(gifLayer_);
    auto seq = std::make_unique<SequenceCommand>(later("Importar GIF"));
    if (layerId == 0 || !d->layerById(layerId)) {
        Layer l;
        l.id = d->allocateLayerId();
        l.name = QFileInfo(path_).completeBaseName().left(Layer::kMaxNameLength);
        l.kind = LayerKind::Character;
        layerId = l.id;
        seq->append(std::make_unique<AddLayerCommand>(d, l, d->currentLayerIndex() + 1));
    }
    // conteúdos: um por quadro distinto (quadros repetidos apontam para o mesmo)
    QList<CelPtr> contents;
    const EditIds ids{[d] { return d->allocateContentId(); }, [d] { return d->allocateStrokeId(); }};
    for (const GifJob::Frame& f : job->frames) {
        if (f.sameAsPrevious && !contents.isEmpty()) {
            contents.append(contents.last());
            continue;
        }
        if (f.patch.isEmpty()) {
            contents.append(CelPtr());
            continue;
        }
        Stroke s;
        s.id = ids.stroke();
        s.brush.tool = ToolType::Fill; // pixels prontos (o mesmo caminho exato do preenchimento e da colagem)
        s.brush.engine = BrushEngine::Dab;
        s.patch = f.patch;
        contents.append(CelContent::create(ids.content(), {s}));
    }
    const QList<AnimationFrame> before = d->scene().frames;
    QList<AnimationFrame> after = before;
    const int at = std::clamp(gifAt_, 0, gifReplace_ ? int(after.size()) : int(after.size()));
    FrameId firstId = kInvalidFrameId;
    for (int i = 0; i < contents.size(); ++i) {
        const int index = at + i;
        if (gifReplace_ && index < after.size()) {
            after[index].setCel(layerId, contents[i]); // nullptr limpa (quadro transparente do GIF)
            if (i == 0)
                firstId = after[index].id();
        } else {
            AnimationFrame f(d->allocateFrameId());
            f.setHoldCount(plan.holds.value(i, 1));
            if (contents[i])
                f.setCel(layerId, contents[i]);
            after.insert(std::min<int>(index, int(after.size())), f);
            if (i == 0)
                firstId = f.id();
        }
    }
    seq->append(std::make_unique<FramesCommand>(d, QString(), before, d->currentFrameId(), after, firstId));
    editor_->undoStack()->push(std::move(seq));
    const int frames = int(contents.size());
    QString done = (frames == 1 ? tr("GIF importado: 1 quadro, %1 (original %2).") : tr("GIF importado: %n quadros, %1 (original %2).", nullptr, frames))
                       .arg(seconds(gifReplace_ ? plan.sourceMs : plan.resultMs), seconds(plan.sourceMs));
    if (!status_.isEmpty() && status_.contains(QLatin1String("danificado")))
        done += QLatin1Char(' ') + status_;
    job_.reset();
    reset();
    setStatus(done);
    return true;
}

void ImportController::cancel()
{
    if (mode_ == QLatin1String("decoding") && job_) {
        job_->cancel = true; // a thread para no próximo quadro; onGifDecoded descarta tudo
        return;
    }
    const bool had = !mode_.isEmpty();
    job_.reset();
    reset();
    if (had)
        setStatus(tr("Importação cancelada."));
}

} // namespace flippad
