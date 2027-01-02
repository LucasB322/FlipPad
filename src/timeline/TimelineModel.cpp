#include "timeline/TimelineModel.h"

#include <algorithm>

#include "timeline/FrameSelection.h"

namespace flippad {

TimelineModel::TimelineModel(AnimationDocument* document, QObject* parent)
    : QAbstractListModel(parent)
    , doc_(document)
{
    connect(doc_, &AnimationDocument::frameAboutToBeInserted, this,
            [this](int i) { beginInsertRows(QModelIndex(), i, i); });
    connect(doc_, &AnimationDocument::frameInserted, this, [this](int) { endInsertRows(); });

    connect(doc_, &AnimationDocument::frameAboutToBeRemoved, this,
            [this](int i) { beginRemoveRows(QModelIndex(), i, i); });
    connect(doc_, &AnimationDocument::frameRemoved, this, [this](int, quint64) { endRemoveRows(); });

    connect(doc_, &AnimationDocument::frameAboutToBeMoved, this, [this](int from, int to) {
        // Em QAbstractItemModel o destino é o índice "antes do qual" a linha entra.
        moving_ = beginMoveRows(QModelIndex(), from, from, QModelIndex(), to > from ? to + 1 : to);
    });
    connect(doc_, &AnimationDocument::frameMoved, this, [this](int, int) {
        if (moving_)
            endMoveRows();
        moving_ = false;
    });

    // estrutura mudou: os inícios em ticks mudam a partir daí
    const auto structure = [this] {
        ticks_.clear();
        allRowsChanged({StartTickRole, CellsRole});
    };
    connect(doc_, &AnimationDocument::frameInserted, this, structure);
    connect(doc_, &AnimationDocument::frameRemoved, this, structure);
    connect(doc_, &AnimationDocument::frameMoved, this, structure);
    connect(doc_, &AnimationDocument::frameHoldChanged, this, [this](quint64, int frameIndex) {
        ticks_.clear();
        const QModelIndex i = this->index(frameIndex);
        emit dataChanged(i, i, {HoldRole});
        if (frameIndex + 1 < rowCount())
            emit dataChanged(index(frameIndex + 1), index(rowCount() - 1), {StartTickRole});
    });
    // Uma célula mudou: a miniatura daquele quadro e as células dele e do seguinte (que pode ter deixado ou passado a
    // ser continuação da exposição).
    connect(doc_, &AnimationDocument::celChanged, this, [this](quint64, quint64, int frameIndex) {
        const QModelIndex i = this->index(frameIndex);
        emit dataChanged(i, i, {RevisionRole, CellsRole});
        if (frameIndex + 1 < rowCount()) {
            const QModelIndex next = this->index(frameIndex + 1);
            emit dataChanged(next, next, {CellsRole});
        }
    });
    // Camadas mudaram (ordem, visibilidade, opacidade, inserção/remoção): todas as miniaturas e linhas mudam.
    connect(doc_, &AnimationDocument::compositionChanged, this, [this] { allRowsChanged({RevisionRole, CellsRole}); });
}

void TimelineModel::allRowsChanged(const QList<int>& roles)
{
    if (rowCount() > 0)
        emit dataChanged(index(0), index(rowCount() - 1), roles);
}

void TimelineModel::setSelection(FrameSelection* selection)
{
    if (selection == selection_)
        return;
    disconnect(selectionConnection_);
    selection_ = selection;
    if (selection_)
        selectionConnection_ = connect(selection_, &FrameSelection::changed, this, [this] { allRowsChanged({SelectedRole}); });
    allRowsChanged({SelectedRole});
}

void TimelineModel::rebuildTicks() const
{
    if (ticks_.size() == doc_->frameCount() + 1)
        return;
    ticks_.clear();
    ticks_.reserve(doc_->frameCount() + 1);
    int t = 0;
    for (int i = 0; i < doc_->frameCount(); ++i) {
        ticks_ << t;
        t += doc_->frameAt(i).holdCount();
    }
    ticks_ << t;
}

int TimelineModel::startTick(int frameIndex) const
{
    rebuildTicks();
    return ticks_.at(qBound(0, frameIndex, int(ticks_.size()) - 1));
}

int TimelineModel::frameAtTick(int tick) const
{
    rebuildTicks();
    // primeiro início > tick, menos um
    const auto it = std::upper_bound(ticks_.cbegin(), ticks_.cend() - 1, tick);
    return qBound(0, int(it - ticks_.cbegin()) - 1, doc_->frameCount() - 1);
}

int TimelineModel::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : doc_->frameCount();
}

QVariant TimelineModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= doc_->frameCount())
        return {};
    const AnimationFrame& frame = doc_->frameAt(index.row());
    switch (role) {
    case FrameIdRole:
        return QVariant::fromValue<qulonglong>(frame.id());
    case RevisionRole: // as duas revisões só crescem: a soma muda sempre que qualquer uma mudar
        return QVariant::fromValue<qulonglong>(frame.revision() + doc_->compositionRevision());
    case HoldRole:
        return frame.holdCount();
    case StartTickRole:
        return startTick(index.row());
    case SelectedRole:
        return selection_ ? selection_->contains(frame.id()) : index.row() == doc_->currentIndex();
    case CellsRole: {
        QVariantList cells;
        const AnimationFrame* previous = index.row() > 0 ? &doc_->frameAt(index.row() - 1) : nullptr;
        for (int li = doc_->layerCount() - 1; li >= 0; --li) {
            const Layer& l = doc_->layerAt(li);
            const LayerId layer = l.id;
            if (l.isMedia()) { // Mega Update: imagem/vídeo — uma faixa colorida nos quadros em que aparece
                const bool on = l.media.visibleAt(index.row());
                cells << QVariantMap{{"layer", QVariant::fromValue<qulonglong>(layer)},
                                     {"content", QVariant::fromValue<qulonglong>(doc_->compositionRevision())},
                                     {"held", false},
                                     {"empty", true},
                                     {"media", layerContentName(l.content)},
                                     {"mediaOn", on},
                                     {"mediaStart", on && index.row() == l.media.startFrame}};
                continue;
            }
            const CelPtr cel = frame.cel(layer);
            const bool held = cel && previous && previous->cel(layer) == cel;
            cells << QVariantMap{{"layer", QVariant::fromValue<qulonglong>(layer)},
                                 {"content", QVariant::fromValue<qulonglong>(cel ? cel->id() : 0)},
                                 {"held", held},
                                 {"empty", !cel},
                                 {"media", QString()}};
        }
        return cells;
    }
    default:
        return {};
    }
}

QHash<int, QByteArray> TimelineModel::roleNames() const
{
    return {
        {FrameIdRole, "frameId"},
        {RevisionRole, "revision"},
        {HoldRole, "hold"},
        {StartTickRole, "startTick"},
        {SelectedRole, "selected"},
        {CellsRole, "cells"},
    };
}

} // namespace flippad
