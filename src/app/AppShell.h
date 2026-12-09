#pragma once
#include <memory>

#include <QObject>
#include <QQuickPaintedItem>
#include <QSettings>
#include <QString>
#include <QVariantMap>

namespace flippad {

class EditorController;
class ProjectLibrary;

// As TELAS do aplicativo (V.3): abertura -> Teatro (projetos) -> editor, e a volta ao Teatro.
//
// - Abertura: uma das cinco animações, sorteada sem repetir a da última vez. Fica enquanto a interface carrega e até a
//   animação terminar (tocar pula assim que der). O progresso é REAL: indeterminado enquanto não há o que medir (a
//   interface sendo montada) e a fração de miniaturas prontas quando o Teatro ainda está preparando as miniaturas.
// - Teatro -> editor: abre o arquivo escolhido (ou o recém-criado) e marca como recente.
// - Editor -> Teatro: grava o projeto atual (a mesma proteção de "Novo/Abrir": se não der para gravar, fica no editor) e
//   fecha o projeto, para o Teatro poder renomear, mover ou excluir o arquivo com segurança.
// - Preferências da interface ligadas a isso: abertura ligada/desligada, mão dominante e largura do painel de camadas.
class AppShell : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString screen READ screen NOTIFY screenChanged) // "abertura", "teatro" ou "editor"
    Q_PROPERTY(int splashScene READ splashScene NOTIFY splashChanged)
    Q_PROPERTY(QString splashName READ splashName NOTIFY splashChanged)
    Q_PROPERTY(qreal splashDuration READ splashDuration NOTIFY splashChanged)
    Q_PROPERTY(qreal splashProgress READ splashProgress NOTIFY splashChanged) // < 0 = indeterminado
    Q_PROPERTY(bool interfaceReady READ interfaceReady NOTIFY splashChanged)
    Q_PROPERTY(bool asyncInterface READ asyncInterface CONSTANT)
    Q_PROPERTY(bool splashEnabled READ splashEnabled WRITE setSplashEnabled NOTIFY preferencesChanged)
    Q_PROPERTY(bool leftHanded READ leftHanded WRITE setLeftHanded NOTIFY preferencesChanged)
    Q_PROPERTY(qreal layersPanelWidth READ layersPanelWidth WRITE setLayersPanelWidth NOTIFY preferencesChanged)
    Q_PROPERTY(QString notice READ notice NOTIFY noticeChanged) // aviso curto ("Salvo", "Projeto criado"...)
public:
    static constexpr double kMinLayersWidth = 200.0;
    static constexpr double kMaxLayersWidth = 420.0;
    static constexpr double kDefaultLayersWidth = 240.0;

    AppShell(EditorController* editor, ProjectLibrary* library, const QString& iniPath = QString(), QObject* parent = nullptr);
    ~AppShell() override;

    // main: começa pela abertura (sorteada com `random`) e carrega a interface por trás. Sem a abertura (preferência),
    // vai direto ao Teatro. `startupProject` (arquivo passado ao abrir o aplicativo) pula o Teatro.
    void start(quint32 random, const QString& startupProject = QString());

    QString screen() const { return screen_; }
    int splashScene() const { return scene_; }
    QString splashName() const;
    qreal splashDuration() const;
    qreal splashProgress() const;
    bool interfaceReady() const { return interfaceReady_; }
    bool asyncInterface() const { return async_; }
    bool splashEnabled() const;
    void setSplashEnabled(bool on);
    bool leftHanded() const;
    void setLeftHanded(bool on);
    qreal layersPanelWidth() const;
    void setLayersPanelWidth(qreal width);
    QString notice() const { return notice_; }

    Q_INVOKABLE void interfaceLoaded(); // o QML avisa que a interface terminou de carregar
    Q_INVOKABLE void splashFinished();  // a animação acabou (ou o usuário tocou para pular)
    Q_INVOKABLE bool openProject(const QString& path);
    Q_INVOKABLE QString createProject(const QVariantMap& spec); // cria no Teatro e abre no editor ("" = erro na biblioteca)
    Q_INVOKABLE bool showTheater();
    Q_INVOKABLE void showNotice(const QString& text);
    Q_INVOKABLE void clearNotice();

    int lastSplashScene() const; // gravada nas preferências (para não repetir)
    void previewSplash(int scene); // ferramentas e testes: mostra uma abertura escolhida, sem sortear nem gravar

signals:
    void screenChanged();
    void splashChanged();
    void preferencesChanged();
    void noticeChanged();

private:
    void setScreen(const QString& screen);
    void leaveSplashIfDone();

    EditorController* editor_;
    ProjectLibrary* library_;
    std::unique_ptr<QSettings> settings_;
    QString screen_ = QStringLiteral("editor"); // sem start(): direto no editor (testes e ferramentas)
    int scene_ = 0;
    bool async_ = false;
    bool interfaceReady_ = false;
    bool animationDone_ = false;
    int initialPending_ = 0;
    QString startupProject_;
    QString notice_;
};

// A abertura desenhada (C++): cena + tempo + progresso; o QML só faz o tempo andar.
class SplashItem : public QQuickPaintedItem {
    Q_OBJECT
    Q_PROPERTY(int scene READ scene WRITE setScene NOTIFY changed)
    Q_PROPERTY(qreal time READ time WRITE setTime NOTIFY changed)
    Q_PROPERTY(qreal progress READ progress WRITE setProgress NOTIFY changed)
public:
    explicit SplashItem(QQuickItem* parent = nullptr);
    int scene() const { return scene_; }
    void setScene(int s);
    qreal time() const { return time_; }
    void setTime(qreal t);
    qreal progress() const { return progress_; }
    void setProgress(qreal p);
    void paint(QPainter* painter) override;
signals:
    void changed();
private:
    int scene_ = 0;
    qreal time_ = 0;
    qreal progress_ = -1;
};

} // namespace flippad
