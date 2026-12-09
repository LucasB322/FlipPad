#pragma once
#include <QAbstractListModel>

#include "domain/AnimationDocument.h"

namespace flippad {

class FrameSelection;

// A timeline desenhada: UMA LINHA POR TICK de FPS (largura constante na tela, o que deixa a régua, o playhead e o zoom
// exatos). Um quadro com exposição 3 ocupa 3 ticks: o primeiro mostra o desenho de cada camada; os outros mostram a
// continuação da exposição. Lê tudo do documento; mudanças estruturais (quadros entram, saem, mudam de lugar ou de
// exposição) recarregam o modelo inteiro — são poucas centenas de linhas leves, e só os delegados visíveis existem.
class TickModel : public QAbstractListModel {
    Q_OBJECT
public:
    enum Roles {
        FrameIndexRole = Qt::UserRole + 1,
        FrameIdRole,
        TickInFrameRole, // 0 = começo do quadro; > 0 = continuação da exposição
        HoldRole,
        SelectedRole,
        CurrentRole,
        RevisionRole,
        CellsRole,       // como em TimelineModel: do topo para o fundo {layer, content, held, empty}
    };

    TickModel(AnimationDocument* document, FrameSelection* selection, QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

private:
    void rebuild();
    void framesChanged(int frameIndex, const QList<int>& roles); // linhas do quadro
    void allChanged(const QList<int>& roles);

    AnimationDocument* doc_;
    FrameSelection* selection_;
    QList<int> frameOfTick_; // tick -> índice do quadro
    QList<int> firstTick_;   // quadro -> primeiro tick
    int current_ = 0;
};

} // namespace flippad
