#pragma once
#include <functional>
#include <QHash>
#include <QImage>
#include <QObject>
#include <QPainter>
#include <QRectF>

#include "drawing/DrawingEngine.h"
#include "drawing/LayerComposite.h"
#include "drawing/LruImageCache.h"

namespace flippad {

inline constexpr int kMaxOnionFrames = 5;

struct CompositeOptions {
    bool paper = true;        // preenche o papel (desligado = fundo transparente)
    bool gridVisible = false; // só para a visualização; nunca entra em miniaturas/exportação
    int gridSpacing = 30;     // em pixels do canvas
    bool onionSkin = false;   // só para a visualização
    bool onionNext = true;    // mostrar também os quadros seguintes
    int onionBefore = 1;      // quantos quadros anteriores (0..kMaxOnionFrames)
    int onionAfter = 1;       // quantos quadros seguintes (0..kMaxOnionFrames)
    qreal previousOpacity = 0.30; // opacidade do vizinho mais próximo; os mais distantes vão sumindo
    qreal nextOpacity = 0.18;
    bool onionTint = false;   // colorir os fantasmas (anteriores numa cor, seguintes em outra)
    QColor onionPreviousColor = QColor(232, 69, 60);
    QColor onionNextColor = QColor(31, 99, 255);
    // "Mover desenho": pré-visualização (só visual) da célula atual da camada indicada deslocada em pixels do quadro.
    LayerId previewLayer = kInvalidLayerId;
    QPoint previewOffset;
};

// Composição das camadas (do fundo para o topo, respeitando visibilidade e opacidade) e
// miniaturas. Regras:
//  - A composição só LÊ os rasters das células; nunca altera conteúdo. Onion skin e grade são
//    efeitos temporários da visualização (paintCanvas) e jamais entram em miniaturas nem em
//    composeFrame (a base de qualquer exportação futura).
//  - Onion skin = o quadro anterior/seguinte da CAMADA ATIVA, desenhado logo abaixo do
//    desenho atual dessa camada (camadas de cima continuam por cima).
//  - Miniaturas são desenhadas direto na escala delas, a partir dos traços, e em geral NÃO passam
//    pelo cache de rasters em tamanho real (que fica livre para edição e reprodução). Quando o raster
//    já está pronto, elas o aproveitam; as peças de papel, caras de refazer, são feitas uma vez só.
class FrameRenderer : public QObject {
    Q_OBJECT
public:
    explicit FrameRenderer(DrawingEngine* engine, QObject* parent = nullptr);

    DrawingEngine* engine() const { return engine_; }

    // Pinta a visualização do quadro atual em `target`, respeitando o clip do painter
    // (atualização só da região suja).
    void paintCanvas(QPainter& painter, const QRectF& target, const CompositeOptions& options);
    // Pinta a cena em COORDENADAS DO QUADRO: o chamador já pôs no painter a transformação quadro→dispositivo (zoom e
    // pan). `clip` é a região do quadro a repintar. Desenha o papel e a grade só DENTRO do Stage, e as células
    // inteiras, inclusive o que está no Backstage (a moldura e o véu do Backstage são da vista, não daqui).
    void paintStage(QPainter& painter, const CompositeOptions& options, const QRectF& clip);
    // Cor visível num ponto do quadro (conta-gotas). Fora do Stage não há papel: alfa 0 se não houver desenho.
    QColor sampleColor(QPointF stagePoint, bool includePaper = true);

    // Composição "limpa" (sem grade nem onion skin) de um quadro, do tamanho do canvas.
    QImage composeFrame(FrameId frame, bool withPaper = true);

    QImage frameThumbnail(FrameId frame, int width);                // todas as camadas visíveis
    QImage layerThumbnail(FrameId frame, LayerId layer, int width); // só o conteúdo da camada
    // Verdadeiro: esta miniatura tem peças de papel que ainda não foram feitas, e elas estão sendo preparadas em segundo
    // plano. Quem mostra miniaturas espera e pergunta de novo, em vez de parar a interface (abrir um projeto com dezenas
    // de quadros de papel). Só com a pré-carga ligada; camada 0 = o quadro inteiro.
    bool isPreparingThumbnail(FrameId frame, LayerId layer, int width);
    // Camada de imagem/vídeo naquele quadro, na escala de uma miniatura de `width` (nulo: não é mídia ou não aparece).
    CelRaster mediaThumbnail(FrameId frame, LayerId layer, int width);

