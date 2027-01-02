#include <functional>
#include <memory>
#include <utility>

#include "app/EditorController.h"
#include "app/BrushTipSync.h"
#ifdef FLIPPAD_HAS_FFMPEG
#include "domain/Language.h"
#include "ffmpeg/FfmpegVideo.h"
namespace {
// Mega Update: com o FFmpeg na compilação (computador), as camadas de vídeo mostram os quadros pelo FFmpeg
const bool kVideoInstalled = [] {
    flippad::MediaRasterizer::setDefaultVideoSourceFactory([] { return flippad::createFfmpegVideoSource(); });
    return true;
}();
} // namespace
#endif

#include <cmath>

#include <QDir>
#include <QFutureWatcher>
#include <QPromise>
#include <QThreadPool>

#include "domain/TsanAnnotations.h"
#include <QFileInfo>
#include <QStandardPaths>
#include <QUrl>

#include "history/Commands.h"
#include "persistence/ProjectFiles.h"
#include "persistence/ProjectSerializer.h"

namespace flippad {
namespace {
}

namespace {
[[maybe_unused]] char g_ioHandoffToken; // endereço usado como "ficha" nas anotações do ThreadSanitizer (nunca é lido)
}

struct EditorController::IoResult {
    bool ok = false;
    bool isOpen = false;
    QString path;
    QString error;
    ParsedProject parsed; // só ao abrir
};

struct EditorController::IoState {
    QFutureWatcher<IoResult> watcher;
};

EditorController::EditorController(const AnimationSettings& settings, int initialFrames, QObject* parent)
    : QObject(parent)
#if defined(Q_OS_ANDROID) || defined(Q_OS_IOS)
    // No celular a pasta de documentos exige permissões: os projetos ficam na área privada do aplicativo.
    , projectsFolder_(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/projetos"))
#else
    , projectsFolder_(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) + QStringLiteral("/FlipPad"))
#endif
{
    onLanguageChange(this, &EditorController::projectChanged); // "Sem título"
    onLanguageChange(this, &EditorController::historyChanged);
    io_ = std::make_unique<IoState>();
    connect(&io_->watcher, &QFutureWatcher<IoResult>::finished, this, &EditorController::onIoFinished);
    installSession(std::make_unique<AnimationDocument>(settings, initialFrames));
}

EditorController::~EditorController()
{
    if (io_ && io_->watcher.isRunning())
        io_->watcher.waitForFinished(); // não perde uma gravação em andamento ao fechar
}

// ------------------------------------------------------------------------------ sessão
void EditorController::installSession(std::unique_ptr<AnimationDocument> document)
{
    registerProjectTips(*document); // as pontas de pincel guardadas no projeto ficam disponíveis para desenhar
    BrushSettings brush;
    if (session_)
        brush = session_->engine()->brush(); // ferramenta, cor e espessura sobrevivem à troca de projeto
    auto next = std::make_unique<EditorSession>(std::move(document));
    if (session_)
        next->engine()->setBrush(brush);

    std::unique_ptr<EditorSession> old = std::move(session_);
    session_ = std::move(next);
    wireSession();
    emit sessionChanged();
    emitAllState();
    if (old)
        old.release()->deleteLater(); // só depois de o QML reavaliar as ligações com a sessão nova
}

void EditorController::wireSession()
{
    for (const QMetaObject::Connection& c : std::as_const(connections_))
        QObject::disconnect(c);
    connections_.clear();

    AnimationDocument* d = document();
    DrawingEngine* e = engine();
    UndoStack* u = undoStack();
    PlaybackController* p = playback();
    const auto add = [this](const QMetaObject::Connection& c) { connections_.append(c); };

    add(connect(d, &AnimationDocument::frameInserted, this, [this] { emit frameStateChanged(); }));
    add(connect(d, &AnimationDocument::frameRemoved, this, [this] { emit frameStateChanged(); }));
    add(connect(d, &AnimationDocument::frameMoved, this, [this] { emit frameStateChanged(); }));
    add(connect(d, &AnimationDocument::frameHoldChanged, this, [this] { emit frameStateChanged(); })); // timecode
    add(connect(d, &AnimationDocument::currentFrameChanged, this, [this] {
        emit frameStateChanged();
        emit layerStateChanged(); // currentCelEmpty depende do quadro atual
    }));
    add(connect(d, &AnimationDocument::layerInserted, this, [this] { emit layerStateChanged(); }));
    add(connect(d, &AnimationDocument::layerMoved, this, [this] { emit layerStateChanged(); }));
    add(connect(d, &AnimationDocument::layerRemoved, this, [this] { emit layerStateChanged(); }));
    add(connect(d, &AnimationDocument::layerChanged, this, [this] { emit layerStateChanged(); }));
    add(connect(d, &AnimationDocument::currentLayerChanged, this, [this] { emit layerStateChanged(); }));
    add(connect(d, &AnimationDocument::celChanged, this, [this] { emit layerStateChanged(); }));
    add(connect(d, &AnimationDocument::framesPerSecondChanged, this, [this] { emit fpsChanged(); }));
    add(connect(d, &AnimationDocument::playbackModeChanged, this, [this] { // é do projeto (v3), fora do histórico, como o FPS
        settingsDirty_ = true;
        emit projectChanged();
    }));
    add(connect(e, &DrawingEngine::inputEnabledChanged, this, [this] { emit layerStateChanged(); }));
    add(connect(e, &DrawingEngine::brushChanged, this, [this] { emit brushChanged(); }));

    // O motor monta o conteúdo novo; a troca vai para o histórico (o que também a aplica ao documento).
    add(connect(e, &DrawingEngine::strokeFinished, this,
                [this](quint64 frame, quint64 layer, const CelPtr& before, const CelPtr& after) {
                    const ToolType t = after && !after->strokes().isEmpty() ? after->strokes().constLast().brush.tool : ToolType::Brush;
                    push<SetCelCommand>(document(), frame, layer, before, after,
                                        t == ToolType::Eraser ? later("Borracha") : t == ToolType::Smudge ? later("Mistura") : t == ToolType::Fill ? later("Preenchimento") : later("Traço"));
                }));

    for (auto signal : {&UndoStack::canUndoChanged, &UndoStack::canRedoChanged})
        add(connect(u, signal, this, [this] { emit historyChanged(); }));
    add(connect(u, &UndoStack::undoTextChanged, this, [this] { emit historyChanged(); }));
    add(connect(u, &UndoStack::redoTextChanged, this, [this] { emit historyChanged(); }));
    add(connect(u, &UndoStack::cleanChanged, this, [this] { emit projectChanged(); }));

    add(connect(p, &PlaybackController::playingChanged, this, [this](bool playing) {
        engine()->setInputEnabled(!playing && !busy_); // nenhum desenho acidental durante a reprodução ou a gravação
        emit playingChanged();
        emit layerStateChanged();
    }));
}

void EditorController::emitAllState()
{
    emit frameStateChanged();
    emit layerStateChanged();
    emit fpsChanged();
    emit playingChanged();
    emit historyChanged();
    emit brushChanged();
    emit projectChanged();
}

bool EditorController::beginEdit()
{
    if (busy_)
        return false; // salvando/abrindo: a edição espera terminar
    prepareEdit();
    return true;
}

void EditorController::prepareEdit()
{
    engine()->endStroke(); // o traço em andamento entra no histórico antes de qualquer outra edição
    playback()->pause();
}

bool EditorController::currentCelEmpty() const
{
    return !document()->cel(document()->currentFrameId(), document()->currentLayerId());
}

QString EditorController::drawBlockReason() const
{
    switch (engine()->blockReason()) {
    case DrawingEngine::BlockReason::None: return {};
    case DrawingEngine::BlockReason::InputDisabled: return QStringLiteral("playing");
    case DrawingEngine::BlockReason::LayerLocked: return QStringLiteral("locked");
    case DrawingEngine::BlockReason::LayerHidden: return QStringLiteral("hidden");
    case DrawingEngine::BlockReason::MediaLayer: return QStringLiteral("media");
    }
    return {};
}

bool EditorController::canEditContent() const
{
    return !document()->layerAt(document()->currentLayerIndex()).locked;
}

void EditorController::setLastError(const QString& error)
{
    if (error == lastError_)
        return;
    lastError_ = error;
    emit errorChanged();
}

// ---------------------------------------------------------------------- ferramenta/visão
void EditorController::setFps(int fps)
{
    if (busy_)
        return;
    const int before = document()->framesPerSecond();
    document()->setFramesPerSecond(fps);
    if (document()->framesPerSecond() != before) {
        settingsDirty_ = true;
        emit projectChanged();
    }
}

void EditorController::setEraser(bool eraser)
{
    engine()->setTool(eraser ? ToolType::Eraser : ToolType::Brush);
}

void EditorController::setBrushColor(const QColor& color)
{
    engine()->setColor(color);
}

void EditorController::setBrushWidth(qreal width)
{
    engine()->setWidth(float(width));
}

void EditorController::setOnionSkin(bool enabled)
{
    if (enabled == onionSkin_)
        return;
    onionSkin_ = enabled;
    emit viewChanged();
}

void EditorController::setGridVisible(bool visible)
{
    if (visible == gridVisible_)
        return;
    gridVisible_ = visible;
    emit viewChanged();
}

// ------------------------------------------------------------------------------ quadros
void EditorController::addFrame()
{
    if (!beginEdit())
        return;
    push<AddFrameCommand>(document(), document()->allocateFrameId(), document()->currentIndex() + 1);
}

void EditorController::duplicateFrame()
{
    if (!beginEdit())
        return;
    const int i = document()->currentIndex();
    push<DuplicateFrameCommand>(document(), document()->frameAt(i).id(),
                                document()->frameAt(i).duplicated(document()->allocateFrameId()));
}

void EditorController::deleteFrame()
{
    if (!canDeleteFrame())
        return; // o último quadro nunca é excluído
    if (!beginEdit())
        return;
    push<DeleteFrameCommand>(document(), document()->currentFrameId());
}

void EditorController::moveFrame(int from, int to)
{
    const int n = document()->frameCount();
    if (from == to || from < 0 || to < 0 || from >= n || to >= n)
        return;
    if (!beginEdit())
        return;
    push<MoveFrameCommand>(document(), from, to);
}

void EditorController::moveCurrentFrame(int delta)
{
    moveFrame(document()->currentIndex(), document()->currentIndex() + delta);
}

void EditorController::selectFrame(int index)
{
    if (index < 0 || index >= document()->frameCount())
        return;
    prepareEdit(); // navegar interrompe a reprodução
    document()->setCurrentIndex(index);
}

void EditorController::previousFrame()
{
    selectFrame(document()->currentIndex() - 1);
}

void EditorController::nextFrame()
{
    selectFrame(document()->currentIndex() + 1);
}

void EditorController::clearCel()
{
    if (!beginEdit())
        return;
    if (!canEditContent())
        return; // camada bloqueada
    const FrameId frame = document()->currentFrameId();
    const LayerId layer = document()->currentLayerId();
    const CelPtr before = document()->cel(frame, layer);
    if (!before)
        return;
    push<SetCelCommand>(document(), frame, layer, before, CelPtr(), later("Limpar camada"));
}

// ------------------------------------------------------------------------------ camadas
void EditorController::addLayer()
{
    if (!beginEdit())
        return;
    Layer layer;
    layer.id = document()->allocateLayerId();
    layer.kind = LayerKind::Character;
    for (int n = 1;; ++n) { // primeiro nome "Camada N" que ainda não existe
        layer.name = tr("Camada %1").arg(n);
        bool used = false;
        for (int i = 0; i < document()->layerCount(); ++i)
            used = used || document()->layerAt(i).name == layer.name;
        if (!used)
            break;
    }
    push<AddLayerCommand>(document(), layer, document()->currentLayerIndex() + 1); // acima da atual
}

void EditorController::deleteLayer(qulonglong layerId)
{
    if (!canDeleteLayer() || !document()->layerById(layerId))
        return; // a última camada nunca é excluída
    if (!beginEdit())
        return;
    push<DeleteLayerCommand>(document(), LayerId(layerId));
}

void EditorController::updateLayer(qulonglong layerId, const std::function<void(Layer&)>& edit, const QString& text,
                                   int mergeId)
{
    const Layer* current = document()->layerById(layerId);
    if (!current)
        return;
    const Layer before = *current;
    Layer after = before;
    edit(after);
    if (after == before)
        return; // nada mudou: nenhum passo no histórico
    push<UpdateLayerCommand>(document(), LayerId(layerId), before, after, text, mergeId);
}

bool EditorController::renameLayer(qulonglong layerId, const QString& name)
{
    QString trimmed = name.trimmed();
    trimmed.truncate(Layer::kMaxNameLength);
    if (trimmed.isEmpty() || !document()->layerById(layerId))
        return false;
    if (!beginEdit())
        return false;
    updateLayer(layerId, [&](Layer& l) { l.name = trimmed; }, later("Renomear camada"));
    return true;
}

void EditorController::setLayerVisible(qulonglong layerId, bool visible)
{
    if (!beginEdit())
        return;
    updateLayer(layerId, [&](Layer& l) { l.visible = visible; }, later("Visibilidade da camada"));
}

void EditorController::setLayerLocked(qulonglong layerId, bool locked)
{
    if (!beginEdit())
        return;
    updateLayer(layerId, [&](Layer& l) { l.locked = locked; }, later("Bloqueio da camada"));
}

void EditorController::setLayerOpacity(qulonglong layerId, qreal opacity, bool dragging)
{
    if (!std::isfinite(opacity))
        return;
    if (!beginEdit())
        return;
    const double value = qBound(0.0, double(opacity), 1.0);
    int mergeId = 0;
    if (dragging) { // todos os eventos de um mesmo arraste compartilham o id -> um único passo
        if (opacitySession_ == 0 || opacitySessionLayer_ != LayerId(layerId)) {
            opacitySession_ = ++opacitySessionCounter_;
            opacitySessionLayer_ = LayerId(layerId);
        }
        mergeId = opacitySession_;
    } else {
        opacitySession_ = 0;
    }
    updateLayer(layerId, [&](Layer& l) { l.opacity = value; }, later("Opacidade da camada"), mergeId);
}

void EditorController::endLayerOpacityDrag()
{
    opacitySession_ = 0;
}

void EditorController::moveLayerBy(qulonglong layerId, int delta)
{
    const int from = document()->indexOfLayer(layerId);
    const int to = from + delta;
    if (from < 0 || delta == 0 || to < 0 || to >= document()->layerCount())
        return;
    if (!beginEdit())
        return;
    push<MoveLayerCommand>(document(), from, to);
}

void EditorController::selectLayer(qulonglong layerId)
{
    if (!document()->layerById(layerId))
        return;
    engine()->endStroke();
    document()->setCurrentLayerId(layerId);
}

// ----------------------------------------------------------------- histórico/reprodução
void EditorController::undo()
{
    if (!beginEdit())
        return;
    const bool had = canUndo();
    const QString what = undoText();
    undoStack()->undo();
    if (had)
        emit undone(what);
}

void EditorController::redo()
{
    if (!beginEdit())
        return;
    const bool had = canRedo();
    const QString what = redoText();
    undoStack()->redo();
    if (had)
        emit redone(what);
}

void EditorController::play()
{
    if (busy_)
        return;
    engine()->endStroke();
    playback()->play();
}

void EditorController::pause()
{
    playback()->pause();
}

void EditorController::togglePlayback()
{
    if (playback()->isPlaying())
        pause();
    else
        play();
}

void EditorController::rewind()
{
    engine()->endStroke();
    playback()->rewind();
}

// ---------------------------------------------------------------------------- projeto
QString EditorController::projectName() const
{
    return projectPath_.isEmpty() ? tr("Sem título") : projectfiles::nameOf(projectPath_);
}

bool EditorController::isModified() const
{
    return !undoStack()->isClean() || settingsDirty_;
}

QString EditorController::resolvePath(const QString& pathOrUrl) const
{
    if (pathOrUrl.startsWith(QLatin1String("file:")))
        return QUrl(pathOrUrl).toLocalFile();
    return pathOrUrl;
}

QString EditorController::newProjectPath() const
{
    return projectfiles::newPath(projectsFolder_);
}

bool EditorController::newProject()
{
    if (!beginEdit())
        return false;
    if (leaveGuard_ && !leaveGuard_()) // não foi possível gravar o projeto atual: nada é trocado
        return false;
    AnimationSettings settings = document()->settings();
    installSession(std::make_unique<AnimationDocument>(settings, 3));
    setNotice({});
    projectPath_.clear();
    settingsDirty_ = false;
    setLastError({});
    emit projectChanged();
    return true;
}

bool EditorController::saveProject(const QString& pathOrUrl)
{
    if (!beginEdit())
        return false;
    // um projeto antigo (.flippad.json) passa a ser gravado em .flipad ao lado; o arquivo antigo fica intacto
    QString path = pathOrUrl.isEmpty() ? (projectPath_.isEmpty() ? newProjectPath() : projectfiles::savePathFor(projectPath_))
                                       : resolvePath(pathOrUrl);
    QDir().mkpath(QFileInfo(path).absolutePath());
    syncProjectTips(*document());
    QString error;
    if (!ProjectSerializer::save(*document(), path, &error)) {
        setLastError(error);
        return false;
    }
    projectPath_ = path;
    undoStack()->setClean();
    settingsDirty_ = false;
    setLastError({});
    emit projectChanged();
    return true;
}

bool EditorController::openProject(const QString& pathOrUrl)
{
    if (!beginEdit())
        return false;
    if (leaveGuard_ && !leaveGuard_()) // não foi possível gravar o projeto atual: nada é trocado
        return false;
    const QString path = resolvePath(pathOrUrl);
    LoadResult result = ProjectSerializer::load(path);
    if (!result.ok()) { // o projeto atual continua exatamente como estava
        setLastError(result.error);
        return false;
    }
    installSession(std::move(result.document));
    projectPath_ = path;
    settingsDirty_ = false;
    setLastError({});
    setNotice(result.usedBackup ? backupNotice() : QString());
    emit projectChanged();
    return true;
}

// ------------------------------------------------------------------ em segundo plano
QString EditorController::backupNotice()
{
    return tr("O arquivo do projeto estava danificado. Abri a cópia de segurança (a versão anterior à última gravação).");
}

void EditorController::setNotice(const QString& notice)
{
    if (notice_ == notice)
        return;
    notice_ = notice;
    emit noticeChanged();
}

void EditorController::runJob(const QString& text, std::function<IoResult()> work)
{
    busy_ = true;
    busyText_ = text;
    engine()->setInputEnabled(false);
    emit busyChanged();
    auto promise = std::make_shared<QPromise<IoResult>>();
    promise->start(); // já "em andamento" na thread da interface: o destrutor sabe que há algo a esperar, mesmo na fila
    io_->watcher.setFuture(promise->future());
    // Só há um job por vez (busy_), então uma ficha fixa casa cada entrega com a sua execução. O ACQUIRE é a primeira
    // coisa que a thread de fundo faz: nenhum dado da tarefa é lido antes dele.
    std::function<void()> task = [promise, work = std::move(work)] {
        FLIPPAD_TSAN_ACQUIRE(&g_ioHandoffToken);
        promise->addResult(work());
        FLIPPAD_TSAN_RELEASE(&g_ioHandoffToken); // devolve o resultado à thread da interface
        promise->finish();
    };
    FLIPPAD_TSAN_RELEASE(&g_ioHandoffToken); // depois de montar a tarefa, antes de entregá-la
    QThreadPool::globalInstance()->start(std::move(task));
}

void EditorController::saveProjectAsync(const QString& pathOrUrl)
{
    if (!beginEdit())
        return;
    const QString path = pathOrUrl.isEmpty() ? (projectPath_.isEmpty() ? newProjectPath() : projectfiles::savePathFor(projectPath_))
                                             : resolvePath(pathOrUrl);
    QDir().mkpath(QFileInfo(path).absolutePath());
    syncProjectTips(*document());
    ProjectSnapshot snapshot = ProjectSerializer::snapshot(*document()); // só ponteiros: a edição está bloqueada até terminar
    runJob(tr("Salvando…"), [snapshot = std::move(snapshot), path] {
        IoResult r;
        r.path = path;
        r.ok = ProjectSerializer::save(snapshot, path, &r.error);
        return r;
    });
}

void EditorController::openProjectAsync(const QString& pathOrUrl)
{
    if (!beginEdit())
        return;
    if (leaveGuard_ && !leaveGuard_()) // não foi possível gravar o projeto atual: nada é trocado
        return;
    const QString path = resolvePath(pathOrUrl);
    runJob(tr("Abrindo…"), [path] {
        IoResult r;
        r.isOpen = true;
        r.path = path;
        r.parsed = ProjectSerializer::parseFileWithRecovery(path); // lê e valida fora da thread da interface
        r.ok = r.parsed.ok();
        r.error = r.parsed.error;
        return r;
    });
}

void EditorController::openProjectNamedAsync(const QString& name)
{
    openProjectAsync(projectfiles::pathForName(projectsFolder_, name));
}

void EditorController::onIoFinished()
{
    FLIPPAD_TSAN_ACQUIRE(&g_ioHandoffToken);
    const QFuture<IoResult> future = io_->watcher.future();
    IoResult r;
    if (future.resultCount() > 0)
        r = future.result();
    else
        r.error = tr("a operação foi interrompida");

    busy_ = false;
    busyText_.clear();
    bool ok = r.ok;
    QString message = r.error;
    if (r.isOpen && ok) {
        QString why;
        std::unique_ptr<AnimationDocument> doc = AnimationDocument::fromScene(r.parsed.settings, std::move(r.parsed.scene),
                                                                               r.parsed.currentLayer, r.parsed.currentFrame, &why);
        if (doc) {
            installSession(std::move(doc)); // só agora a sessão troca; até aqui o projeto antigo estava intacto
            projectPath_ = r.path;
            settingsDirty_ = false;
            setNotice(r.parsed.usedBackup ? backupNotice() : QString());
        } else {
            ok = false;
            message = why;
        }
    } else if (!r.isOpen && ok) {
        projectPath_ = r.path;
        undoStack()->setClean();
        settingsDirty_ = false;
    }
    if (ok)
        setLastError({});
    else
        setLastError(message);
    engine()->setInputEnabled(!playback()->isPlaying());
    emit projectChanged();
    emit busyChanged();
    emit ioFinished(ok, r.isOpen ? QStringLiteral("open") : QStringLiteral("save"), ok ? QString() : message);
}

bool EditorController::openProjectNamed(const QString& name)
{
    return openProject(projectfiles::pathForName(projectsFolder_, name));
}

QStringList EditorController::projectNames() const
{
    return projectfiles::names(projectsFolder_);
}

} // namespace flippad
