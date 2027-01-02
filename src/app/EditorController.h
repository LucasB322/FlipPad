#pragma once
#include <utility>
#include <functional>
#include <memory>

#include <QColor>
#include <QObject>
#include <QString>
#include <QStringList>

#include "app/EditorSession.h"

namespace flippad {

// Fachada entre a interface (QML) e o núcleo C++. O QML só chama estes métodos e lê estas
// propriedades; toda regra (o que pode ser editado, o que é desfazível, o que pausa a
// reprodução) mora aqui e nos módulos de núcleo, nunca no QML.
//
// Regras gerais:
//  - Toda edição primeiro finaliza o traço em andamento e pausa a reprodução.
//  - Camada BLOQUEADA recusa edição de CONTEÚDO (desenhar, apagar, limpar); renomear, opacidade,
//    visibilidade, reordenar e excluir continuam permitidos (e desfazíveis).
//  - Camada OCULTA também recusa desenho (um traço invisível confundiria o usuário).
//  - Selecionar quadro/camada, escolher ferramenta/cor e o FPS NÃO entram no histórico.
class EditorController : public QObject {
    Q_OBJECT
    // peças da sessão atual (mudam quando um projeto é aberto/criado)
    Q_PROPERTY(flippad::TimelineModel* timeline READ timeline NOTIFY sessionChanged)
    Q_PROPERTY(flippad::LayerListModel* layers READ layers NOTIFY sessionChanged)
    Q_PROPERTY(flippad::FrameRenderer* renderer READ renderer NOTIFY sessionChanged)
    Q_PROPERTY(int canvasWidth READ canvasWidth NOTIFY sessionChanged)
    Q_PROPERTY(int canvasHeight READ canvasHeight NOTIFY sessionChanged)
    // quadros
    Q_PROPERTY(int frameCount READ frameCount NOTIFY frameStateChanged)
    Q_PROPERTY(int currentIndex READ currentIndex NOTIFY frameStateChanged)
    Q_PROPERTY(qulonglong currentFrameId READ currentFrameId NOTIFY frameStateChanged)
    Q_PROPERTY(bool canDeleteFrame READ canDeleteFrame NOTIFY frameStateChanged)
    // camadas
    Q_PROPERTY(int layerCount READ layerCount NOTIFY layerStateChanged)
    Q_PROPERTY(qulonglong currentLayerId READ currentLayerId NOTIFY layerStateChanged)
    Q_PROPERTY(int currentLayerIndex READ currentLayerIndex NOTIFY layerStateChanged)
    Q_PROPERTY(bool canDeleteLayer READ canDeleteLayer NOTIFY layerStateChanged)
    Q_PROPERTY(bool currentCelEmpty READ currentCelEmpty NOTIFY layerStateChanged)
    Q_PROPERTY(qreal currentLayerOpacity READ currentLayerOpacity NOTIFY layerStateChanged)
    Q_PROPERTY(bool canDraw READ canDraw NOTIFY layerStateChanged)
    Q_PROPERTY(QString drawBlockReason READ drawBlockReason NOTIFY layerStateChanged) // "", locked, hidden, playing
    // reprodução
    Q_PROPERTY(int fps READ fps WRITE setFps NOTIFY fpsChanged)
    Q_PROPERTY(bool playing READ isPlaying NOTIFY playingChanged)
    // histórico
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY historyChanged)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY historyChanged)
    Q_PROPERTY(QString undoText READ undoText NOTIFY historyChanged)
    Q_PROPERTY(QString redoText READ redoText NOTIFY historyChanged)
    // ferramenta
    Q_PROPERTY(bool eraser READ isEraser WRITE setEraser NOTIFY brushChanged)
    Q_PROPERTY(QColor brushColor READ brushColor WRITE setBrushColor NOTIFY brushChanged)
    Q_PROPERTY(qreal brushWidth READ brushWidth WRITE setBrushWidth NOTIFY brushChanged)
    // visualização (não faz parte do documento)
    Q_PROPERTY(bool onionSkin READ onionSkin WRITE setOnionSkin NOTIFY viewChanged)
    Q_PROPERTY(bool gridVisible READ gridVisible WRITE setGridVisible NOTIFY viewChanged)
    // projeto
    Q_PROPERTY(QString projectName READ projectName NOTIFY projectChanged)
    Q_PROPERTY(QString projectPath READ projectPath NOTIFY projectChanged)
    Q_PROPERTY(bool modified READ isModified NOTIFY projectChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY errorChanged)
    // gravar/abrir em segundo plano: enquanto `busy`, a edição fica bloqueada e a interface mostra "Salvando…/Abrindo…"
    Q_PROPERTY(bool busy READ isBusy NOTIFY busyChanged)
    Q_PROPERTY(QString busyText READ busyText NOTIFY busyChanged)
    Q_PROPERTY(QString notice READ notice NOTIFY noticeChanged) // aviso informativo (ex.: abriu a cópia de segurança)
