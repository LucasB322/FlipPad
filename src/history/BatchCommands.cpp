#include "history/BatchCommands.h"

#include <utility>

namespace flippad {

FramesCommand::FramesCommand(AnimationDocument* doc, const QString& text, QList<AnimationFrame> before, FrameId currentBefore,
                             QList<AnimationFrame> after, FrameId currentAfter, int mergeId)
    : QUndoCommand(text)
    , doc_(doc)
    , before_(std::move(before))
    , after_(std::move(after))
    , currentBefore_(currentBefore)
    , currentAfter_(currentAfter)
    , mergeId_(mergeId)
{
}

void FramesCommand::redo()
{
    doc_->replaceFrames(after_, currentAfter_);
}

void FramesCommand::undo()
{
    doc_->replaceFrames(before_, currentBefore_);
}

bool FramesCommand::mergeWith(const QUndoCommand* other)
{
    const auto* o = static_cast<const FramesCommand*>(other);
    if (o->doc_ != doc_ || o->mergeId_ != mergeId_)
        return false;
    after_ = o->after_; // o "antes" continua o do primeiro passo do arraste
    currentAfter_ = o->currentAfter_;
    return true;
}

InsertLayerCommand::InsertLayerCommand(AnimationDocument* doc, AnimationDocument::RemovedLayer layer, const QString& text)
    : QUndoCommand(text)
    , doc_(doc)
    , layer_(std::move(layer))
    , previousCurrent_(doc->currentLayerId())
{
}

void InsertLayerCommand::redo()
{
    doc_->restoreLayer(layer_);
    doc_->setCurrentLayerId(layer_.layer.id);
}

void InsertLayerCommand::undo()
{
    const int i = doc_->indexOfLayer(layer_.layer.id);
    if (i >= 0)
        doc_->takeLayer(i);
    doc_->setCurrentLayerId(previousCurrent_);
}

void CompositeCommand::redo()
{
    for (auto& c : children_)
        c->redo();
}

void CompositeCommand::undo()
{
    for (auto it = children_.rbegin(); it != children_.rend(); ++it)
        (*it)->undo();
}

} // namespace flippad
