#include "timeline/TickModel.h"

#include "timeline/FrameSelection.h"

namespace flippad {

TickModel::TickModel(AnimationDocument* document, FrameSelection* selection, QObject* parent)
    : QAbstractListModel(parent)
    , doc_(document)
    , selection_(selection)
{
    rebuild();
    current_ = doc_->currentIndex();
    const auto structural = [this] {
        beginResetModel();
        rebuild();
        endResetModel();
    };
    connect(doc_, &AnimationDocument::frameInserted, this, structural);
    connect(doc_, &AnimationDocument::frameRemoved, this, structural);
    connect(doc_, &AnimationDocument::frameMoved, this, structural);
    connect(doc_, &AnimationDocument::frameHoldChanged, this, structural);
    connect(doc_, &AnimationDocument::celChanged, this, [this](quint64, quint64, int frameIndex) {
        framesChanged(frameIndex, {RevisionRole, CellsRole});
        if (frameIndex + 1 < doc_->frameCount())
            framesChanged(frameIndex + 1, {CellsRole}); // pode ter virado (ou deixado de ser) continuação
    });
    connect(doc_, &AnimationDocument::compositionChanged, this, [this] { allChanged({RevisionRole, CellsRole}); });
    connect(doc_, &AnimationDocument::currentFrameChanged, this, [this](quint64, int index) {
        const int old = current_;
        current_ = index;
        framesChanged(old, {CurrentRole});
        framesChanged(index, {CurrentRole});
    });
    if (selection_)
        connect(selection_, &FrameSelection::changed, this, [this] { allChanged({SelectedRole}); });
}

void TickModel::rebuild()
{
    frameOfTick_.clear();
    firstTick_.clear();
    for (int i = 0; i < doc_->frameCount(); ++i) {
        firstTick_ << int(frameOfTick_.size());
        for (int t = 0; t < doc_->frameAt(i).holdCount(); ++t)
            frameOfTick_ << i;
    }
    current_ = doc_->currentIndex();
}

void TickModel::framesChanged(int frameIndex, const QList<int>& roles)
{
    if (frameIndex < 0 || frameIndex >= firstTick_.size())
        return;
    const int first = firstTick_[frameIndex];
    const int last = first + doc_->frameAt(frameIndex).holdCount() - 1;
    if (last < rowCount())
        emit dataChanged(index(first), index(last), roles);
}

void TickModel::allChanged(const QList<int>& roles)
{
    if (rowCount() > 0)
        emit dataChanged(index(0), index(rowCount() - 1), roles);
}

int TickModel::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : int(frameOfTick_.size());
}

QVariant TickModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || index.row() >= frameOfTick_.size())
        return {};
    const int fi = frameOfTick_[index.row()];
    if (fi >= doc_->frameCount())
        return {};
    const AnimationFrame& frame = doc_->frameAt(fi);
    switch (role) {
    case FrameIndexRole:
        return fi;
    case FrameIdRole:
        return QVariant::fromValue<qulonglong>(frame.id());
    case TickInFrameRole:
        return index.row() - firstTick_[fi];
    case HoldRole:
        return frame.holdCount();
    case SelectedRole:
        return selection_ ? selection_->contains(frame.id()) : fi == doc_->currentIndex();
    case CurrentRole:
        return fi == doc_->currentIndex();
    case RevisionRole:
        return QVariant::fromValue<qulonglong>(frame.revision() + doc_->compositionRevision());
    case CellsRole: {
        QVariantList cells;
        const bool continuation = index.row() > firstTick_[fi];
        const AnimationFrame* previous = fi > 0 ? &doc_->frameAt(fi - 1) : nullptr;
        for (int li = doc_->layerCount() - 1; li >= 0; --li) {
            const LayerId layer = doc_->layerAt(li).id;
            const CelPtr cel = frame.cel(layer);
            const bool held = cel && (continuation || (previous && previous->cel(layer) == cel));
            cells << QVariantMap{{"layer", QVariant::fromValue<qulonglong>(layer)},
                                 {"content", QVariant::fromValue<qulonglong>(cel ? cel->id() : 0)},
                                 {"held", held},
                                 {"empty", !cel}};
        }
        return cells;
    }
    default:
        return {};
    }
}

QHash<int, QByteArray> TickModel::roleNames() const
{
    return {{FrameIndexRole, "frameIndex"}, {FrameIdRole, "frameId"},     {TickInFrameRole, "tickInFrame"},
            {HoldRole, "hold"},             {SelectedRole, "selected"},   {CurrentRole, "current"},
            {RevisionRole, "revision"},     {CellsRole, "cells"}};
}

} // namespace flippad