public:
    explicit EditorController(const AnimationSettings& settings = {}, int initialFrames = 3,
                              QObject* parent = nullptr);
    ~EditorController() override;

    // --- acesso ao núcleo (testes e integração) ---------------------------------------------
    AnimationDocument* document() const { return session_->document(); }
    DrawingEngine* engine() const { return session_->engine(); }
    FrameRenderer* renderer() const { return session_->renderer(); }
    UndoStack* undoStack() const { return session_->undo(); }
    PlaybackController* playback() const { return session_->playback(); }
    TimelineModel* timeline() const { return session_->timeline(); }
    LayerListModel* layers() const { return session_->layers(); }

    int canvasWidth() const { return document()->settings().canvasWidth; }
    int canvasHeight() const { return document()->settings().canvasHeight; }
    int frameCount() const { return document()->frameCount(); }
    int currentIndex() const { return document()->currentIndex(); }
    qulonglong currentFrameId() const { return document()->currentFrameId(); }
    bool canDeleteFrame() const { return document()->frameCount() > 1; }
    int layerCount() const { return document()->layerCount(); }
    qulonglong currentLayerId() const { return document()->currentLayerId(); }
    int currentLayerIndex() const { return document()->currentLayerIndex(); }
    bool canDeleteLayer() const { return document()->layerCount() > 1; }
    bool currentCelEmpty() const;
    qreal currentLayerOpacity() const { return document()->layerAt(document()->currentLayerIndex()).opacity; }
    bool canDraw() const { return engine()->canDraw(); }
    QString drawBlockReason() const;
    int fps() const { return document()->framesPerSecond(); }
    void setFps(int fps);
    bool isPlaying() const { return playback()->isPlaying(); }
    bool canUndo() const { return undoStack()->canUndo(); }
    bool canRedo() const { return undoStack()->canRedo(); }
    QString undoText() const { return undoStack()->undoText(); }
    QString redoText() const { return undoStack()->redoText(); }
    bool isEraser() const { return engine()->brush().tool == ToolType::Eraser; }
    void setEraser(bool eraser);
    QColor brushColor() const { return engine()->brush().color; }
    void setBrushColor(const QColor& color);
    qreal brushWidth() const { return engine()->brush().width; }
    void setBrushWidth(qreal width);
    bool onionSkin() const { return onionSkin_; }
    void setOnionSkin(bool enabled);
    bool gridVisible() const { return gridVisible_; }
    void setGridVisible(bool visible);
    QString projectName() const;
    QString projectPath() const { return projectPath_; }
    bool isModified() const;
    QString lastError() const { return lastError_; }
    bool isBusy() const { return busy_; }
    QString busyText() const { return busyText_; }
    QString notice() const { return notice_; }

    // --- quadros ----------------------------------------------------------------------------
    Q_INVOKABLE void addFrame();
    Q_INVOKABLE void duplicateFrame();
    Q_INVOKABLE void deleteFrame();
    Q_INVOKABLE void moveFrame(int from, int to);
    Q_INVOKABLE void moveCurrentFrame(int delta); // -1 = uma posição para trás, +1 = para frente
    Q_INVOKABLE void selectFrame(int index);
    Q_INVOKABLE void previousFrame();
    Q_INVOKABLE void nextFrame();
    Q_INVOKABLE void clearCel(); // limpa o desenho da camada selecionada no quadro atual

    // --- camadas ----------------------------------------------------------------------------
    Q_INVOKABLE void addLayer();
    Q_INVOKABLE void deleteLayer(qulonglong layerId);
    Q_INVOKABLE bool renameLayer(qulonglong layerId, const QString& name);
    Q_INVOKABLE void setLayerVisible(qulonglong layerId, bool visible);
    Q_INVOKABLE void setLayerLocked(qulonglong layerId, bool locked);
    // `dragging` = parte de um arraste do controle: todos os eventos do arraste viram UM passo do histórico.
    Q_INVOKABLE void setLayerOpacity(qulonglong layerId, qreal opacity, bool dragging = false);
    Q_INVOKABLE void endLayerOpacityDrag();
    Q_INVOKABLE void moveLayerBy(qulonglong layerId, int delta); // +1 = para cima (mais perto do topo)
    Q_INVOKABLE void selectLayer(qulonglong layerId);

    // --- histórico / reprodução ----------------------------------------------------------------
    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();
    Q_INVOKABLE void play();
    Q_INVOKABLE void pause();
    Q_INVOKABLE void togglePlayback();
    Q_INVOKABLE void rewind();

    // --- projeto -------------------------------------------------------------------------------
    // Antes de trocar de projeto (Novo/Abrir): false = não trocar (o salvamento automático grava o atual aqui).
    void setLeaveGuard(std::function<bool()> guard) { leaveGuard_ = std::move(guard); }
    Q_INVOKABLE bool newProject();
    Q_INVOKABLE bool saveProject(const QString& pathOrUrl = QString());
    Q_INVOKABLE bool openProject(const QString& pathOrUrl);
    Q_INVOKABLE bool openProjectNamed(const QString& name); // da pasta de projetos
    // Versões em segundo plano (as que a interface usa): a thread da interface não trava. Terminam com ioFinished.
    // Salvar tira uma "foto" do projeto (só ponteiros) e grava em outra thread; abrir lê e valida em outra thread e
    // só troca a sessão quando tudo deu certo (se falhar, o projeto atual continua exatamente como estava).
    Q_INVOKABLE void saveProjectAsync(const QString& pathOrUrl = QString());
    Q_INVOKABLE void openProjectAsync(const QString& pathOrUrl);
    Q_INVOKABLE void openProjectNamedAsync(const QString& name);
    Q_INVOKABLE void clearNotice() { setNotice({}); }
    Q_INVOKABLE QStringList projectNames() const;           // da pasta de projetos, mais recentes primeiro
    QString projectsFolder() const { return projectsFolder_; }
    void setProjectsFolder(const QString& folder) { projectsFolder_ = folder; }
    // Para os outros controladores (timeline, pincéis): finaliza o traço e pausa; false se estiver salvando/abrindo.
    bool prepareForEdit() { return beginEdit(); }

