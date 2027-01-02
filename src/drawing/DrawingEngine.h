#pragma once
#include <memory>
#include <QImage>
#include <QObject>

#include "domain/AnimationDocument.h"
#include "drawing/CelRaster.h"
#include "drawing/BrushDabs.h"
#include "drawing/MaterialStroke.h"
#include "drawing/StrokeRenderer.h"
#include "drawing/ContentRasterCache.h"
#include "drawing/MediaRasterizer.h"
#include "drawing/Stabilizer.h"
#include "drawing/InputSample.h"

namespace flippad {

// Motor de desenho: transforma amostras de entrada em traços na CÉLULA selecionada
// (quadro atual x camada atual) e mantém os rasters. NÃO conhece QML, janelas nem o
// histórico:
//   - ao terminar um traço, o motor monta o conteúdo novo (cópia ao editar) e emite
//     strokeFinished(antes, depois); quem escuta (o EditorController) registra a troca
//     no histórico, o que também a aplica ao documento;
//   - enquanto o traço está em andamento, o desenho vai para uma imagem de trabalho
//     própria do motor; o raster em cache do conteúdo anterior NUNCA é alterado;
//   - se ninguém registrar o traço, o documento não muda e nada fica inconsistente.
class DrawingEngine : public QObject {
    Q_OBJECT
public:
    // MediaLayer (Mega Update): camada de imagem ou vídeo — não recebe traços (desenhe numa camada de desenho por cima)
    enum class BlockReason { None, InputDisabled, LayerLocked, LayerHidden, MediaLayer };

    explicit DrawingEngine(AnimationDocument* document, QObject* parent = nullptr);

    AnimationDocument* document() const { return doc_; }
    // camadas de imagem e de vídeo (Mega Update): o raster vem daqui (celRaster já consulta)
    MediaRasterizer& media() { return media_; }
    // O instante do ARQUIVO de vídeo que a camada mostra no quadro `frameIndex` (-1 = fora do trecho / não é vídeo).
    qint64 videoTimeAt(const Layer& layer, int frameIndex) const;

    // --- pincel atual ---------------------------------------------------------------
    const BrushSettings& brush() const { return brush_; }
    void setBrush(const BrushSettings& brush);
    void setTool(ToolType tool);
    void setColor(const QColor& color);
    void setWidth(float width);
    void setPressureSensitive(bool enabled);

    // --- sessão de traço ----------------------------------------------------------------
    bool isInputEnabled() const { return inputEnabled_; }
    void setInputEnabled(bool enabled); // desabilitar finaliza o traço em andamento
    // Por que não dá para desenhar agora (para a interface avisar o usuário).
    BlockReason blockReason() const;
    bool canDraw() const { return blockReason() == BlockReason::None; }

    bool isStroking() const { return stroking_; }
    FrameId strokeFrameId() const { return liveFrame_; }
    LayerId strokeLayerId() const { return liveLayer_; }
    const Stroke& liveStroke() const { return live_; }

    bool beginStroke(const InputSample& sample);
    bool addSample(const InputSample& sample);
    bool endStroke();    // emite strokeFinished
    void cancelStroke(); // descarta o traço (o documento não muda)

    // --- imagens ----------------------------------------------------------------------------
    // Raster ESPARSO da célula (durante o traço nessa célula, a imagem ao vivo, que também é esparsa: só cobre a
    // área do desenho e cresce conforme o traço avança). Nulo se a célula estiver vazia. Cópia rasa: não modifique.
    CelRaster celRaster(FrameId frame, LayerId layer);
    // Conveniência (testes/exportação): a célula como imagem do tamanho do canvas; nula se vazia.
    QImage celImage(FrameId frame, LayerId layer);
    ContentRasterCache& cache() { return cache_; }

    // --- Stage e Backstage -----------------------------------------------------------------------------
    // O Stage é o quadro (0,0)-(W,H) que é reproduzido e exportado; a ÁREA DE TRABALHO é o Stage mais o Backstage ao
    // redor, onde também se desenha e onde o desenho é preservado. A entrada é limitada à área de trabalho (os pontos
    // ficam na borda se o cursor passar dela), o que também limita a memória dos rasters. Padrão: área = Stage.
    QRect stageRect() const { return cache_.stageRect(); }
    QRect workspaceRect() const { return workspace_; }
    void setWorkspaceRect(const QRect& workspace); // descarta os rasters em cache (serão refeitos); encerra um traço em andamento
    // Retângulo (coordenadas do quadro) coberto pela imagem ao vivo; vazio fora de um traço. Para testes e medições.
    QRect liveRasterRect() const { return liveRaster_.isNull() ? QRect() : liveRaster_.rect(); }

