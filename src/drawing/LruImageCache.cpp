#include "drawing/LruImageCache.h"

namespace flippad {

void LruImageCache::setBudgetBytes(qint64 bytes)
{
    budget_ = qMax<qint64>(0, bytes);
    evict(0);
}

void LruImageCache::setStaleBudgetBytes(qint64 bytes)
{
    staleBudget_ = qMax<qint64>(0, bytes);
    evictStale(0);
}

bool LruImageCache::lookup(quint64 key, QImage* out, QPoint* origin)
{
    auto it = entries_.find(key);
    if (it == entries_.end()) {
        ++misses_;
        return false;
    }
    ++hits_;
    it->lastUse = ++useCounter_;
    if (it->demoted) { // voltou a ser usada: deixa de ser "superada"
        it->demoted = false;
        staleBytes_ -= it->image.sizeInBytes();
    }
    if (out)
        *out = it->image;
    if (origin)
        *origin = it->origin;
    return true;
}

void LruImageCache::drop(QHash<quint64, Entry>::iterator it)
{
    bytes_ -= it->image.sizeInBytes();
    if (it->demoted)
        staleBytes_ -= it->image.sizeInBytes();
    entries_.erase(it);
}

void LruImageCache::insert(quint64 key, const QImage& image, QPoint origin)
{
    auto it = entries_.find(key);
    if (it != entries_.end()) {
        bytes_ -= it->image.sizeInBytes();
        if (it->demoted) {
            staleBytes_ -= it->image.sizeInBytes();
            it->demoted = false;
        }
        it->image = image;
        it->origin = origin;
        it->lastUse = ++useCounter_;
    } else {
        entries_.insert(key, Entry{image, origin, ++useCounter_, false, 0});
    }
    bytes_ += image.sizeInBytes();
    evict(key); // a entrada recém-inserida nunca é descartada por esta chamada
}

void LruImageCache::demote(quint64 key)
{
    auto it = entries_.find(key);
    if (it == entries_.end() || it->demoted)
        return;
    it->demoted = true;
    it->demotedSeq = ++demoteCounter_;
    it->lastUse = 0;
    staleBytes_ += it->image.sizeInBytes();
    evictStale(key);
}

void LruImageCache::clear()
{
    entries_.clear();
    bytes_ = 0;
    staleBytes_ = 0;
}

void LruImageCache::evictStale(quint64 keep)
{
    while (staleBytes_ > staleBudget_) {
        auto victim = entries_.end();
        for (auto it = entries_.begin(); it != entries_.end(); ++it) {
            if (!it->demoted || it.key() == keep)
                continue;
            if (victim == entries_.end() || it->demotedSeq < victim->demotedSeq)
                victim = it;
        }
        if (victim == entries_.end())
            break;
        drop(victim);
    }
}

void LruImageCache::evict(quint64 keep)
{
    evictStale(keep);
    while (bytes_ > budget_ && entries_.size() > 1) {
        auto victim = entries_.end();
        for (auto it = entries_.begin(); it != entries_.end(); ++it) {
            if (it.key() == keep)
                continue;
            if (victim == entries_.end() || it->lastUse < victim->lastUse)
                victim = it;
        }
        if (victim == entries_.end())
            break;
        drop(victim);
    }
}

} // namespace flippad
