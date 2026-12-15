#include "timeline/FrameSelection.h"

#include <algorithm>

namespace flippad {

FrameSelection::FrameSelection(AnimationDocument* document, QObject* parent)
    : QObject(parent)
    , doc_(document)
{
    connect(doc_, &AnimationDocument::frameRemoved, this, [this](int, quint64 id) { prune(id); });
    selectOnly(doc_->currentIndex());
}

QList<int> FrameSelection::indexes() const
{
    QList<int> out;
    out.reserve(ids_.size());
    for (FrameId id : ids_) {
        const int i = doc_->indexOfFrame(id);
        if (i >= 0)
            out << i;
    }
    std::sort(out.begin(), out.end());
    return out;
}

QList<QPair<int, int>> FrameSelection::runs() const
{
    QList<QPair<int, int>> out;
    for (int i : indexes()) {
        if (!out.isEmpty() && out.last().second == i - 1)
            out.last().second = i;
        else
            out.append({i, i});
    }
    return out;
}

void FrameSelection::set(QSet<FrameId> ids, FrameId anchor)
{
    if (ids.isEmpty()) // nunca vazia: o quadro atual
        ids.insert(doc_->currentFrameId());
    if (ids == ids_ && anchor == anchor_)
        return;
    ids_ = std::move(ids);
    anchor_ = anchor;
    emit changed();
}

void FrameSelection::selectOnly(int index)
{
    if (index < 0 || index >= doc_->frameCount())
        return;
    const FrameId id = doc_->frameAt(index).id();
    set({id}, id);
}

void FrameSelection::toggle(int index)
{
    if (index < 0 || index >= doc_->frameCount())
        return;
    const FrameId id = doc_->frameAt(index).id();
    QSet<FrameId> next = ids_;
    if (next.contains(id) && next.size() > 1)
        next.remove(id);
    else
        next.insert(id);
    set(next, id);
}

void FrameSelection::extendTo(int index)
{
    int a = doc_->indexOfFrame(anchor_);
    if (a < 0)
        a = doc_->currentIndex();
    const FrameId keep = doc_->frameAt(a).id();
    selectRange(a, index);
    anchor_ = keep; // a âncora fica onde o gesto começou
}

void FrameSelection::selectRange(int first, int last)
{
    const int n = doc_->frameCount();
    first = qBound(0, first, n - 1);
    last = qBound(0, last, n - 1);
    if (first > last)
        std::swap(first, last);
    QSet<FrameId> next;
    for (int i = first; i <= last; ++i)
        next.insert(doc_->frameAt(i).id());
    set(next, doc_->frameAt(first).id());
}

void FrameSelection::selectAll()
{
    selectRange(0, doc_->frameCount() - 1);
}

void FrameSelection::setIds(const QList<FrameId>& ids, FrameId anchor)
{
    QSet<FrameId> next;
    for (FrameId id : ids)
        if (doc_->indexOfFrame(id) >= 0)
            next.insert(id);
    set(next, anchor);
}

void FrameSelection::followCurrent()
{
    if (!ids_.contains(doc_->currentFrameId()))
        selectOnly(doc_->currentIndex());
}

void FrameSelection::prune(quint64 removed)
{
    if (!ids_.contains(removed))
        return;
    QSet<FrameId> next = ids_;
    next.remove(removed);
    set(next, anchor_ == removed ? kInvalidFrameId : anchor_);
}

} // namespace flippad
