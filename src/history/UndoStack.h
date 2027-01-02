#pragma once
#include <memory>

#include <QObject>
#include <QUndoCommand>
#include <QUndoStack>

#include "domain/Language.h"

namespace flippad {

// Pilha de desfazer/refazer baseada no padrão de comandos (QUndoStack, do
// QtGui). Esta classe é uma fachada pequena para manter o resto do código
// independente da implementação e expor só o que a aplicação precisa.
class UndoStack : public QObject {
    Q_OBJECT
public:
    explicit UndoStack(QObject* parent = nullptr);

    void push(std::unique_ptr<QUndoCommand> command); // executa o comando (redo) e o registra
    bool canUndo() const { return stack_.canUndo(); }
    bool canRedo() const { return stack_.canRedo(); }
    // Os comandos guardam o nome em português (later, em domain/Language.h); quem lê recebe no idioma de agora.
    QString undoText() const { return sayKept(stack_.undoText()); }
    QString redoText() const { return sayKept(stack_.redoText()); }
    int count() const { return stack_.count(); }
    int index() const { return stack_.index(); }
    int undoLimit() const { return stack_.undoLimit(); }
    void setUndoLimit(int limit) { stack_.setUndoLimit(limit); }
    void clear() { stack_.clear(); }
    // "Limpo" = o estado em que o projeto foi salvo/aberto pela última vez.
    void setClean() { stack_.setClean(); }
    bool isClean() const { return stack_.isClean(); }

public slots:
    void undo() { stack_.undo(); }
    void redo() { stack_.redo(); }

signals:
    void canUndoChanged(bool canUndo);
    void canRedoChanged(bool canRedo);
    void undoTextChanged(const QString& text);
    void redoTextChanged(const QString& text);
    void cleanChanged(bool clean);

private:
    QUndoStack stack_;
};

} // namespace flippad
