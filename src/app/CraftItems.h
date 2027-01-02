#pragma once
#include <QColor>
#include <QObject>
#include <QPainterPath>
#include <QQuickPaintedItem>
#include <QString>

#include "rendering/PaintDensity.h"

// PAPERCRAFT 3D DE VERDADE (protótipo de dez/2026: "uma interface com aparência de objetos reais de papercraft 3D").
//
// Uma só convenção de câmera e de luz para todas as peças, para o volume ser coerente:
//  - a câmera olha a mesa de CIMA e um pouco de FRENTE: de cada peça se vê a face e a PAREDE DA FRENTE (embaixo da face,
//    com altura = espessura x 0,85). Uma peça apertada desce: a parede encolhe e a face vai para baixo.
//  - a luz vem do ALTO À ESQUERDA: a face clareia em cima, a parede é mais escura que a face e a sombra cai para baixo e
//    para a direita — tão longe e tão macia quanto a peça está alta (a altura é a elevação + a espessura).
//  - cada material tem o seu corte: papelão ondulado (parede com as ondas e os dois forros, bordas amassadas, recorte
//    irregular), cartolina (lisa, colorida, borda limpa), folhas empilhadas (as bordas das folhas, uma a uma) e madeira
//    clara (veios; em moldura, cantos em meia-esquadria).
//  - "bandeja" (recess > 0): a face vira uma borda em volta de um fundo rebaixado; aparece a parede de dentro (a de cima
//    da abertura, que olha para a câmera) e a borda faz sombra no fundo. Fundo transparente = moldura (o Stage).
//
// Tudo é pintado uma vez por tamanho (e guardado em textura); os movimentos são transformações na GPU. Só apertar e
// levantar (press, elevation) repintam a peça — peças pequenas (botões, cartões).

namespace flippad {

class CraftSlab : public DensePaintedItem {
    Q_OBJECT
    Q_PROPERTY(QString material READ material WRITE setMaterial NOTIFY changed) // papelao, cartolina, folha, madeira
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY changed)           // a face (inválida = a do material)
    Q_PROPERTY(QColor sideColor READ sideColor WRITE setSideColor NOTIFY changed) // a parede (inválida = derivada)
    Q_PROPERTY(qreal thickness READ thickness WRITE setThickness NOTIFY changed) // px de espessura
    Q_PROPERTY(qreal elevation READ elevation WRITE setElevation NOTIFY changed) // px acima do que está embaixo
    Q_PROPERTY(qreal press READ press WRITE setPress NOTIFY changed)             // 0..1: a face afundou
    Q_PROPERTY(qreal radius READ radius WRITE setRadius NOTIFY changed)
    Q_PROPERTY(qreal roughness READ roughness WRITE setRoughness NOTIFY changed) // irregularidade do recorte (-1 = do material)
    Q_PROPERTY(qreal recess READ recess WRITE setRecess NOTIFY changed)          // > 0: bandeja, o fundo rebaixado (px)
    Q_PROPERTY(qreal rim READ rim WRITE setRim NOTIFY changed)                   // largura da borda da bandeja
    Q_PROPERTY(QColor floorColor READ floorColor WRITE setFloorColor NOTIFY changed) // fundo (transparente = moldura)
    Q_PROPERTY(int sheets READ sheets WRITE setSheets NOTIFY changed)            // folhas empilhadas (material folha)
    Q_PROPERTY(qreal shadowStrength READ shadowStrength WRITE setShadowStrength NOTIFY changed) // 0..1.5
    Q_PROPERTY(QString seedKey READ seedKey WRITE setSeedKey NOTIFY changed)
    // a decoração (parede e sombra) fica FORA da face: o QML põe a face exatamente no lugar do layout
    Q_PROPERTY(qreal padLeft READ padLeft NOTIFY changed)
    Q_PROPERTY(qreal padTop READ padTop NOTIFY changed)
    Q_PROPERTY(qreal padRight READ padRight NOTIFY changed)
    Q_PROPERTY(qreal padBottom READ padBottom NOTIFY changed)
    Q_PROPERTY(qreal sink READ sink NOTIFY changed)   // quanto a face desceu (apertada), px
    Q_PROPERTY(qreal sinkX READ sinkX NOTIFY changed) // e quanto andou para a direita (desce ao longo da parede)
public:
    explicit CraftSlab(QQuickItem* parent = nullptr);

    QString material() const { return material_; }
    void setMaterial(const QString& m);
    QColor color() const { return color_; }
    void setColor(const QColor& c);
    QColor sideColor() const { return side_; }
    void setSideColor(const QColor& c);
    qreal thickness() const { return thickness_; }
    void setThickness(qreal t);
    qreal elevation() const { return elevation_; }
    void setElevation(qreal e);
    qreal press() const { return press_; }
    void setPress(qreal p);
    qreal radius() const { return radius_; }
    void setRadius(qreal r);
    qreal roughness() const { return roughness_; }
    void setRoughness(qreal r);
    qreal recess() const { return recess_; }
    void setRecess(qreal r);
    qreal rim() const { return rim_; }
    void setRim(qreal r);
    QColor floorColor() const { return floor_; }
    void setFloorColor(const QColor& c);
    int sheets() const { return sheets_; }
    void setSheets(int n);
    qreal shadowStrength() const { return shadowStrength_; }
    void setShadowStrength(qreal s);
    QString seedKey() const { return seedKey_; }
    void setSeedKey(const QString& k);

    qreal padLeft() const;
    qreal padTop() const;
    qreal padRight() const;
    qreal padBottom() const;
    qreal sink() const;
    qreal sinkX() const;

