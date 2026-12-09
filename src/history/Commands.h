#pragma once
#include <memory>
#include <optional>
#include <vector>

#include <QList>
#include <QUndoCommand>

#include "domain/AnimationDocument.h"

namespace flippad {

// Comandos desfazíveis. Todos guardam apenas referências por id e ponteiros para
// conteúdo imutável (antes/depois), nunca cópias de traços ou imagens.
// Convenção de seleção: na primeira execução (push) a seleção não é alterada, exceto nos
// comandos que CRIAM um quadro/camada (selecionam o novo). Em undo/redo posteriores o
// comando seleciona o quadro/camada afetado, para o usuário ver o efeito.

// Troca o conteúdo de uma célula. Cobre desenhar (traço/borracha) e limpar a célula.
class SetCelCommand : public QUndoCommand {
public:
    SetCelCommand(AnimationDocument* doc, FrameId frame, LayerId layer, CelPtr before, CelPtr after,
                  const QString& text);
    void redo() override;
    void undo() override;

private:
    AnimationDocument* doc_;
    FrameId frame_;
    LayerId layer_;
    CelPtr before_;
    CelPtr after_;
    bool first_ = true;
};

class AddFrameCommand : public QUndoCommand {
public:
    AddFrameCommand(AnimationDocument* doc, FrameId newId, int index);
    void redo() override;
    void undo() override;

private:
    AnimationDocument* doc_;
    FrameId newId_;
    int index_;
    FrameId previousCurrent_;
};

class DuplicateFrameCommand : public QUndoCommand {
public:
    // `copy` é a cópia (novo id) do quadro de origem, tirada no momento do comando: copia só
    // as referências das células, que são imutáveis.
    DuplicateFrameCommand(AnimationDocument* doc, FrameId sourceId, AnimationFrame copy);
    void redo() override;
    void undo() override;

private:
    AnimationDocument* doc_;
    FrameId sourceId_;
    AnimationFrame copy_;
};

class DeleteFrameCommand : public QUndoCommand {
public:
    DeleteFrameCommand(AnimationDocument* doc, FrameId frameId);
    void redo() override;
    void undo() override;

private:
    AnimationDocument* doc_;
    FrameId frameId_;
    int index_ = -1;
    std::optional<AnimationFrame> saved_;
};

class MoveFrameCommand : public QUndoCommand {
public:
    MoveFrameCommand(AnimationDocument* doc, int from, int to);
    void redo() override;
    void undo() override;

private:
    AnimationDocument* doc_;
    int from_;
    int to_;
};

class AddLayerCommand : public QUndoCommand {
public:
    AddLayerCommand(AnimationDocument* doc, Layer layer, int index);
    void redo() override;
    void undo() override;

private:
    AnimationDocument* doc_;
    Layer layer_;
    int index_;
    LayerId previousCurrent_;
};

// Remove a camada E suas células em todos os quadros; desfazer restaura tudo.
class DeleteLayerCommand : public QUndoCommand {
public:
    DeleteLayerCommand(AnimationDocument* doc, LayerId layerId);
    void redo() override;
    void undo() override;

private:
    AnimationDocument* doc_;
    LayerId layerId_;
    std::optional<AnimationDocument::RemovedLayer> saved_;
};

class MoveLayerCommand : public QUndoCommand {
public:
    MoveLayerCommand(AnimationDocument* doc, int from, int to);
    void redo() override;
    void undo() override;

private:
    AnimationDocument* doc_;
    int from_;
    int to_;
};

// Altera nome, visibilidade, opacidade ou bloqueio. Comandos consecutivos com o mesmo
// `mergeId` (> 0) viram UM passo do histórico (ex.: arrastar o controle de opacidade).
class UpdateLayerCommand : public QUndoCommand {
public:
    UpdateLayerCommand(AnimationDocument* doc, LayerId layerId, Layer before, Layer after, const QString& text,
                       int mergeId = 0);
    void redo() override;
    void undo() override;
    int id() const override { return mergeId_ > 0 ? mergeId_ : -1; }
    bool mergeWith(const QUndoCommand* other) override;

private:
    AnimationDocument* doc_;
    LayerId layerId_;
    Layer before_;
    Layer after_;
    int mergeId_;
    bool first_ = true;
};

// V.3 fase 7: troca a faixa de áudio (importar, substituir, remover, ajustar início/fim, quadro inicial e volume).
// `mergeId` > 0: ajustes consecutivos do mesmo controle (arrastar o volume ou uma borda) viram UM passo.
class SetAudioCommand : public QUndoCommand {
public:
    SetAudioCommand(AnimationDocument* doc, std::optional<AudioTrack> before, std::optional<AudioTrack> after, const QString& text,
                    int mergeId = 0);
    void redo() override;
    void undo() override;
    int id() const override { return mergeId_ > 0 ? mergeId_ : -1; }
    bool mergeWith(const QUndoCommand* other) override;

private:
    AnimationDocument* doc_;
    std::optional<AudioTrack> before_;
    std::optional<AudioTrack> after_;
    int mergeId_;
};

// Vários comandos como UM passo do histórico (ex.: importar um GIF numa camada nova = criar a camada + os quadros).
// Executa na ordem e desfaz na ordem inversa.
class SequenceCommand : public QUndoCommand {
public:
    explicit SequenceCommand(const QString& text) { setText(text); }
    void append(std::unique_ptr<QUndoCommand> part) { parts_.push_back(std::move(part)); }
    bool isEmpty() const { return parts_.empty(); }
    void redo() override;
    void undo() override;

private:
    std::vector<std::unique_ptr<QUndoCommand>> parts_;
};

} // namespace flippad