    // --- pintura avançada (V.3 fase 3) -----------------------------------------------------------------
    // Estabilização (0..1) aplicada às próximas amostras; os pontos guardados já saem estabilizados.
    float stabilization() const { return stabilization_; }
    void setStabilization(float amount);
    // Preenche a região da camada atual sob `stagePoint` (balde). Solto dentro do Stage, o preenchimento fica no Stage;
    // no Backstage, vale a área de trabalho. Vira um traço (remendo) no histórico. Falso se nada mudaria ou se a camada
    // não aceita edição.
    bool fillAt(QPointF stagePoint, const QColor& color, int tolerance = 32);
    // Mega Update, Parte 2 — os 3 baldes: só a camada atual; fechando falhas de até `gap` px; ou com as bordas de TODAS as
    // camadas visíveis (a cor vai para a camada atual: linhas numa camada, cor na outra).
    enum class FillMode { Region, CloseGaps, AllLayers };
    bool fillAt(QPointF stagePoint, const QColor& color, int tolerance, FillMode mode, int gap);

signals:
    void workspaceChanged(const QRect& workspace); // a área de trabalho (Stage + Backstage) mudou
    void brushChanged();
    void inputEnabledChanged(bool enabled);
    void strokingChanged(bool stroking);
    // Região do canvas (pixels) alterada ao vivo; retângulo vazio = célula inteira.
    void celImageChanged(quint64 frameId, quint64 layerId, const QRect& dirty);
    void strokeFinished(quint64 frameId, quint64 layerId, const flippad::CelPtr& before,
                        const flippad::CelPtr& after);

private:
    StrokePoint toPoint(const InputSample& s) const; // limitado à área de trabalho
    enum class LiveMode { Mask, Smudge, Material };
    QRect neededLiveRect() const;                     // área que os traços ao vivo podem pintar (dentro da área de trabalho)
    QRect feedLivePoints();                           // carimbos (máscara ou mistura) dos pontos novos; devolve a área suja
    QRect paintClassicMask(int first, int last);      // peças do motor clássico na máscara + composição
    void ensureLiveCovers(const QRect& needed);       // cresce a imagem ao vivo (com folga) se preciso
    bool drawLivePieces(bool finished);
    void paintPendingMaterial(); // a peça de papel é pintada uma vez por quadro mostrado, não a cada amostra da caneta
    void resetLive();

    AnimationDocument* doc_;
    ContentRasterCache cache_;
    MediaRasterizer media_;
    BrushSettings brush_;
    bool inputEnabled_ = true;

    bool stroking_ = false;
    Stroke live_;
    FrameId liveFrame_ = kInvalidFrameId;
    LayerId liveLayer_ = kInvalidLayerId;
    CelPtr startCel_;
    QRect workspace_;
    CelRaster liveRaster_;       // imagem de trabalho ESPARSA do traço em andamento (base + traço)
    QPointF liveMin_, liveMax_;  // caixa dos pontos do traço ao vivo (cresce a cada amostra)
    LiveMode liveMode_ = LiveMode::Mask;
    QImage liveMask_;            // máscara do traço (A8), mesma área da imagem ao vivo (modo Mask)
    CelRaster liveBase_;         // raster da célula antes do traço (imutável): a composição ao vivo parte dele
    std::unique_ptr<DabWalker> walker_;
    std::unique_ptr<Smudger> smudger_;
    std::unique_ptr<MaterialStroke> material_;   // a peça de papel em andamento (modo Material)
    QRect materialPending_;      // o que mudou nela desde a última vez que alguém olhou
    StrokeRenderer::CoverageTiles classicTiles_; // ladrilhos de cobertura do traço clássico ao vivo
    int fedPoints_ = 0;          // pontos já entregues à caminhada de carimbos
    QRect smudgeArea_;           // pixels alterados pela mistura (vira o remendo)
    float stabilization_ = 0.f;
    Stabilizer stabilizer_;
    int drawnPieces_ = 0;
};

} // namespace flippad
