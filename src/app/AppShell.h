#pragma once
#include <memory>

#include <QObject>
#include <QSettings>
#include <QString>
#include <QTimer>
#include <QVariantMap>

namespace flippad {

class EditorController;
class ProjectLibrary;
class StartupLog;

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
    // Mega Update, Parte 3: uma abertura só (a do vídeo de referência): entrada, espera animada e final quando pronto
    Q_PROPERTY(qreal splashIntro READ splashIntro CONSTANT)   // segundos da entrada (caderno, estrela, nome)
    Q_PROPERTY(qreal splashFinale READ splashFinale CONSTANT) // segundos do final (página, confete), depois de pronto
    Q_PROPERTY(qreal splashDuration READ splashDuration CONSTANT) // o mínimo: entrada + final
    Q_PROPERTY(qreal splashProgress READ splashProgress NOTIFY splashChanged) // < 0 = indeterminado
    Q_PROPERTY(bool interfaceReady READ interfaceReady NOTIFY splashChanged)
    Q_PROPERTY(bool asyncInterface READ asyncInterface CONSTANT)
    // Correção do Android (dez/2026): a montagem da interface não fica mais "muda". Se o Loader falhar, a abertura mostra
    // o erro (com "Tentar de novo" e o registro); se demorar muito além do normal, a abertura diz que está demorando.
    Q_PROPERTY(bool interfaceActive READ interfaceActive NOTIFY splashChanged) // false por um instante ao tentar de novo
    Q_PROPERTY(QString startupError READ startupError NOTIFY splashChanged)    // "" = sem erro
    Q_PROPERTY(bool startupSlow READ startupSlow NOTIFY splashChanged)
    Q_PROPERTY(bool splashEnabled READ splashEnabled WRITE setSplashEnabled NOTIFY preferencesChanged)
    Q_PROPERTY(bool leftHanded READ leftHanded WRITE setLeftHanded NOTIFY preferencesChanged)
    Q_PROPERTY(qreal layersPanelWidth READ layersPanelWidth WRITE setLayersPanelWidth NOTIFY preferencesChanged)
    Q_PROPERTY(QString notice READ notice NOTIFY noticeChanged) // aviso curto ("Salvo", "Projeto criado"...)
    // Mega Update, Parte 3: Ajustes > Sobre (versão, o que esta compilação tem e as licenças)
    Q_PROPERTY(QString version READ version CONSTANT)
    Q_PROPERTY(QString buildInfo READ buildInfo CONSTANT)
public:
    static constexpr double kMinLayersWidth = 200.0;
    static constexpr double kMaxLayersWidth = 420.0;
    static constexpr double kDefaultLayersWidth = 240.0;

    AppShell(EditorController* editor, ProjectLibrary* library, const QString& iniPath = QString(), QObject* parent = nullptr);
    ~AppShell() override;

    // main: começa pela abertura e carrega a interface por trás. Sem a abertura (preferência), vai direto ao Teatro.
    // `startupProject` (arquivo passado ao abrir o aplicativo) pula o Teatro.
    void start(const QString& startupProject = QString());

    QString screen() const { return screen_; }
    qreal splashIntro() const;
    qreal splashFinale() const;
    qreal splashDuration() const { return splashIntro() + splashFinale(); }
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
    Q_INVOKABLE void interfaceFailed(); // o Loader da interface terminou com erro (os detalhes vêm do registro)
    Q_INVOKABLE void retryInterface();  // "Tentar de novo" na abertura: monta a interface outra vez
    Q_INVOKABLE void splashFinished();  // a animação acabou (ou o usuário tocou para pular)
    Q_INVOKABLE QString startupLogText() const; // o registro desta abertura (Ajustes > Sobre e a nota de erro)
    Q_INVOKABLE void copyStartupLog();          // copia o registro para a área de transferência
    Q_INVOKABLE bool openProject(const QString& path);
    Q_INVOKABLE QString createProject(const QVariantMap& spec); // cria no Teatro e abre no editor ("" = erro na biblioteca)
    Q_INVOKABLE bool showTheater();
    Q_INVOKABLE void showNotice(const QString& text);
    QString version() const;
    QString buildInfo() const;
    Q_INVOKABLE QString licensesText() const; // o inventário de licenças (docs/LICENCAS.md), em Markdown
    Q_INVOKABLE void clearNotice();

    void previewSplash(); // ferramentas e testes: mostra a abertura de novo
    void setStartupLog(StartupLog* log) { log_ = log; } // main: o registro da abertura (opcional)
    bool interfaceActive() const { return interfaceActive_; }
    QString startupError() const { return startupError_; }
    bool startupSlow() const { return startupSlow_; }
    static constexpr int kSlowStartupMs = 20000; // bem acima do normal (no celular, poucos segundos)

signals:
    void screenChanged();
    void splashChanged();
    void preferencesChanged();
    void noticeChanged();

private:
    void setScreen(const QString& screen);
    void leaveSplashIfDone();
    void logStep(const QString& step) const;

    EditorController* editor_;
    ProjectLibrary* library_;
    std::unique_ptr<QSettings> settings_;
    QString screen_ = QStringLiteral("editor"); // sem start(): direto no editor (testes e ferramentas)
    bool async_ = false;
    bool interfaceReady_ = false;
    bool animationDone_ = false;
    int initialPending_ = 0;
    QString startupProject_;
    QString notice_;
    StartupLog* log_ = nullptr;
    bool interfaceActive_ = true;
    QString startupError_;
    bool startupSlow_ = false;
    QTimer slowTimer_;
};

} // namespace flippad
