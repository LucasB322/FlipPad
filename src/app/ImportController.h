#pragma once
#include <atomic>
#include <memory>

#include <QObject>
#include <QPointer>
#include <QSize>
#include <QStringList>
#include <QTimer>
#include <QVariantList>

#include "domain/Ids.h"
#include "domain/Media.h"
#include "media/FileProbe.h"
#include "media/GifImport.h"

class QThread;

namespace flippad {

class AnimationDocument;
class AudioController;
class EditorController;
class SelectionController;
class StageController;
class TextController;

// Menu ADICIONAR e importação de materiais (V.3 fase 7): foto, arquivo, GIF animado, texto e áudio.
//
// Todo arquivo é reconhecido e validado pelo CONTEÚDO antes de qualquer decodificação (media/FileProbe): formato,
// tamanho do arquivo, dimensões declaradas, quadros. Formatos não suportados recebem mensagem clara.
//   - Imagem (JPG, PNG, TIFF, GIF parado, TGA, HEIC quando a plataforma decodifica): vai para a caixa de transformação
//     (mover, escalar, girar, espelhar) na camada atual deste quadro, ou numa camada NOVA (neste quadro ou em todos);
//     a transparência é preservada e a imagem é decodificada já reduzida quando é maior do que o necessário.
//   - GIF animado: vira uma sequência de quadros do flipbook com as durações preservadas (exposições pelo tempo
//     acumulado). Escala, camada de destino, ponto de inserção, modo (inserir quadros novos ou pôr sobre os quadros
//     existentes) e FPS sugerido; a decodificação roda em segundo plano, com progresso e CANCELAR; o orçamento de
//     memória é conferido antes. Pôr sobre quadros que já têm desenho na camada exige CONFIRMAÇÃO. Um passo no histórico.
//   - Áudio e fontes escolhidos em "Arquivo" seguem para os controladores deles.
class ImportController : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList addOptions READ addOptions NOTIFY languageChanged)
    Q_PROPERTY(QString mode READ mode NOTIFY stateChanged) // "", image, gif, video, decoding, confirm
    // Mega Update: vídeo (MP4/MOV) vira camada de vídeo; só onde há o FFmpeg (computador)
    Q_PROPERTY(bool videoSupported READ videoSupported CONSTANT)
    Q_PROPERTY(bool videoFrames READ videoFrames WRITE setVideoFrames NOTIFY optionsChanged) // criar quadros até o fim do vídeo
    Q_PROPERTY(bool videoAudio READ videoAudio WRITE setVideoAudio NOTIFY optionsChanged)   // separar o áudio numa faixa
    Q_PROPERTY(bool videoHasAudio READ videoHasAudio NOTIFY stateChanged)
    Q_PROPERTY(QString fileName READ fileName NOTIFY stateChanged)
    Q_PROPERTY(QString summary READ summary NOTIFY stateChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged)
    // imagem
    // Mega Update: a imagem entra como CAMADA DE IMAGEM (padrão: o arquivo fica no projeto e tudo pode ser refeito —
    // mover, escalar, girar, recortar, opacidade, quadros); falso = desenhada nos pixels (as opções de antes).
    Q_PROPERTY(bool imageLayer READ imageLayer WRITE setImageLayer NOTIFY optionsChanged)
    Q_PROPERTY(bool newLayer READ newLayer WRITE setNewLayer NOTIFY optionsChanged)
    Q_PROPERTY(bool allFrames READ allFrames WRITE setAllFrames NOTIFY optionsChanged)
    Q_PROPERTY(bool fitToStage READ fitToStage WRITE setFitToStage NOTIFY optionsChanged)
    // GIF
    Q_PROPERTY(bool gifFit READ gifFit WRITE setGifFit NOTIFY optionsChanged)
    Q_PROPERTY(int gifScale READ gifScale WRITE setGifScale NOTIFY optionsChanged) // %, quando não ajusta ao Stage
    Q_PROPERTY(QVariantList layerChoices READ layerChoices NOTIFY optionsChanged) // [{id, name}], id 0 = camada nova
    Q_PROPERTY(qulonglong gifLayer READ gifLayer WRITE setGifLayer NOTIFY optionsChanged)
    Q_PROPERTY(bool gifReplace READ gifReplace WRITE setGifReplace NOTIFY optionsChanged) // false = inserir quadros novos
    Q_PROPERTY(int gifAt READ gifAt WRITE setGifAt NOTIFY optionsChanged)      // 1..N(+1): quadro (para o usuário)
    Q_PROPERTY(int gifAtMax READ gifAtMax NOTIFY optionsChanged)
    Q_PROPERTY(bool gifAdjustFps READ gifAdjustFps WRITE setGifAdjustFps NOTIFY optionsChanged)
    Q_PROPERTY(int gifSuggestedFps READ gifSuggestedFps NOTIFY optionsChanged)
    Q_PROPERTY(QString gifInfo READ gifInfo NOTIFY optionsChanged)
    Q_PROPERTY(QString gifWarning READ gifWarning NOTIFY optionsChanged)
    Q_PROPERTY(QString confirmText READ confirmText NOTIFY stateChanged)
