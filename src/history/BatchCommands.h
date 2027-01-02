#pragma once
#include <memory>
#include <vector>

#include <QList>
#include <QUndoCommand>

#include "domain/AnimationDocument.h"

namespace flippad {

// Comandos em lote da timeline (V.3 fase 4).
//
// FramesCommand guarda a lista de quadros ANTES e DEPOIS (ids, ordem, exposições e as REFERÊNCIAS das células, que são
// imutáveis: copiar a lista não copia desenho) e aplica com AnimationDocument::replaceFrames. Excluir, duplicar, colar,
// recortar, mover, reordenar, ajustar exposição, espelhar e limpar vários quadros viram UM passo do histórico, e desfazer
// devolve exatamente o estado anterior, em todas as camadas ao mesmo tempo.
class FramesCommand : public QUndoCommand {
public:
    // `mergeId` > 0: comandos consecutivos com o mesmo id viram um passo (ex.: arrastar a borda de exposição).
    FramesCommand(AnimationDocument* doc, const QString& text, QList<AnimationFrame> before, FrameId currentBefore,
                  QList<AnimationFrame> after, FrameId currentAfter, int mergeId = 0);
    void redo() override;
    void undo() override;
    int id() const override { return mergeId_ > 0 ? mergeId_ : -1; }
    bool mergeWith(const QUndoCommand* other) override;

private:
    AnimationDocument* doc_;
    QList<AnimationFrame> before_;
    QList<AnimationFrame> after_;
    FrameId currentBefore_;
    FrameId currentAfter_;
    int mergeId_;
};

// Insere uma camada já com células (duplicar camada). Desfazer remove a camada e as células dela.
class InsertLayerCommand : public QUndoCommand {
public:
    InsertLayerCommand(AnimationDocument* doc, AnimationDocument::RemovedLayer layer, const QString& text);
    void redo() override;
    void undo() override;

private:
    AnimationDocument* doc_;
    AnimationDocument::RemovedLayer layer_;
    LayerId previousCurrent_;
};

// Vários comandos como um só passo (refaz na ordem, desfaz na ordem inversa). Ex.: combinar camadas = trocar as células
// da camada de baixo em todos os quadros + excluir a de cima.
class CompositeCommand : public QUndoCommand {
public:
    explicit CompositeCommand(const QString& text) : QUndoCommand(text) {}
    void add(std::unique_ptr<QUndoCommand> command) { children_.push_back(std::move(command)); }
    void redo() override;
    void undo() override;

private:
    std::vector<std::unique_ptr<QUndoCommand>> children_;
};

} // namespace flippad
