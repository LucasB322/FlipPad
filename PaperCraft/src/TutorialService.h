#pragma once
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QQuickItem>
#include <QString>

#include <memory>

class QSettings;

namespace flippad {
class AnimationDocument;
class AppShell;
class EditorController;
class ProjectLibrary;
} // namespace flippad

namespace flippad::papercraft {

// O TUTORIAL por trás das telas: o progresso (gravado só neste aparelho), a ajuda "?" das áreas e as lições no editor. Os textos
// ficam em qml/tutorial/TutorialBook.qml; aqui ninguém sabe o que cada capítulo ensina.
//
// PROGRESSO. Cada capítulo e cada lição tem um id e um estado: "" (ainda não), "andamento" (com a parte em que parou) e "feito".
// Nada é cobrado: não há porcentagem, medalha nem aviso.
//
// LIÇÕES. Acontecem no editor de verdade, com as ferramentas de verdade, mas num PROJETO DE DEMONSTRAÇÃO à parte: um arquivo na
// pasta de preferências do aplicativo, fora do Teatro. Ao começar, o que estava aberto é gravado (a mesma proteção de abrir
// outro projeto) e fica de lado; ao sair, volta como estava. Se a pessoa quiser guardar o que fez, `keepDemo` passa o desenho
// para o Teatro, como um projeto novo dela. Ir para o Teatro ou abrir outro projeto no meio encerra a lição, sem perguntar nada.
class TutorialService : public QObject {
    Q_OBJECT
    Q_PROPERTY(int revision READ revision NOTIFY progressChanged)
    Q_PROPERTY(QString lastId READ lastId NOTIFY progressChanged) // onde a pessoa parou ("" = nada em andamento)
    Q_PROPERTY(QString helpTopic READ helpTopic NOTIFY helpChanged)
    Q_PROPERTY(QQuickItem* helpItem READ helpItem NOTIFY helpChanged) // o "?" que foi tocado (o cartão abre perto dele)
    Q_PROPERTY(QString lesson READ lesson NOTIFY lessonChanged) // a lição aberta no editor ("" = nenhuma)
    Q_PROPERTY(int step READ step WRITE setStep NOTIFY lessonChanged)
    Q_PROPERTY(bool paused READ paused WRITE setPaused NOTIFY lessonChanged)
    Q_PROPERTY(QString error READ error NOTIFY lessonChanged) // por que a lição não começou
public:
    TutorialService(QSettings* settings, EditorController* editor, AppShell* shell, ProjectLibrary* library, QObject* parent = nullptr);
    ~TutorialService() override;

    // progresso
    int revision() const { return revision_; }
    QString lastId() const;
    Q_INVOKABLE QString stateOf(const QString& id) const; // "", "andamento" ou "feito"
    Q_INVOKABLE int partOf(const QString& id) const;      // a parte (capítulo) ou o passo (lição) em que parou
    Q_INVOKABLE void visit(const QString& id, int part);  // abriu esta parte
    Q_INVOKABLE void setDone(const QString& id, bool done);
    Q_INVOKABLE void restart(const QString& id);          // volta a "ainda não"
    Q_INVOKABLE void restartAll();

    // ajuda das áreas
    QString helpTopic() const { return helpTopic_; }
    QQuickItem* helpItem() const { return helpItem_; }
    Q_INVOKABLE void showHelp(const QString& topic, QQuickItem* from = nullptr); // de novo o mesmo = fecha
    Q_INVOKABLE void closeHelp();
    Q_INVOKABLE void openChapter(const QString& id); // a tela de Configurações abre no Tutorial, neste capítulo

    // lições
    QString lesson() const { return lesson_; }
    int step() const { return step_; }
    void setStep(int step);
    bool paused() const { return paused_; }
    void setPaused(bool on);
    QString error() const { return error_; }
    bool inDemo() const;
    // `scene`: o que já vem desenhado ("vazio", "bola" ou "paisagem"). Falso = não começou (o motivo em `error`).
    Q_INVOKABLE bool startLesson(const QString& id, const QString& scene, int step = 0);
    Q_INVOKABLE void leaveLesson(bool done); // fecha a demonstração e volta para onde a pessoa estava
    Q_INVOKABLE QString keepDemo();          // guarda no Teatro e continua nele; devolve o nome ("" = não deu)
    QString demoFolder() const { return demoFolder_; }

    static std::unique_ptr<AnimationDocument> demoScene(const QString& scene);

signals:
    void progressChanged();
    void helpChanged();
    void lessonChanged();
    void chapterRequested(const QString& id);
    void lessonEnded(const QString& id, bool done);

private:
    void put(const QString& id, const char* group, const QVariant& value);
    void endLesson(bool done);
    void setError(const QString& why);
    QSettings* settings_;
    QPointer<EditorController> editor_;
    QPointer<AppShell> shell_;
    QPointer<ProjectLibrary> library_;
    QString demoFolder_, demoPath_;
    int revision_ = 0;
    QHash<QString, QVariant> memory_; // sem arquivo de preferências (testes isolados)
    QString helpTopic_;
    QPointer<QQuickItem> helpItem_;
    QString lesson_, error_;
    int step_ = 0;
    bool paused_ = false;
    bool switching_ = false; // a troca de projeto é nossa
    bool returnToEditor_ = false;
    QString returnPath_;
};

} // namespace flippad::papercraft
