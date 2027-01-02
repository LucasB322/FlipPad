#include "timeline/LayerListModel.h"

#include <algorithm>

namespace flippad {

LayerListModel::LayerListModel(AnimationDocument* document, QObject* parent)
    : QAbstractListModel(parent)
    , doc_(document)
{
    connect(doc_, &AnimationDocument::layerAboutToBeInserted, this,
            [this](int i) { beginInsertRows(QModelIndex(), i, i); });
    connect(doc_, &AnimationDocument::layerInserted, this, [this](int) { endInsertRows(); });

    connect(doc_, &AnimationDocument::layerAboutToBeRemoved, this,
            [this](int i) { beginRemoveRows(QModelIndex(), i, i); });
    connect(doc_, &AnimationDocument::layerRemoved, this, [this](int, quint64) { endRemoveRows(); });

    connect(doc_, &AnimationDocument::layerAboutToBeMoved, this, [this](int from, int to) {
        moving_ = beginMoveRows(QModelIndex(), from, from, QModelIndex(), to > from ? to + 1 : to);
    });
    connect(doc_, &AnimationDocument::layerMoved, this, [this](int, int) {
        if (moving_)
            endMoveRows();
        moving_ = false;
    });

    connect(doc_, &AnimationDocument::layerChanged, this, [this](quint64, int index) {
        const QModelIndex i = this->index(index);
        emit dataChanged(i, i, {NameRole, KindRole, VisibleRole, OpacityRole, LockedRole, BlendRole, ContentRole, EffectsRole});
    });

    // A miniatura de cada camada mostra o quadro ATUAL.
    connect(doc_, &AnimationDocument::currentFrameChanged, this, [this](quint64, int) { notifyContentChanged(); });
    connect(doc_, &AnimationDocument::celChanged, this, [this](quint64 frameId, quint64 layerId, int) {
        if (frameId != doc_->currentFrameId())
            return;
        const int row = doc_->indexOfLayer(layerId);
        if (row >= 0)
            emit dataChanged(index(row), index(row), {ContentIdRole});
    });
}

void LayerListModel::notifyContentChanged()
{
    if (rowCount() > 0)
        emit dataChanged(index(0), index(rowCount() - 1), {ContentIdRole});
}

int LayerListModel::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : doc_->layerCount();
}

QVariant LayerListModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= doc_->layerCount())
        return {};
    const Layer& layer = doc_->layerAt(index.row());
    switch (role) {
    case LayerIdRole:
        return QVariant::fromValue<qulonglong>(layer.id);
    case NameRole:
        return layer.name;
    case KindRole:
        return layerKindName(layer.kind);
    case VisibleRole:
        return layer.visible;
    case OpacityRole:
        return layer.opacity;
    case LockedRole:
        return layer.locked;
    case BlendRole:
        return layerBlendName(layer.blend);
    case ContentRole:
        return layerContentName(layer.content);
    case EffectsRole:
        return int(std::count_if(layer.effects.cbegin(), layer.effects.cend(), [](const LayerEffect& e) { return e.enabled; }));
    case ContentIdRole: {
        const CelPtr cel = doc_->cel(doc_->currentFrameId(), layer.id);
        return QVariant::fromValue<qulonglong>(cel ? cel->id() : 0);
    }
    default:
        return {};
    }
}

QHash<int, QByteArray> LayerListModel::roleNames() const
{
    return {
        {LayerIdRole, "layerId"},         {NameRole, "layerName"},       {KindRole, "layerKind"},
        {VisibleRole, "layerVisible"},    {OpacityRole, "layerOpacity"}, {LockedRole, "layerLocked"},
        {ContentIdRole, "contentId"},     {BlendRole, "layerBlend"},     {ContentRole, "layerContent"},
        {EffectsRole, "layerEffects"},
    };
}

} // namespace flippad