    void paint(QPainter* painter) override;

signals:
    void changed();

private:
    void touch();
    qreal wallAtRest() const;
    qreal height3d() const; // altura da face acima do que está embaixo (elevação + espessura, menos o aperto)
    QString material_ = QStringLiteral("cartolina");
    QColor color_, side_, floor_;
    qreal thickness_ = 4, elevation_ = 0, press_ = 0, radius_ = 10, roughness_ = -1, recess_ = 0, rim_ = 12;
    qreal shadowStrength_ = 1.0;
    int sheets_ = 4;
    QString seedKey_;
};

// Um ícone RECORTADO em papel e colado: a forma tem espessura (a lateral aparece embaixo), luz na borda de cima e sombra
// de contato. Os ícones de linha viram tiras de papel (o traço com largura), os cheios viram recortes cheios.
class CraftIcon : public DensePaintedItem {
    Q_OBJECT
    Q_PROPERTY(QString name READ name WRITE setName NOTIFY changed)
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY changed)
    Q_PROPERTY(qreal depth READ depth WRITE setDepth NOTIFY changed) // espessura do papel do ícone, px
    Q_PROPERTY(qreal size READ size WRITE setSize NOTIFY changed)    // lado do ícone (a grade de 24 escalada)
public:
    explicit CraftIcon(QQuickItem* parent = nullptr);
    QString name() const { return name_; }
    void setName(const QString& n);
    QColor color() const { return color_; }
    void setColor(const QColor& c);
    qreal depth() const { return depth_; }
    void setDepth(qreal d);
    qreal size() const { return size_; }
    void setSize(qreal s);
    void paint(QPainter* painter) override;
signals:
    void changed();
private:
    QString name_;
    QColor color_ = QColor(0x2E, 0x52, 0x83);
    qreal depth_ = 1.4, size_ = 24;
};

// A espiral de arame do caderno e os furos na folha: cada anel é um arame redondo (sombreado, com brilho), que sai do
// furo, passa por cima da borda da folha e faz sombra nela. O item cobre a faixa de cima do caderno.
class CraftSpiral : public DensePaintedItem {
    Q_OBJECT
    Q_PROPERTY(qreal pitch READ pitch WRITE setPitch NOTIFY changed)           // distância entre anéis
    Q_PROPERTY(qreal holeY READ holeY WRITE setHoleY NOTIFY changed)           // altura dos furos (px do topo do item)
    Q_PROPERTY(qreal edgeY READ edgeY WRITE setEdgeY NOTIFY changed)           // a borda de cima da folha
    Q_PROPERTY(qreal wire READ wire WRITE setWire NOTIFY changed)              // espessura do arame
    Q_PROPERTY(QString metal READ metal WRITE setMetal NOTIFY changed)         // aco, cobre
    Q_PROPERTY(QColor holeColor READ holeColor WRITE setHoleColor NOTIFY changed) // o que se vê pelo furo
public:
    explicit CraftSpiral(QQuickItem* parent = nullptr);
    qreal pitch() const { return pitch_; }
    void setPitch(qreal p);
    qreal holeY() const { return holeY_; }
    void setHoleY(qreal y);
    qreal edgeY() const { return edgeY_; }
    void setEdgeY(qreal y);
    qreal wire() const { return wire_; }
    void setWire(qreal w);
    QString metal() const { return metal_; }
    void setMetal(const QString& m);
    QColor holeColor() const { return hole_; }
    void setHoleColor(const QColor& c);
    void paint(QPainter* painter) override;
signals:
    void changed();
private:
    qreal pitch_ = 26, holeY_ = 30, edgeY_ = 20, wire_ = 3.6;
    QString metal_ = QStringLiteral("aco");
    QColor hole_ = QColor(0x6B, 0x4E, 0x2C);
};

// A sombra macia de uma peça LEVANTADA, separada dela: o QML move, aumenta e apaga a sombra na GPU enquanto a peça
// sobe (as peças grandes não repintam a cada quadro). O item é a área da sombra; o retângulo fica `blur` px para dentro.
class CraftShadow : public DensePaintedItem {
    Q_OBJECT
    Q_PROPERTY(qreal radius READ radius WRITE setRadius NOTIFY changed)
    Q_PROPERTY(qreal blur READ blur WRITE setBlur NOTIFY changed)
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY changed)
public:
    explicit CraftShadow(QQuickItem* parent = nullptr);
    qreal radius() const { return radius_; }
    void setRadius(qreal r);
    qreal blur() const { return blur_; }
    void setBlur(qreal b);
    QColor color() const { return color_; }
    void setColor(const QColor& c);
    void paint(QPainter* painter) override;
signals:
    void changed();
private:
    qreal radius_ = 12, blur_ = 14;
    QColor color_ = QColor(58, 34, 10, 120);
};

// Curvas de movimento para o QML (o QML não ganha funções: a catraca da arquitetura). O protótipo usa o mesmo relógio
// para a demonstração gravada (quadro a quadro, determinística) e para o uso ao vivo.
class CraftMotion : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;
    Q_INVOKABLE qreal ramp(qreal t, qreal a, qreal b) const;                   // 0 antes de a, 1 depois de b (suave)
    Q_INVOKABLE qreal pulse(qreal t, qreal a, qreal b, qreal c, qreal d) const; // sobe de a a b, fica, desce de c a d
    Q_INVOKABLE qreal back(qreal t, qreal a, qreal b) const;                   // como ramp, passando um pouco (mola)
    Q_INVOKABLE qreal bump(qreal t, qreal a, qreal b) const;                   // seno: 0 -> 1 -> 0 entre a e b
};

// Recorte irregular (papelão cortado a estilete, cartolina na tesoura): o retângulo arredondado com o contorno
// deslocado ao longo da normal por um ruído suave + miúdo. Determinístico pela semente.
QPainterPath craftCutOutline(const QRectF& rect, double radius, double amplitude, quint32 seed);

} // namespace flippad
