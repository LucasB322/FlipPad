#pragma once
#include <utility>
#include <QHash>

#include "domain/CelContent.h"
#include "domain/Ids.h"

namespace flippad {

// Um quadro: identificador estável + uma célula (conteúdo imutável compartilhado)
// por camada. Célula ausente = vazia (nada é alocado para camadas sem desenho).
// Os quadros DO DOCUMENTO só são acessíveis como const; as operações de escrita
// abaixo servem para montar quadros antes de inseri-los (comandos, leitura de arquivo).
class AnimationFrame {
public:
    AnimationFrame() = default;
    explicit AnimationFrame(FrameId id) : id_(id) {}

    FrameId id() const { return id_; }

    // Por quantos "ticks" de FPS o quadro permanece na tela. O protótipo usa 1 em
    // todos, mas a reprodução já respeita valores maiores (gancho para durações por quadro).
    int holdCount() const { return holdCount_; }
    void setHoldCount(int hold) { holdCount_ = qBound(1, hold, 1000); }

    // Sobe sempre que alguma célula muda (usado para invalidar miniaturas).
    quint64 revision() const { return revision_; }

    CelPtr cel(LayerId layer) const { return cels_.value(layer); }
    const QHash<LayerId, CelPtr>& cels() const { return cels_; }
    bool isEmpty() const { return cels_.isEmpty(); }

    void setCel(LayerId layer, CelPtr content)
    {
        if (content)
            cels_.insert(layer, std::move(content));
        else
            cels_.remove(layer);
        ++revision_;
    }

    CelPtr takeCel(LayerId layer)
    {
        CelPtr c = cels_.take(layer);
        if (c)
            ++revision_;
        return c;
    }

    // Cópia com novo id. Copia apenas as REFERÊNCIAS: o conteúdo é imutável e fica
    // compartilhado até alguém editar (aí a célula passa a apontar para um conteúdo novo).
    AnimationFrame duplicated(FrameId newId) const
    {
        AnimationFrame copy(*this);
        copy.id_ = newId;
        return copy;
    }

private:
    FrameId id_ = kInvalidFrameId;
    int holdCount_ = 1;
    quint64 revision_ = 0;
    QHash<LayerId, CelPtr> cels_;
};

} // namespace flippad
