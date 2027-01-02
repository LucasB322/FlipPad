#pragma once
#include <atomic>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>

#include <QImage>
#include <QSet>
#include <QSize>

#include "domain/CelContent.h"
#include "drawing/CelRaster.h"
#include "drawing/LruImageCache.h"

namespace flippad {

// Cache dos rasters ESPARSOS (só a área tocada pelos traços, ARGB32 premultiplicado, fundo
// transparente) indexado pelo id do CONTEÚDO. Como o conteúdo é imutável, uma entrada nunca fica
// "velha": não existe invalidação, só descarte por memória (LRU com orçamento em bytes). O que for
// descartado é reconstruído a partir dos traços, que nunca saem da memória.
//  - Células vazias não têm conteúdo e não ocupam nada; quadros duplicados compartilham o raster.
//  - Reconstrução: se o raster da versão anterior ainda está em cache, o novo é DERIVADO dele
//    (copia + desenha só o último traço); senão é refeito do zero a partir dos traços.
//  - É seguro chamar de várias threads: a renderização acontece fora do bloqueio e, se outra thread
//    já está montando o mesmo raster, quem chega depois ESPERA em vez de duplicar o trabalho.
class ContentRasterCache {
public:
    static constexpr qint64 kDefaultBudgetBytes = 256LL * 1024 * 1024;

    explicit ContentRasterCache(QSize canvasSize, qint64 budgetBytes = kDefaultBudgetBytes);
    ~ContentRasterCache(); // cancela e espera as tarefas de pré-carga

    QSize canvasSize() const { return canvasSize_; }     // tamanho do STAGE (o quadro exportado)
    QRect stageRect() const { return QRect(QPoint(0, 0), canvasSize_); }
    // Área de trabalho = Stage + Backstage, em coordenadas do quadro (a origem fica negativa quando há margem). Os
    // rasters são recortados por ela; trocar a área descarta os rasters (eram recortados pela antiga) e eles são refeitos.
    QRect workspaceRect() const;
    void setWorkspaceRect(const QRect& workspace);
    void setBudgetBytes(qint64 bytes);

    // Raster do conteúdo (cópia rasa: não modifique); nulo se nada fica visível no canvas.
    CelRaster raster(const CelContent& content);
    // Mega Update, Parte 2: o raster como aparece no quadro `frameIndex` — igual ao de cima para desenhos parados; com
    // linha viva, uma variação por chave (quadros com a mesma variação compartilham o raster).
    CelRaster raster(const CelContent& content, int frameIndex);
    quint64 variantRenderCount() const { return variantRenders_.load(); }
    bool has(ContentId id) const;
    // Há folga para guardar mais um raster sem expulsar ninguém? (uma miniatura não pode tirar da memória o que está em uso)
    bool hasRoom() const;
    // Registra um raster já pronto (desenho ao vivo) para um conteúdo novo.
    void insert(ContentId id, const CelRaster& raster);
    // Versão superada do histórico: vira a primeira candidata ao descarte (continua reconstruível).
    void demote(ContentId id);

    // Pré-carga em segundo plano: renderiza o raster numa thread própria (std::thread + fila protegida por mutex,
    // totalmente visível ao ThreadSanitizer) para a
    // interface não parar quando o quadro for exibido. Ignora o que já está em cache ou em andamento e
    // não roda se o cache estiver quase cheio (não expulsa o que está em uso).
    void prefetch(const CelPtr& content);
    void cancelPrefetch();                       // descarta as tarefas ainda não iniciadas
    bool waitForPrefetch(int msecs = -1); // espera a fila esvaziar e a tarefa em curso terminar
    quint64 prefetchCount() const { return prefetched_.load(); }

    QImage blankImage() const;
    QImage fullImage(const CelRaster& raster) const; // raster colocado numa imagem do tamanho do canvas
    void clear();

    qint64 bytesUsed() const;
    qint64 staleBytes() const; // bytes de versões superadas do histórico (limitados)
    int entryCount() const;
    quint64 renderCount() const { return renders_.load(); }  // refações completas a partir dos traços
    quint64 deriveCount() const { return derives_.load(); }  // derivações a partir da versão anterior
    quint64 hitCount() const;

private:
    CelRaster derive(const QRect& rect, const QImage& parentImage, QPoint parentOrigin, const Stroke& last) const;
    struct PrefetchTask {
        CelPtr content;
        quint64 generation = 0;
    };
    void workerLoop();

    std::atomic<quint64> variantRenders_{0};
    QSize canvasSize_;
    QRect workspace_; // protegido por mutex_
    mutable std::mutex mutex_;
    LruImageCache lru_;
    std::atomic<quint64> renders_{0};
    std::atomic<quint64> derives_{0};
    std::atomic<quint64> generation_{0};
    std::atomic<quint64> prefetched_{0};
    QSet<ContentId> inflight_;  // pré-cargas na fila ou em andamento
    QSet<ContentId> building_;  // rasters sendo montados agora (por qualquer thread)
    std::condition_variable cv_;
    std::deque<PrefetchTask> queue_;       // pré-cargas pedidas (protegida por mutex_)
    std::condition_variable queueCv_;      // acorda o trabalhador
    std::condition_variable idleCv_;       // acorda quem espera a pré-carga terminar
    bool stopping_ = false;
    int activeTasks_ = 0;
    std::thread worker_; // por último: é encerrado (join) no destrutor antes do resto ser destruído
};

} // namespace flippad
