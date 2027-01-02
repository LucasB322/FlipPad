#pragma once
#include <functional>
#include <QPointF>
#include <atomic>
#include <memory>
#include <mutex>

#include <QList>
#include <QMetaType>
#include <QRect>
#include <QTransform>

#include "domain/Stroke.h"

namespace flippad {

// Conteúdo de uma célula (camada x quadro): lista ORDENADA de traços (a borracha também é um
// traço, com composição "apagar"). É IMUTÁVEL e compartilhado por std::shared_ptr:
//   - duplicar um quadro copia só ponteiros (nenhum traço, nenhuma imagem);
//   - editar cria um NOVO conteúdo (cópia ao editar) e troca o ponteiro da célula;
//   - desfazer/refazer é trocar ponteiros;
//   - o raster em cache é indexado pelo id do conteúdo e nunca fica "velho".
//
// Memória do histórico: cada versão NÃO copia a lista inteira de traços. Uma versão nova é um nó
// pequeno (ponteiro para a versão anterior + o traço acrescentado); a lista completa só é montada
// sob demanda (strokes()), uma vez por nó, de forma segura entre threads. A cada kMaxChainDepth
// versões a cadeia é "compactada" (o nó guarda a lista completa e solta o ancestral), o que limita
// a profundidade, o custo de montar a lista e o quanto do passado cada versão mantém vivo.
// Cada versão também conhece a área tocada pelos traços (bounds), para rasters esparsos, e o id da
// versão anterior + o último traço, para derivar rasters e miniaturas incrementalmente.
class CelContent : public std::enable_shared_from_this<CelContent> {
public:
    using Ptr = std::shared_ptr<const CelContent>;
    static constexpr int kMaxChainDepth = 64;

    static Ptr create(ContentId id, QList<Stroke> strokes);

    ContentId id() const { return id_; }
    qsizetype strokeCount() const { return count_; }
    // Lista completa (montada na primeira chamada; thread-safe).
    const QList<Stroke>& strokes() const;

    // Novo conteúdo = este + um traço. Este objeto não muda.
    Ptr withStroke(ContentId newId, Stroke stroke) const;

    // Novo conteúdo com TODOS os traços deslocados por `delta` (pixels do quadro; pode sair do Stage e ir para o
    // Backstage). Cada traço copiado recebe um id novo de `newStrokeId` (ids de traço não se repetem entre conteúdos que
    // coexistem no projeto). Este objeto não muda.
    Ptr translated(ContentId newId, QPointF delta, const std::function<StrokeId()>& newStrokeId) const;

    // Novo conteúdo espelhado em torno do centro do Stage (`stage` = retângulo do quadro): horizontal troca esquerda e
    // direita (x -> esq + dir - x), vertical troca cima e baixo. Os pontos, a inclinação da caneta, o ângulo do pincel e
    // os pixels prontos (mistura/preenchimento) são espelhados. Ids de traço novos, como em translated().
    Ptr mirrored(ContentId newId, Qt::Orientation orientation, const QRect& stage, const std::function<StrokeId()>& newStrokeId) const;

    // V.3 fase 5 — transformação VETORIAL (sem reamostrar pixels): mapeia os pontos de todos os traços por `m`, que precisa
    // ser uma semelhança (translação + rotação + escala uniforme + espelhamento). A largura do pincel multiplica pela
    // escala; o ângulo da ponta e a inclinação da caneta giram/espelham junto. Pixels prontos (mistura, preenchimento,
    // mesclagem) só aceitam o que não reamostra: escala 1, ângulos múltiplos de 90° e translação inteira.
    // Devolve nullptr quando `m` não cabe nisso (aí a edição usa o caminho por pixels).
    static bool isSimilarity(const QTransform& m, double* scale = nullptr);
    static bool movesPixelsExactly(const QTransform& m); // escala 1, múltiplo de 90°, translação inteira
    Ptr transformed(ContentId newId, const QTransform& m, const std::function<StrokeId()>& newStrokeId) const;

    // Retângulo (em pixels do canvas, sem recorte) que contém tudo o que os traços podem pintar.
    QRect bounds() const { return bounds_; }
    // Versão anterior e último traço (válidos quando hasLast()): permitem derivar sem refazer tudo.
    bool hasLast() const { return hasLast_; }
    ContentId parentId() const { return parentId_; }
    const Stroke& lastStroke() const { return last_; }
    int chainDepth() const { return depth_; }     // diagnóstico/testes
    // Mega Update, Parte 2: as animações de linha viva usadas pelos traços (sem repetição). Vazio = desenho parado (o
    // raster é o mesmo em todos os quadros); senão o raster depende do quadro exibido.
    const QList<StrokeAnimation>& animations() const { return animations_; }
    bool isAnimated() const { return !animations_.isEmpty(); }
    bool isMaterialized() const { return ready_.load(std::memory_order_acquire); }

    static QRect strokeBounds(const Stroke& stroke);

private:
    explicit CelContent(ContentId id) : id_(id) {}

    ContentId id_;
    qsizetype count_ = 0;
    QRect bounds_;
    bool hasLast_ = false;
    ContentId parentId_ = kInvalidContentId;
    Stroke last_;
    Ptr parent_; // só em nós não compactados (nullptr nas bases)
    int depth_ = 0;
    QList<StrokeAnimation> animations_;
    void noteAnimation(const Stroke& s);

    mutable QList<Stroke> flat_;
    mutable std::atomic<bool> ready_{false};
    mutable std::mutex mutex_;
};

using CelPtr = CelContent::Ptr; // nullptr = célula vazia

} // namespace flippad

Q_DECLARE_METATYPE(flippad::CelPtr)