    // Pré-carga dos rasters dos próximos quadros em segundo plano (desligada por padrão; o aplicativo liga).
    // Roda sozinha quando o quadro atual muda; um "salto" cancela as tarefas pendentes.
    void setPrefetchEnabled(bool enabled);
    bool prefetchEnabled() const { return prefetch_; }
    void setPrefetchWindow(int ahead, int behind);
    void prefetchAround(int index);

    int thumbnailCount() const { return celThumbs_.count() + frameThumbs_.size(); }

    // --- pré-visualização (fase 5): só a VISTA (paintStage/paintCanvas/conta-gotas) usa; composeFrame, miniaturas e
    // exportação nunca. Nada disso muda o documento.
    // Desenho provisório de uma célula (transformação ou filtro ainda não confirmados).
    void setPreviewOverride(FrameId frame, LayerId layer, const CelRaster& raster);
    void clearPreviewOverride();
    bool hasPreviewOverride() const { return overrideLayer_ != kInvalidLayerId; }
    // Cadeia de efeitos provisória de uma camada (o filtro sendo ajustado, antes de confirmar).
    void setDraftEffects(LayerId layer, const QList<LayerEffect>& effects);
    // Onde uma mudança em `dirty` (pixels de uma célula da camada) aparece depois dos efeitos dela: a vista repinta isso.
    QRect affectedRect(LayerId layer, const QRect& dirty) const;
    void clearDraftEffects();
    EffectCache& effectCache() { return effects_; }
    qint64 thumbnailBytes() const;

signals:
    void previewChanged();

private:
    struct FrameThumb {
        QImage image;
        quint64 frameRevision = 0;
        quint64 compositionRevision = 0;
        int width = 0;
    };

    static constexpr int kMaxFrameThumbs = 4096;

    QImage celThumbnail(const CelContent& content, int width, int frameIndex = -1); // índice: a linha viva daquele quadro
    // Desenha a miniatura de uma célula: do raster pronto, se houver; senão, dos traços.
    void shrinkCel(QImage& thumb, const CelContent& content, int frameIndex, double scale);
    static quint64 thumbKey(const CelContent& content, int width) { return (quint64(content.id()) << 16) | quint64(width & 0xFFFF); }
    void enqueueFrame(int index);
    void drawCel(QPainter& painter, const QRectF& target, FrameId frame, LayerId layer, qreal opacity,
                 const QRectF& clip);
    // Percorre as células na ordem de pintura (onion skin da camada ativa sob o desenho dela, camadas visíveis do fundo
    // para o topo). Comum a paintCanvas e paintStage: a ordem e a opacidade são decididas num só lugar.
    struct DrawItem {
        FrameId frame;
        LayerId layer;
        CelRaster raster; // já com efeitos e máscara (fantasmas: o desenho cru)
        qreal opacity;
        QPainter::CompositionMode mode;
        QColor tint; // inválida = sem coloração (só fantasmas do onion skin são coloridos)
    };
    // O que pintar na vista, na ordem: as camadas compostas (efeitos, máscaras, pré-visualização) e, sob a camada
    // ativa, os fantasmas do onion skin.
    QList<DrawItem> drawList(const CompositeOptions& options);
    QList<LayerSurface> surfacesOf(FrameId frame, bool view);
    // Fantasma colorido: o mesmo alfa do desenho, numa cor só. Guardado por (imagem, cor) — poucos ao mesmo tempo.
    QImage tinted(const QImage& image, const QColor& color);
    QHash<quint64, QImage> tintCache_;
    EffectCache effects_;
    FrameId overrideFrame_ = kInvalidFrameId;
    LayerId overrideLayer_ = kInvalidLayerId;
    CelRaster overrideRaster_;
    // traço ao vivo: o que mudou na célula sendo pintada desde a última composição da vista (efeitos incrementais)
    FrameId liveFrame_ = kInvalidFrameId;
    LayerId liveLayer_ = kInvalidLayerId;
    QRect liveDirty_;
    bool liveFull_ = true;
    LayerId draftLayer_ = kInvalidLayerId;
    QList<LayerEffect> draftEffects_;

    DrawingEngine* engine_;
    bool prefetch_ = false;
    int prefetchAhead_ = 6;
    int prefetchBehind_ = 1;
    int lastPrefetchIndex_ = -1;
    LruImageCache celThumbs_{32LL * 1024 * 1024};
    QHash<FrameId, FrameThumb> frameThumbs_;
};

} // namespace flippad
