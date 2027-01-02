#pragma once
#include <atomic>
#include <future>
#include <memory>

#include <QImage>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QVariantMap>

#include "app/EditorController.h"
#include "export/ExportPipeline.h"

class QQmlEngine;
class QThreadPool;

namespace flippad {

// Backend de vídeo desta compilação: FFmpeg quando ele foi encontrado, senão nenhum (a exportação continua com GIF e
// imagens e a janela não oferece vídeo).
std::shared_ptr<MediaBackend> createPlatformMediaBackend();

// Fachada do QML para a JANELA DE EXPORTAÇÃO (V.3 fase 8).
//  - Escolhas em `options` (um mapa; o QML muda com set("chave", valor)); tudo que depende delas (tamanho final, o que
//    está disponível, mensagens) em `info`. Escolhas impossíveis nesta plataforma nem aparecem como opção, e as que deixam
//    de valer ao trocar outra (ex.: transparência ao sair do ProRes 4444) são desligadas.
//  - Prévia: o quadro escolhido na barra de miniaturas, gerado em segundo plano pela MESMA conta da exportação
//    (ExportFrameSource: tamanho, fundo/transparência, paleta e dithering do GIF, compressão do JPG). Nunca é uma captura
//    da tela do editor. O xadrez atrás da prévia é desenhado pelo QML e não existe na imagem.
//  - Exportar: instantâneo do projeto + runExport numa thread de trabalho, com progresso e cancelamento; a interface
//    continua respondendo.
class ExportController : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantMap options READ options NOTIFY optionsChanged)
    Q_PROPERTY(QVariantMap info READ info NOTIFY infoChanged)
    Q_PROPERTY(bool isOpen READ isOpen NOTIFY openChanged)
    Q_PROPERTY(bool busy READ isBusy NOTIFY busyChanged)
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged) // 0..1
    Q_PROPERTY(QString stageText READ stageText NOTIFY progressChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(QString lastFolder READ lastFolder NOTIFY statusChanged)
    Q_PROPERTY(QString lastPath READ lastPath NOTIFY statusChanged)
    Q_PROPERTY(QString exportFolder READ exportFolder WRITE setExportFolder NOTIFY exportFolderChanged)
    Q_PROPERTY(bool transparentBackground READ transparentBackground WRITE setTransparentBackground NOTIFY optionsChanged)
    Q_PROPERTY(int previewStep READ previewStep WRITE setPreviewStep NOTIFY previewStepChanged)
    Q_PROPERTY(int previewRevision READ previewRevision NOTIFY previewChanged)
    Q_PROPERTY(bool previewBusy READ previewBusy NOTIFY previewChanged)
    Q_PROPERTY(int thumbRevision READ thumbRevision NOTIFY thumbsChanged)
public:
    explicit ExportController(EditorController* editor, QObject* parent = nullptr);
    ~ExportController() override; // espera exportação e prévia em andamento (nada fica pela metade)

    void setMediaBackend(std::shared_ptr<MediaBackend> backend);
    // As capacidades (abrir cada encoder candidato: ~170 ms aqui) são calculadas em SEGUNDO PLANO desde a criação; até
    // lá a janela mostra "verificando". Abrir a janela ou exportar espera o resultado (normalmente já pronto).
    void waitForCapabilities();
    bool capabilitiesReady() const { return capsReady_; }
    MediaBackend* mediaBackend() const { return backend_.get(); }
    // Provedor "image://flipexport/..." (prévia, miniaturas e o xadrez da interface). O motor QML fica com o provedor.
    static void installImageProvider(QQmlEngine* engine, ExportController* controller);

    QVariantMap options() const;
    QVariantMap info() const { return info_; }
    bool isOpen() const { return open_; }
    bool isBusy() const { return busy_; }
    double progress() const { return progress_; }
    QString stageText() const { return stageText_; }
    QString status() const { return status_; }
    QString lastFolder() const { return lastFolder_; }
    QString lastPath() const { return lastPath_; }
    QString exportFolder() const { return exportFolder_; }
    void setExportFolder(const QString& folder);
    bool transparentBackground() const { return settings_.transparent || pngTransparent_; }
    void setTransparentBackground(bool transparent);
    int previewStep() const { return previewStep_; }
    void setPreviewStep(int step);
    int previewRevision() const { return previewRevision_; }
    bool previewBusy() const { return previewPending_; }
    int thumbRevision() const { return thumbRevision_; }

    const ExportSettings& settings() const { return settings_; }
    void setSettings(const ExportSettings& settings); // aplica as mesmas correções do set()

    Q_INVOKABLE void open();  // tira o instantâneo para a prévia e calcula as capacidades
    Q_INVOKABLE void close();
    Q_INVOKABLE void set(const QString& key, const QVariant& value);
    Q_INVOKABLE QString stepLabel(int step) const;
    Q_INVOKABLE bool stepReversed(int step) const;
    Q_INVOKABLE void setStepDelay(int ms);     // GIF com durações personalizadas: o quadro do passo selecionado
    Q_INVOKABLE void setAllDelays(int ms);     // todos os quadros
    Q_INVOKABLE void resetDelays();            // volta para as durações pelo FPS
    Q_INVOKABLE bool startExport();
    Q_INVOKABLE void cancel();
    // Atalhos (fases anteriores): PNG do quadro atual / sequência PNG com as escolhas atuais de fundo e tamanho.
    Q_INVOKABLE bool exportCurrentFrame();
    Q_INVOKABLE bool exportSequence();

    void waitForFinished();       // testes e encerramento
    bool waitForPreview(int timeoutMs = 10000); // testes: até a prévia pedida ficar pronta
    QImage previewImage() const;
    QImage thumbnailForStep(int step) const;
    QString targetPath() const;   // onde a próxima exportação vai gravar

signals:
    void optionsChanged();
    void infoChanged();
    void openChanged();
    void busyChanged();
    void progressChanged();
    void statusChanged();
    void exportFolderChanged();
    void previewStepChanged();
    void previewChanged();
    void thumbsChanged();
    void finished(bool ok, const QString& message);

public:
    struct Store; // prévia e miniaturas compartilhadas com o provedor de imagens (com mutex)

private slots:
    // Avisos vindos das threads de trabalho (chamados por nome, na fila de eventos): os dados vêm pelo Store/Job (mutex,
    // atômicos e as marcas de entrega de domain/TsanAnnotations.h), nunca dentro de um lambda criado na outra thread.
    void onPreviewReady();
    void onThumbsReady();
    void onExportProgress();
    void onExportFinished();
    void onCapabilitiesDetected();

private:
    struct Job;
    void takeSnapshot();
    void normalize();       // desliga o que ficou impossível (codec fora do contêiner, transparência sem alfa...)
    void refreshInfo();
    void schedulePreview();
    void requestPreview();
    void requestThumbnails();
    bool start(const ExportSettings& settings, const QString& target);
    void onProgress(int stage, int done, int total);
    void onFinished(const ExportOutcome& outcome, const ExportSettings& settings);
    QString baseName() const;
    QString uniquePath(const QString& path, bool folder) const;
    QString targetFor(const ExportSettings& settings) const;
    const MediaCapabilities* caps() const;

    EditorController* editor_;
    std::shared_ptr<MediaBackend> backend_;
    std::shared_ptr<const ExportSnapshot> snapshot_;
    ExportSettings settings_;
    QString gifPaletteText_;
    bool pngTransparent_ = false; // atalhos PNG: fundo transparente mesmo se o formato atual da janela não tiver alfa
    QString fileName_;
    QList<PlanStep> plan_;
    QVariantMap info_;
    bool open_ = false;
    bool busy_ = false;
    double progress_ = 0;
    QString stageText_;
    QString status_;
    QString lastFolder_;
    QString lastPath_;
    QString exportFolder_;
    int previewStep_ = 0;
    int previewRevision_ = 0;
    bool previewPending_ = false;
    int thumbRevision_ = 0;
    quint64 previewGeneration_ = 0;
    quint64 thumbGeneration_ = 0;
    QTimer previewTimer_;
    std::shared_ptr<Store> store_;
    std::unique_ptr<QThreadPool> previewPool_;
    std::unique_ptr<Job> job_;
    std::future<void> capsFuture_;
    bool capsReady_ = false;
    bool kindChosen_ = false;
};

} // namespace flippad
