#pragma once
#include <optional>

#include <QObject>
#include <QVariantMap>

#include "domain/Layer.h"
#include "domain/Media.h"

namespace flippad {

class AnimationDocument;
class AudioController;
class EditorController;

// A camada de IMAGEM ou de VÍDEO atual (Mega Update, Parte 1): os números da colocação (posição, tamanho, rotação,
// espelho), o recorte, os quadros em que aparece, o trecho do vídeo, voltar ao tamanho original, caber no Stage, copiar
// e colar a camada (levando o arquivo: dá para colar em outro projeto) e as informações do arquivo. Mover, escalar e
// girar com a mão é a caixa de transformação (SelectionController::beginMediaTransform). Cada mudança é um passo do
// histórico; um arraste também (`dragging` + endDrag). O arquivo original nunca muda.
class MediaLayerController : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool active READ active NOTIFY changed)          // a camada atual é de imagem ou vídeo
    Q_PROPERTY(bool panelVisible READ panelVisible NOTIFY changed) // o painel aparece ao escolher uma camada de mídia
    Q_PROPERTY(QString kind READ kind NOTIFY changed)           // "image", "video" ou ""
    Q_PROPERTY(QVariantMap info READ info NOTIFY changed)       // nome, formato, tamanho, bytes, duração...
    Q_PROPERTY(int startFrame READ startFrame NOTIFY changed)   // 1..N
    Q_PROPERTY(int frameCount READ frameCount NOTIFY changed)   // 0 = até o fim
    Q_PROPERTY(double positionX READ positionX NOTIFY changed)  // centro, em pixels do projeto
    Q_PROPERTY(double positionY READ positionY NOTIFY changed)
    Q_PROPERTY(double widthPx READ widthPx NOTIFY changed)      // tamanho na tela (já recortada), em pixels do projeto
    Q_PROPERTY(double heightPx READ heightPx NOTIFY changed)
    Q_PROPERTY(double rotation READ rotation NOTIFY changed)
    Q_PROPERTY(bool flippedH READ flippedH NOTIFY changed)
    Q_PROPERTY(bool flippedV READ flippedV NOTIFY changed)
    Q_PROPERTY(double cropLeft READ cropLeft NOTIFY changed)    // fração cortada de cada lado, 0..1
    Q_PROPERTY(double cropTop READ cropTop NOTIFY changed)
    Q_PROPERTY(double cropRight READ cropRight NOTIFY changed)
    Q_PROPERTY(double cropBottom READ cropBottom NOTIFY changed)
    Q_PROPERTY(double trimStart READ trimStart NOTIFY changed)  // vídeo: s do arquivo
    Q_PROPERTY(double trimEnd READ trimEnd NOTIFY changed)
    Q_PROPERTY(bool canPaste READ canPaste NOTIFY clipboardChanged)
    Q_PROPERTY(QString videoTime READ videoTime NOTIFY changed) // vídeo: o instante do arquivo no quadro atual ("" = fora)
    Q_PROPERTY(bool videoSupported READ videoSupported CONSTANT)  // este aparelho mostra vídeo (FFmpeg)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
public:
    explicit MediaLayerController(EditorController* editor, QObject* parent = nullptr);

    bool active() const { return current() != nullptr; }
    bool panelVisible() const;
    Q_INVOKABLE void hidePanel();
    QString kind() const;
    QVariantMap info() const;
    int startFrame() const;
    int frameCount() const;
    double positionX() const;
    double positionY() const;
    double widthPx() const;
    double heightPx() const;
    double rotation() const;
    bool flippedH() const;
    bool flippedV() const;
    double cropLeft() const;
    double cropTop() const;
    double cropRight() const;
    double cropBottom() const;
    double trimStart() const;
    double trimEnd() const;
    bool canPaste() const { return clipboard_.has_value(); }
    QString videoTime() const;
    bool videoSupported() const;
    void setAudio(AudioController* audio) { audio_ = audio; }
    QString status() const { return status_; }

    Q_INVOKABLE bool setFrames(int startFrameNumber, int frameCount); // 1..N; 0 = até o fim
    Q_INVOKABLE bool setPosition(double x, double y, bool dragging = false);
    Q_INVOKABLE bool setSize(double width, double height, bool keepAspect = true, bool dragging = false);
    Q_INVOKABLE bool setRotation(double degrees, bool dragging = false);
    Q_INVOKABLE bool flipHorizontal();
    Q_INVOKABLE bool flipVertical();
    // Recorte: quanto sai de cada lado (0..1, sobra pelo menos 1% da imagem). O centro do que sobra fica no lugar.
    Q_INVOKABLE bool setCrop(double left, double top, double right, double bottom, bool dragging = false);
    Q_INVOKABLE bool resetPlacement(); // tamanho original, centro do Stage, sem rotação, espelho nem recorte
    Q_INVOKABLE bool fitToStage();     // cabe inteira no Stage, centralizada
    Q_INVOKABLE bool setTrim(double startSeconds, double endSeconds, bool dragging = false); // vídeo
    // Vídeo: o áudio numa faixa da Área de Áudio, alinhado com a camada (o mesmo arquivo, sem cópia). Um passo.
    Q_INVOKABLE bool separateAudio();
    // Rotoscopia: o vídeo fica a 50% e bloqueado, com uma camada de desenho nova por cima, pronta. Um passo.
    Q_INVOKABLE bool prepareRotoscope();
    Q_INVOKABLE bool copyLayer();
    Q_INVOKABLE bool pasteLayer(); // acima da camada atual, a partir do quadro atual
    Q_INVOKABLE void endDrag();
    Q_INVOKABLE void clearStatus() { setStatus(QString()); }

signals:
    void changed();
    void clipboardChanged();
    void statusChanged();

private:
    AnimationDocument* doc() const;
    const Layer* current() const;
    const MediaAsset* asset() const;
    bool apply(const MediaPlacement& after, const QString& text, bool dragging);
    void setStatus(const QString& text);
    void reconnect();

    EditorController* editor_;
    AudioController* audio_ = nullptr;
    struct Clip {
        Layer layer;
        MediaAsset asset;
    };
    std::optional<Clip> clipboard_;
    QString status_;
    int dragMergeId_ = 0;
    int dragCounter_ = 9100;
    QList<QMetaObject::Connection> connections_;
    LayerId hiddenFor_ = kInvalidLayerId; // o painel foi fechado nesta camada (volta ao escolher outra)
};

} // namespace flippad
