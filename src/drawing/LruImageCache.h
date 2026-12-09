#pragma once
#include <QHash>
#include <QImage>
#include <QPoint>

namespace flippad {

// Cache de imagens com orçamento de memória em bytes e descarte do menos usado (LRU). Chave
// genérica de 64 bits (id de conteúdo, par conteúdo/largura, etc.). As imagens guardadas são
// tratadas como imutáveis (cópias rasas compartilham pixels). NÃO é thread-safe: quem a usa
// em várias threads (ContentRasterCache) protege com um mutex.
class LruImageCache {
public:
    explicit LruImageCache(qint64 budgetBytes)
        : budget_(qMax<qint64>(0, budgetBytes))
    {
    }

    qint64 budgetBytes() const { return budget_; }
    void setBudgetBytes(qint64 bytes);

    bool lookup(quint64 key, QImage* out, QPoint* origin = nullptr); // um acerto marca a entrada como usada agora
    void insert(quint64 key, const QImage& image, QPoint origin = QPoint());
    bool contains(quint64 key) const { return entries_.contains(key); }
    // Marca a entrada como SUPERADA (ex.: versão antiga do histórico): vira a primeira candidata ao
    // descarte, e o total de bytes de entradas superadas é limitado por setStaleBudgetBytes. Se alguém
    // voltar a usar a entrada (lookup), ela deixa de ser superada.
    void demote(quint64 key);
    void setStaleBudgetBytes(qint64 bytes);
    qint64 staleBytes() const { return staleBytes_; }
    void clear();

    qint64 bytesUsed() const { return bytes_; }
    int count() const { return int(entries_.size()); }
    quint64 hits() const { return hits_; }
    quint64 misses() const { return misses_; }

private:
    struct Entry {
        QImage image;
        QPoint origin;
        quint64 lastUse = 0;
        bool demoted = false;
        quint64 demotedSeq = 0;
    };
    void evict(quint64 keep);
    void evictStale(quint64 keep);
    void drop(QHash<quint64, Entry>::iterator it);

    QHash<quint64, Entry> entries_;
    qint64 budget_;
    qint64 bytes_ = 0;
    qint64 staleBytes_ = 0;
    qint64 staleBudget_ = 8LL * 1024 * 1024;
    quint64 useCounter_ = 0;
    quint64 demoteCounter_ = 0;
    quint64 hits_ = 0;
    quint64 misses_ = 0;
};

} // namespace flippad
