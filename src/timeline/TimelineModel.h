#pragma once
#include <QAbstractListModel>

#include "domain/AnimationDocument.h"

namespace flippad {

// Modelo da timeline para o QML. NÃO guarda cópia dos quadros: lê tudo do
// AnimationDocument e traduz os sinais dele em inserções/remoções/movimentos
// de linhas, de modo que a ListView atualiza só o que mudou.
class FrameSelection;

class TimelineModel : public QAbstractListModel {
    Q_OBJECT
public:
    enum Roles {
        FrameIdRole = Qt::UserRole + 1, // id estável do quadro
        RevisionRole,                   // sobe quando o desenho muda (refaz a miniatura)
        HoldRole,                       // exposição: quantos ticks de FPS o quadro fica na tela
        StartTickRole,                  // tick em que o quadro começa (soma das exposições anteriores)
        SelectedRole,                   // faz parte da seleção da timeline
        CellsRole,                      // uma entrada por camada, do TOPO para o fundo: {layer, content, held, empty}
    };                                  //   held = mesmo desenho do quadro anterior (continuação da exposição)

    explicit TimelineModel(AnimationDocument* document, QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    void setSelection(FrameSelection* selection); // pode ser nulo

    // Mapeamento tempo <-> quadro (ticks), usado pela régua, pelo playhead e pelo zoom temporal.
    int startTick(int frameIndex) const;   // frameIndex == frameCount() devolve o total
    int frameAtTick(int tick) const;       // limitado a [0, frameCount()-1]

private:
    void allRowsChanged(const QList<int>& roles);
    void rebuildTicks() const;

    AnimationDocument* doc_;
    FrameSelection* selection_ = nullptr;
    QMetaObject::Connection selectionConnection_;
    bool moving_ = false;
    mutable QList<int> ticks_; // ticks_[i] = início do quadro i; ticks_[n] = total. Vazio = recalcular.
};

} // namespace flippad