public:
    static constexpr qint64 kGifMemoryBudget = 512LL * 1024 * 1024; // pixels de todos os quadros importados

    ImportController(EditorController* editor, StageController* stage, SelectionController* selection, TextController* text,
                     AudioController* audio, QObject* parent = nullptr);
    ~ImportController() override;

    QVariantList addOptions() const;
    Q_INVOKABLE QStringList filtersFor(const QString& kind) const; // filtros do seletor de arquivos
    QString mode() const { return mode_; }
    QString fileName() const;
    QString summary() const { return summary_; }
    QString status() const { return status_; }
    double progress() const { return progress_; }
    bool imageLayer() const { return imageLayer_; }
    void setImageLayer(bool v);
    bool newLayer() const { return newLayer_; }
    void setNewLayer(bool v);
    bool allFrames() const { return allFrames_; }
    void setAllFrames(bool v);
    bool fitToStage() const { return fit_; }
    void setFitToStage(bool v);
    bool gifFit() const { return gifFit_; }
    void setGifFit(bool v);
    int gifScale() const { return gifScale_; }
    void setGifScale(int percent);
    QVariantList layerChoices() const;
    qulonglong gifLayer() const { return gifLayer_; }
    void setGifLayer(qulonglong id);
    bool gifReplace() const { return gifReplace_; }
    void setGifReplace(bool v);
    int gifAt() const { return gifAt_ + 1; }
    void setGifAt(int frameNumber);
    int gifAtMax() const;
    bool gifAdjustFps() const { return gifAdjustFps_; }
    void setGifAdjustFps(bool v);
    int gifSuggestedFps() const;
    QString gifInfo() const;
    QString gifWarning() const;
    QString confirmText() const { return confirmText_; }
    QSize gifTargetSize() const;
    qint64 gifEstimatedBytes() const;

    // Abre um arquivo escolhido no menu: `kind` = photo, file, gif, audio, font. Reconhece pelo conteúdo e segue o fluxo.
    Q_INVOKABLE bool openFile(const QString& pathOrUrl, const QString& kind = QStringLiteral("file"));
    Q_INVOKABLE bool placeImage();     // imagem: decodifica e abre a caixa de transformação
    // vídeo: uma camada de vídeo na agulha, do tamanho do Stage (cabendo), e (opções) os quadros e o áudio. UM passo.
    Q_INVOKABLE bool placeVideo();
    bool videoSupported() const;
    bool videoFrames() const { return videoFrames_; }
    void setVideoFrames(bool v);
    bool videoAudio() const { return videoAudio_; }
    void setVideoAudio(bool v);
    bool videoHasAudio() const { return video_.hasAudio; }
    Q_INVOKABLE bool startGif();       // GIF: começa a decodificar (segundo plano)
    Q_INVOKABLE bool confirmReplace(); // GIF sobre quadros com desenho: o usuário confirmou
    Q_INVOKABLE void cancel();         // cancela o que estiver em andamento (diálogo, decodificação ou confirmação)
    Q_INVOKABLE void clearStatus() { setStatus(QString()); }
    bool waitForGif(int timeoutMs = 30000); // testes: espera a decodificação terminar

signals:
    void languageChanged(); // os textos das propriedades foram traduzidos de novo
    void stateChanged();
    void statusChanged();
    void progressChanged();
    void optionsChanged();
    void finished(bool ok); // GIF importado (ou não)

private:
    struct GifJob;
    AnimationDocument* doc() const;
    void setMode(const QString& mode);
    void setStatus(const QString& text);
    void reset();
    void onGifDecoded();
    bool applyGif();
    qint64 patchBudgetBytes() const;

    EditorController* editor_;
    StageController* stage_;
    QPointer<SelectionController> selection_;
    QPointer<TextController> text_;
    QPointer<AudioController> audio_;
    QString mode_;
    QString path_;
    QString summary_;
    QString status_;
    QString confirmText_;
    double progress_ = 0;
    media::FileProbe probe_;
    // imagem
    bool newLayer_ = false;
    bool imageLayer_ = true;
    bool allFrames_ = false;
    bool fit_ = true;
    // vídeo
    MediaAsset video_;
    bool videoFrames_ = true;
    bool videoAudio_ = true;
    // GIF
    media::GifInfo gif_;
    bool gifFit_ = true;
    int gifScale_ = 100;
    qulonglong gifLayer_ = 0;
    bool gifReplace_ = false;
    int gifAt_ = 0;
    bool gifAdjustFps_ = false;
    std::shared_ptr<GifJob> job_;
    QThread* worker_ = nullptr;
    QTimer progressTimer_;
};

} // namespace flippad
