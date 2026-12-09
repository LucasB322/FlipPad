#pragma once
#include <QList>
#include <QObject>
#include <QSet>

#include "domain/AnimationDocument.h"

namespace flippad {

// Seleção de quadros da timeline (por id: continua certa quando os quadros mudam de lugar). Nunca fica vazia enquanto
// houver documento: sem nada escolhido, a seleção é o quadro atual. Os gestos (clique, Shift, Ctrl, arrastar sobre a
// sequência, intervalo, tudo) viram as operações abaixo; a interface só as chama.
class FrameSelection : public QObject {
    Q_OBJECT
public:
    explicit FrameSelection(AnimationDocument* document, QObject* parent = nullptr);

    bool contains(FrameId id) const { return ids_.contains(id); }
    int count() const { return int(ids_.size()); }
    // Índices selecionados em ordem crescente (os que ainda existem).
    QList<int> indexes() const;
    // Intervalos contínuos [primeiro, último] da seleção, em ordem.
    QList<QPair<int, int>> runs() const;
    FrameId anchor() const { return anchor_; }

    void selectOnly(int index);                // clique simples (também vira a âncora)
    void toggle(int index);                    // Ctrl + clique
    void extendTo(int index);                  // Shift + clique / arrastar: da âncora até `index`
    void selectRange(int first, int last);     // intervalo explícito (inclusive, em qualquer ordem)
    void selectAll();
    void setIds(const QList<FrameId>& ids, FrameId anchor); // usado depois de operações em lote
    // O quadro atual mudou por fora (reprodução, botões ◀ ▶): se não estava selecionado, a seleção passa a ser ele.
    void followCurrent();

signals:
    void changed();

private:
    void set(QSet<FrameId> ids, FrameId anchor);
    void prune(quint64 removed);

    AnimationDocument* doc_;
    QSet<FrameId> ids_;
    FrameId anchor_ = kInvalidFrameId;
};

} // namespace flippad
