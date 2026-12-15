#include <memory>

#include "history/UndoStack.h"

namespace flippad {

UndoStack::UndoStack(QObject* parent)
    : QObject(parent)
{
    stack_.setUndoLimit(500); // limite de memória do histórico (em comandos)
    connect(&stack_, &QUndoStack::canUndoChanged, this, &UndoStack::canUndoChanged);
    connect(&stack_, &QUndoStack::canRedoChanged, this, &UndoStack::canRedoChanged);
    connect(&stack_, &QUndoStack::undoTextChanged, this, &UndoStack::undoTextChanged);
    connect(&stack_, &QUndoStack::redoTextChanged, this, &UndoStack::redoTextChanged);
    connect(&stack_, &QUndoStack::cleanChanged, this, &UndoStack::cleanChanged);
}

void UndoStack::push(std::unique_ptr<QUndoCommand> command)
{
    stack_.push(command.release()); // a pilha assume a posse do comando
}

} // namespace flippad
