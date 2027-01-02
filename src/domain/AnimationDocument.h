#pragma once
#include <memory>
#include <optional>

#include <QHash>
#include <QObject>

#include "domain/AnimationSettings.h"
#include "domain/Scene.h"

namespace flippad {

enum class LayerPreset {
    Standard, // Fundo, Cenário, Personagem, Efeitos (de baixo para cima)
    Single,   // uma única camada ("Camada 1"): documento mínimo
};

// Fonte de verdade da animação. Invariantes:
//  - sempre existe ao menos um quadro e ao menos uma camada;
//  - currentIndex()/currentLayerIndex() são sempre índices válidos;
//  - FrameId, LayerId, ContentId e StrokeId nunca são reutilizados;
//  - toda célula pertence a um quadro e a uma camada existentes.
// As operações de escrita NÃO são desfazíveis por si: o histórico (módulo history) as
// chama por meio de comandos. Cada mutação emite sinais "antes/depois" para modelos
// e caches se manterem em dia.
class AnimationDocument : public QObject {
    Q_OBJECT
public:
    // Camada removida + suas células, para restaurar exatamente no desfazer.
    struct RemovedLayer {
        Layer layer;
        int index = -1;
        QHash<FrameId, CelPtr> cels;
    };

    explicit AnimationDocument(AnimationSettings settings = {}, int initialFrameCount = 3,
                               LayerPreset preset = LayerPreset::Standard, QObject* parent = nullptr);

    // Monta um documento a partir de dados externos (arquivo). Valida a cena; devolve
    // nullptr e a descrição do problema em `error` se for inválida.
    static std::unique_ptr<AnimationDocument> fromScene(AnimationSettings settings, Scene scene,
                                                        LayerId currentLayer, int currentFrameIndex,
                                                        QString* error = nullptr);

    const AnimationSettings& settings() const { return settings_; }
    int framesPerSecond() const { return settings_.framesPerSecond; }
    void setFramesPerSecond(int fps); // limitado a [kMinFps, kMaxFps]
    PlaybackMode playbackMode() const { return settings_.playbackMode; }
    void setPlaybackMode(PlaybackMode mode);
    const Scene& scene() const { return scene_; }

    // --- quadros -------------------------------------------------------------------
    int frameCount() const { return int(scene_.frames.size()); }
    const AnimationFrame& frameAt(int index) const { return scene_.frames.at(index); }
    const AnimationFrame* frameById(FrameId id) const;
    int indexOfFrame(FrameId id) const; // -1 se não existir
    int totalHoldCount() const;

    int currentIndex() const { return currentIndex_; }
    FrameId currentFrameId() const { return scene_.frames.at(currentIndex_).id(); }
    bool setCurrentIndex(int index);
    bool setCurrentFrameId(FrameId id);

    FrameId allocateFrameId() { return nextFrameId_++; }
    bool insertFrame(int index, AnimationFrame frame);   // index em [0, frameCount()]
    std::optional<AnimationFrame> takeFrame(int index);  // recusa remover o último quadro
    bool moveFrame(int from, int to);                    // posição final = to
    // Exposição (duração em ticks de FPS) de um quadro. Limitada a [1, kMaxHold].
    static constexpr int kMaxHold = 1000;
    bool setFrameHold(int index, int hold);
    // Deixa a lista de quadros IGUAL a `frames` (ids, ordem, células, exposições) por meio das operações finas acima
    // (inserir, remover, mover, trocar células), de modo que modelos e caches recebem os sinais de sempre. Quadros com
    // id já existente são atualizados; os ausentes saem; os novos entram. Células de camadas inexistentes são
    // ignoradas. `current` passa a ser o quadro atual (se existir). Recusa (false, nada muda) lista vazia ou ids
    // repetidos/inválidos. Usada pelos comandos em lote da timeline (desfazer = substituir pela lista anterior).
    bool replaceFrames(const QList<AnimationFrame>& frames, FrameId current);
    // --- camadas (índice 0 = fundo) ---------------------------------------------------
    int layerCount() const { return int(scene_.layers.size()); }
    const Layer& layerAt(int index) const { return scene_.layers.at(index); }
    const Layer* layerById(LayerId id) const;
    int indexOfLayer(LayerId id) const; // -1 se não existir

    int currentLayerIndex() const { return currentLayerIndex_; }
    LayerId currentLayerId() const { return scene_.layers.at(currentLayerIndex_).id; }
    bool setCurrentLayerIndex(int index);
    bool setCurrentLayerId(LayerId id);