signals:
    void sessionChanged();
    void frameStateChanged();
    void layerStateChanged();
    void fpsChanged();
    void playingChanged();
    void historyChanged();
    void undone(const QString& what); // desfez/refez de verdade: `what` é o nome da operação (os avisos falados ouvem)
    void redone(const QString& what);
    void brushChanged();
    void viewChanged();
    void projectChanged();
    void errorChanged();
    void busyChanged();
    void noticeChanged();
    void ioFinished(bool ok, const QString& kind, const QString& message); // kind: "save" ou "open"

private:
    struct IoResult;
    struct IoState;
    bool beginEdit();   // false se estiver ocupado (salvando/abrindo); senão finaliza o traço e pausa a reprodução
    void runJob(const QString& text, std::function<IoResult()> work);
    void onIoFinished();
    void setNotice(const QString& notice);
    static QString backupNotice();
    void installSession(std::unique_ptr<AnimationDocument> document);
    void wireSession();
    void prepareEdit(); // finaliza o traço e pausa a reprodução antes de qualquer edição
    void emitAllState();
    void setLastError(const QString& error);
    bool canEditContent() const; // a camada atual aceita edição de conteúdo?
    QString resolvePath(const QString& pathOrUrl) const;
    QString newProjectPath() const;
    template <typename Command, typename... Args>
    void push(Args&&... args)
    {
        undoStack()->push(std::make_unique<Command>(std::forward<Args>(args)...));
    }
    void updateLayer(qulonglong layerId, const std::function<void(Layer&)>& edit, const QString& text, int mergeId = 0);

    std::unique_ptr<EditorSession> session_;
    QList<QMetaObject::Connection> connections_;
    bool onionSkin_ = false;
    bool gridVisible_ = false;
    QString projectPath_;
    std::function<bool()> leaveGuard_;
    QString projectsFolder_;
    QString lastError_;
    QString notice_;
    QString busyText_;
    bool busy_ = false;
    std::unique_ptr<IoState> io_;
    bool settingsDirty_ = false; // o FPS mudou desde que salvou (não passa pelo histórico)
    int opacitySession_ = 0;
    LayerId opacitySessionLayer_ = kInvalidLayerId;
    int opacitySessionCounter_ = 100;
};

} // namespace flippad
