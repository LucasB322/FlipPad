#pragma once
#include <QColor>
#include <QObject>

namespace flippad::papercraft {

// A APARÊNCIA LEGÍVEL das peças (Configurações > Acessibilidade > Visão). As peças continuam sendo peças, com face, parede e
// altura; o que muda é o que atrapalha a leitura: `plain` tira a textura do papel, o recorte irregular e a sombra macia, e
// `outline` põe um contorno firme em volta da face. Com os dois desligados, nada muda na pintura.
class LegibleLook : public QObject {
    Q_OBJECT
public:
    static LegibleLook* instance();
    bool plain() const { return plain_; }
    double outline() const { return outline_; }        // px lógicos (0 = o acabamento de sempre)
    QColor outlineColor() const { return color_; }
    bool active() const { return plain_ || outline_ > 0; }
    void set(bool plain, double outline, const QColor& color);

signals:
    void changed();

private:
    bool plain_ = false;
    double outline_ = 0;
    QColor color_ = QColor(0x3A, 0x31, 0x28);
};

} // namespace flippad::papercraft