    LayerId allocateLayerId() { return nextLayerId_++; }
    bool insertLayer(int index, Layer layer);
    std::optional<RemovedLayer> takeLayer(int index);    // recusa remover a última camada
    bool restoreLayer(const RemovedLayer& removed);      // desfaz takeLayer (camada + células)
    bool moveLayer(int from, int to);                    // posição final = to
    // Aplica nome/tipo/visibilidade/opacidade/bloqueio (o id não muda). false se não existir.
    bool updateLayer(LayerId id, const Layer& properties);

    // Sobe quando a composição visual muda por causa das camadas (inserir, remover,
    // reordenar, visibilidade, opacidade). Usada para invalidar miniaturas de quadros.
    quint64 compositionRevision() const { return compositionRevision_; }

    // --- células ---------------------------------------------------------------------
    CelPtr cel(FrameId frame, LayerId layer) const; // nullptr = vazia
    bool setCel(FrameId frame, LayerId layer, CelPtr content); // nullptr limpa a célula
    ContentId allocateContentId() { return nextContentId_++; }
    StrokeId allocateStrokeId() { return nextStrokeId_++; }

    // --- mídia: ativos e áudio em faixas (Mega Update, Parte 1) -------------------------------
    const QList<MediaAsset>& assets() const { return scene_.assets; }
    const MediaAsset* asset(const QString& id) const { return findAsset(scene_.assets, id); }
    // Guarda um ativo; o mesmo conteúdo entra uma vez só (devolve o id; "" = inválido). Fora do histórico: ativos sem uso
    // não vão para o arquivo, então desfazer uma importação é só tirar o clipe ou a camada.
    QString addAsset(MediaAsset asset);
    // A forma de onda de um ativo que ainda não tem (o áudio de um vídeo só é decodificado quando é separado).
    // Metadado: fora do histórico; não muda o id (que é o conteúdo do arquivo).
    bool setAssetPeaks(const QString& id, const QByteArray& peaks);
    const AudioArrangement& audio() const { return scene_.audio; }
    // Troca as faixas e clipes de áudio. Recusa um arranjo inválido (false, nada muda). Desfazível pelo histórico.
    bool setAudio(AudioArrangement audio);
    quint64 allocateAudioId() { return nextAudioId_++; } // ids de faixas, clipes e grupos de áudio
    const QList<EmbeddedFont>& fonts() const { return scene_.fonts; }
    // Guarda (ou atualiza, pela família) uma fonte incorporada. Não entra no histórico: é recurso do projeto, e a
    // gravação só leva as fontes que algum texto usa.
    bool addFont(const EmbeddedFont& font);
    // Mega Update, Parte 2: pontas de pincel do usuário (fora do histórico, como as fontes; a gravação só leva as usadas).
    const QList<BrushTipData>& brushTips() const { return scene_.brushTips; }
    bool addBrushTip(const BrushTipData& tip);

signals:
    void framesPerSecondChanged(int fps);
    void playbackModeChanged();
    void frameHoldChanged(quint64 frameId, int index);

    void frameAboutToBeInserted(int index);
    void frameInserted(int index);
    void frameAboutToBeRemoved(int index);
    void frameRemoved(int index, quint64 frameId);
    void frameAboutToBeMoved(int from, int to);
    void frameMoved(int from, int to);
    void currentFrameChanged(quint64 frameId, int index); // quadro OU índice mudou

    void layerAboutToBeInserted(int index);
    void layerInserted(int index);
    void layerAboutToBeRemoved(int index);
    void layerRemoved(int index, quint64 layerId);
    void layerAboutToBeMoved(int from, int to);
    void layerMoved(int from, int to);
    void layerChanged(quint64 layerId, int index);
    void currentLayerChanged(quint64 layerId, int index); // camada OU índice mudou
    void compositionChanged();

    void celChanged(quint64 frameId, quint64 layerId, int frameIndex);
    void audioChanged();
    void assetsChanged();
    void fontsChanged();

private:
    AnimationDocument(AnimationSettings settings, Scene scene); // usada por fromScene
    void bumpComposition();

    AnimationSettings settings_;
    Scene scene_;
    int currentIndex_ = 0;
    int currentLayerIndex_ = 0;
    FrameId nextFrameId_ = 1;
    LayerId nextLayerId_ = 1;
    ContentId nextContentId_ = 1;
    StrokeId nextStrokeId_ = 1;
    quint64 nextAudioId_ = 1;
    quint64 compositionRevision_ = 0;
};

} // namespace flippad
