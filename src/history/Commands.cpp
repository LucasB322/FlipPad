#include "history/Commands.h"

#include <utility>

namespace flippad {

// ------------------------------------------------------------------------ SetCel
SetCelCommand::SetCelCommand(AnimationDocument* doc, FrameId frame, LayerId layer, CelPtr before, CelPtr after,
                             const QString& text)
    : QUndoCommand(text)
    , doc_(doc)
    , frame_(frame)
    , layer_(layer)
    , before_(std::move(before))
    , after_(std::move(after))
{
}

void SetCelCommand::redo()
{
    if (!first_) {
        doc_->setCurrentFrameId(frame_);
        doc_->setCurrentLayerId(layer_);
    }
    first_ = false;
    doc_->setCel(frame_, layer_, after_);
}

void SetCelCommand::undo()
{
    doc_->setCel(frame_, layer_, before_);
    doc_->setCurrentFrameId(frame_);
    doc_->setCurrentLayerId(layer_);
}

// ------------------------------------------------------------------------ frames
AddFrameCommand::AddFrameCommand(AnimationDocument* doc, FrameId newId, int index)
    : QUndoCommand(QObject::tr("Novo quadro"))
    , doc_(doc)
    , newId_(newId)
    , index_(index)
    , previousCurrent_(doc->currentFrameId())
{
}

void AddFrameCommand::redo()
{
    doc_->insertFrame(index_, AnimationFrame(newId_));
    doc_->setCurrentFrameId(newId_);
}

void AddFrameCommand::undo()
{
    const int i = doc_->indexOfFrame(newId_);
    if (i >= 0)
        doc_->takeFrame(i);
    doc_->setCurrentFrameId(previousCurrent_);
}

DuplicateFrameCommand::DuplicateFrameCommand(AnimationDocument* doc, FrameId sourceId, AnimationFrame copy)
    : QUndoCommand(QObject::tr("Duplicar quadro"))
    , doc_(doc)
    , sourceId_(sourceId)
    , copy_(std::move(copy))
{
}

void DuplicateFrameCommand::redo()
{
    const int sourceIndex = doc_->indexOfFrame(sourceId_);
    doc_->insertFrame(sourceIndex + 1, copy_);
    doc_->setCurrentFrameId(copy_.id());
}

void DuplicateFrameCommand::undo()
{
    const int i = doc_->indexOfFrame(copy_.id());
    if (i >= 0)
        doc_->takeFrame(i);
    doc_->setCurrentFrameId(sourceId_);
}

DeleteFrameCommand::DeleteFrameCommand(AnimationDocument* doc, FrameId frameId)
    : QUndoCommand(QObject::tr("Excluir quadro"))
    , doc_(doc)
    , frameId_(frameId)
{
}

void DeleteFrameCommand::redo()
{
    index_ = doc_->indexOfFrame(frameId_);
    saved_ = doc_->takeFrame(index_); // o documento recusa remover o último quadro
}

void DeleteFrameCommand::undo()
{
    if (saved_) {
        doc_->insertFrame(index_, *saved_);
        doc_->setCurrentFrameId(frameId_);
        saved_.reset();
    }
}

MoveFrameCommand::MoveFrameCommand(AnimationDocument* doc, int from, int to)
    : QUndoCommand(QObject::tr("Mover quadro"))
    , doc_(doc)
    , from_(from)
    , to_(to)
{
}

void MoveFrameCommand::redo()
{
    doc_->moveFrame(from_, to_);
}

void MoveFrameCommand::undo()
{
    doc_->moveFrame(to_, from_);
}

// ------------------------------------------------------------------------ layers
AddLayerCommand::AddLayerCommand(AnimationDocument* doc, Layer layer, int index)
    : QUndoCommand(QObject::tr("Nova camada"))
    , doc_(doc)
    , layer_(std::move(layer))
    , index_(index)
    , previousCurrent_(doc->currentLayerId())
{
}

void AddLayerCommand::redo()
{
    if (doc_->insertLayer(index_, layer_))
        doc_->setCurrentLayerId(layer_.id);
}

void AddLayerCommand::undo()
{
    const int i = doc_->indexOfLayer(layer_.id);
    if (i >= 0)
        doc_->takeLayer(i);
    doc_->setCurrentLayerId(previousCurrent_);
}

DeleteLayerCommand::DeleteLayerCommand(AnimationDocument* doc, LayerId layerId)
    : QUndoCommand(QObject::tr("Excluir camada"))
    , doc_(doc)
    , layerId_(layerId)
{
}

void DeleteLayerCommand::redo()
{
    saved_ = doc_->takeLayer(doc_->indexOfLayer(layerId_)); // recusa remover a última camada
}

void DeleteLayerCommand::undo()
{
    if (saved_) {
        doc_->restoreLayer(*saved_);
        doc_->setCurrentLayerId(layerId_);
        saved_.reset();
    }
}

MoveLayerCommand::MoveLayerCommand(AnimationDocument* doc, int from, int to)
    : QUndoCommand(QObject::tr("Mover camada"))
    , doc_(doc)
    , from_(from)
    , to_(to)
{
}

void MoveLayerCommand::redo()
{
    doc_->moveLayer(from_, to_);
}

void MoveLayerCommand::undo()
{
    doc_->moveLayer(to_, from_);
}

UpdateLayerCommand::UpdateLayerCommand(AnimationDocument* doc, LayerId layerId, Layer before, Layer after,
                                       const QString& text, int mergeId)
    : QUndoCommand(text)
    , doc_(doc)
    , layerId_(layerId)
    , before_(std::move(before))
    , after_(std::move(after))
    , mergeId_(mergeId)
{
}

void UpdateLayerCommand::redo()
{
    if (!first_)
        doc_->setCurrentLayerId(layerId_);
    first_ = false;
    doc_->updateLayer(layerId_, after_);
}

void UpdateLayerCommand::undo()
{
    doc_->updateLayer(layerId_, before_);
    doc_->setCurrentLayerId(layerId_);
}

bool UpdateLayerCommand::mergeWith(const QUndoCommand* other)
{
    const auto* o = dynamic_cast<const UpdateLayerCommand*>(other);
    if (!o || o->layerId_ != layerId_ || o->mergeId_ != mergeId_)
        return false;
    after_ = o->after_; // mantém o "antes" original e o "depois" mais recente
    return true;
}

// ------------------------------------------------------------------------------------------------ V.3 fase 7
SetAudioCommand::SetAudioCommand(AnimationDocument* doc, std::optional<AudioTrack> before, std::optional<AudioTrack> after,
                                 const QString& text, int mergeId)
    : doc_(doc)
    , before_(std::move(before))
    , after_(std::move(after))
    , mergeId_(mergeId)
{
    setText(text);
}

void SetAudioCommand::redo()
{
    doc_->setAudio(after_);
}

void SetAudioCommand::undo()
{
    doc_->setAudio(before_);
}

bool SetAudioCommand::mergeWith(const QUndoCommand* other)
{
    const auto* o = dynamic_cast<const SetAudioCommand*>(other);
    if (!o || o->mergeId_ != mergeId_ || mergeId_ <= 0)
        return false;
    after_ = o->after_;
    return true;
}

void SequenceCommand::redo()
{
    for (auto& part : parts_)
        part->redo();
}

void SequenceCommand::undo()
{
    for (auto it = parts_.rbegin(); it != parts_.rend(); ++it)
        (*it)->undo();
}

} // namespace flippad
