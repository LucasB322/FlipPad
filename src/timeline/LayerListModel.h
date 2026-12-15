#pragma once
#include <QAbstractListModel>

#include "domain/AnimationDocument.h"

namespace flippad {

// Modelo das camadas para o QML. Linhas na MESMA ordem do documento (0 = fundo); a interface
// usa ListView.BottomToTop para mostrar o topo em cima. Não guarda cópia: lê do documento.
// `contentId` é o id do conteúdo da célula da camada no quadro ATUAL (0 = vazia): serve
// para atualizar a miniatura da camada quando o desenho ou o quadro mudam.
class LayerListModel : public QAbstractListModel {
    Q_OBJECT
public:
    enum Roles {
        LayerIdRole = Qt::UserRole + 1,
        NameRole,
        KindRole,
        VisibleRole,
        OpacityRole,
        LockedRole,
        ContentIdRole,
        BlendRole, // nome do modo de mesclagem ("normal", "multiply", ...)
        ContentRole, // Mega Update: "drawing", "image" ou "video"
        EffectsRole, // Mega Update, Parte 3: quantos efeitos ligados a camada tem ("fx" no painel e na timeline)
    };

    explicit LayerListModel(AnimationDocument* document, QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

private:
    void notifyContentChanged();

    AnimationDocument* doc_;
    bool moving_ = false;
};

} // namespace flippad
