#pragma once
#include <QBasicTimer>
#include <QElapsedTimer>
#include <QImage>
#include <QQuickItem>
#include <QRectF>
#include <QString>

#include "CraftSkins.h"
#include "app/AtelierItems.h"
#include "rendering/PaintDensity.h"
#include "stage/StageViewport.h"

namespace flippad::papercraft {

// UMA PEÇA FÍSICA na tela (papelão, cartolina, folhas ou madeira). O item é a FACE, exatamente do tamanho do layout; a
// parede da frente, a da direita e a sombra saem para fora dele (não contam no layout nem na área de toque). A pintura
// vem dos moldes (CraftSkins): mudar de tamanho ou apertar é copiar pedaços prontos; mover, levantar e esmaecer são
// transformações na GPU. Funciona também no renderizador por software do Qt Quick.
//
// Mudando de tamanho SEM PARAR (arrastar a divisa ou a alça de uma janela, o caderno deslizando), nem isso: a imagem pronta
// é mostrada em nove partes, com os cantos no lugar e o meio esticado, e a peça é remontada certinha quando assenta.
class CraftSurface : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(QString material READ material WRITE setMaterial NOTIFY styleChanged) // papelao, cartolina, folha, madeira
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY styleChanged)           // a face (inválida = a do material)
    Q_PROPERTY(QColor sideColor READ sideColor WRITE setSideColor NOTIFY styleChanged)
    Q_PROPERTY(QColor floorColor READ floorColor WRITE setFloorColor NOTIFY styleChanged) // bandeja: o fundo
    Q_PROPERTY(QColor accent READ accent WRITE setAccent NOTIFY styleChanged)        // fio colorido na borda (seleção)
    Q_PROPERTY(qreal accentWidth READ accentWidth WRITE setAccentWidth NOTIFY styleChanged)
    Q_PROPERTY(qreal thickness READ thickness WRITE setThickness NOTIFY styleChanged)
    Q_PROPERTY(qreal elevation READ elevation WRITE setElevation NOTIFY styleChanged)
    Q_PROPERTY(qreal radius READ radius WRITE setRadius NOTIFY styleChanged)
    Q_PROPERTY(qreal roughness READ roughness WRITE setRoughness NOTIFY styleChanged)
    Q_PROPERTY(qreal recess READ recess WRITE setRecess NOTIFY styleChanged)
    Q_PROPERTY(qreal rim READ rim WRITE setRim NOTIFY styleChanged)
    Q_PROPERTY(qreal shadow READ shadow WRITE setShadow NOTIFY styleChanged)
    Q_PROPERTY(int sheets READ sheets WRITE setSheets NOTIFY styleChanged)
    Q_PROPERTY(int variant READ variant WRITE setVariant NOTIFY styleChanged)
    Q_PROPERTY(bool shadowOnly READ shadowOnly WRITE setShadowOnly NOTIFY styleChanged) // só a sombra de uma peça erguida
    Q_PROPERTY(qreal press READ press WRITE setPress NOTIFY pressChanged) // 0..1: a face afunda ao longo da parede
    Q_PROPERTY(qreal sinkX READ sinkX NOTIFY pressChanged)                // quanto a face andou (o conteúdo acompanha)
    Q_PROPERTY(qreal sinkY READ sinkY NOTIFY pressChanged)
public:
    explicit CraftSurface(QQuickItem* parent = nullptr);

    QString material() const { return materialName_; }
    void setMaterial(const QString& m);
    QColor color() const { return style_.face; }
    void setColor(const QColor& c) { set(style_.face, c); }
    QColor sideColor() const { return style_.side; }
    void setSideColor(const QColor& c) { set(style_.side, c); }
    QColor floorColor() const { return style_.floor; }
    void setFloorColor(const QColor& c) { set(style_.floor, c); }
    QColor accent() const { return style_.accent; }
    void setAccent(const QColor& c) { set(style_.accent, c); }
    qreal accentWidth() const { return style_.accentWidth; }
    void setAccentWidth(qreal v) { set(style_.accentWidth, v); }
    qreal thickness() const { return style_.thickness; }
    void setThickness(qreal v) { set(style_.thickness, v); emit pressChanged(); }
    qreal elevation() const { return style_.elevation; }
    void setElevation(qreal v) { set(style_.elevation, v); }
    qreal radius() const { return style_.radius; }
    void setRadius(qreal v) { set(style_.radius, v); }
    qreal roughness() const { return style_.roughness; }
    void setRoughness(qreal v) { set(style_.roughness, v); }
    qreal recess() const { return style_.recess; }
    void setRecess(qreal v) { set(style_.recess, v); }
    qreal rim() const { return style_.rim; }
    void setRim(qreal v) { set(style_.rim, v); }
    qreal shadow() const { return style_.shadow; }
    void setShadow(qreal v) { set(style_.shadow, v); }
    int sheets() const { return style_.sheets; }
    void setSheets(int n) { set(style_.sheets, n); }
    int variant() const { return style_.variant; }
    void setVariant(int v) { set(style_.variant, v); }
    bool shadowOnly() const { return style_.shadowOnly; }
    void setShadowOnly(bool on) { set(style_.shadowOnly, on); }
    qreal press() const { return press_; }
    void setPress(qreal p);
    qreal sinkX() const { return pressOffset(style_, press_).x(); }
    qreal sinkY() const { return pressOffset(style_, press_).y(); }

    // A pintura pronta (px do aparelho) e onde ela fica em relação ao item: usada pela cena e pelos testes.
    QImage render(qreal scale, QRectF* area) const;

signals:
    void styleChanged();
    void pressChanged();

protected:
    QSGNode* updatePaintNode(QSGNode* old, UpdatePaintNodeData*) override;
    void geometryChange(const QRectF& now, const QRectF& before) override;
    void itemChange(ItemChange change, const ItemChangeData& data) override;
    void updatePolish() override;
    void timerEvent(QTimerEvent* event) override;
    // `mould`: o estilo ou o tamanho mudou (o molde também), e não só a posição da face
    void repaint(bool mould = true);
    // peças que podem ser muito maiores que a tela (a moldura com muito zoom): só esta parte é pintada (px do item);
    // nula = a peça inteira
    void setVisibleArea(const QRectF& area);
    QRectF visibleArea() const { return visible_; }

    SlabStyle style_;

private:
    template <class T> void set(T& member, const T& value)
    {
        if (member == value)
            return;
        member = value;
        repaint();
        emit styleChanged();
    }
    void set(double& member, double value)
    {
        if (qFuzzyCompare(member + 1, value + 1))
            return;
        member = value;
        repaint();
        emit styleChanged();
    }
    QString materialName_ = QStringLiteral("cartolina");
    double press_ = 0;
    QRectF visible_;
    bool dirty_ = true, newMould_ = true;
    bool stretching_ = false; // mudando de tamanho sem parar
    QElapsedTimer lastResize_;
    QBasicTimer settle_;
};

// A MOLDURA DO STAGE em volta do quadro, por cima do canvas: madeira clara com espessura, vão com paredes e a sombra delas
// caindo FORA do desenho (nenhum pixel do Stage é coberto nem escurecido). Segue a vista (zoom, posição e giro) do
// StageViewport que já existe; o canvas continua o mesmo.
class StageFrame : public CraftSurface {
    Q_OBJECT
    Q_PROPERTY(flippad::StageViewport* viewport READ viewport WRITE setViewport NOTIFY viewportChanged)
    Q_PROPERTY(qreal fitMargin READ fitMargin NOTIFY viewportChanged) // a folga do "ajustar": a menor em que a moldura cabe
public:
    explicit StageFrame(QQuickItem* parent = nullptr);
    StageViewport* viewport() const { return viewport_; }
    void setViewport(StageViewport* v);
    qreal fitMargin() const { return fitMargin_; }

protected:
    void itemChange(ItemChange change, const ItemChangeData& data) override;

signals:
    void viewportChanged();

private:
    // O vão da moldura fica maior que o Stage onde aparecem as paredes de dentro e a sombra delas (em cima e à esquerda):
    // a sombra termina antes do primeiro pixel do desenho.
    double gapLeft() const;
    double gapTop() const;
    void follow();
    void refit();
    QPointer<StageViewport> viewport_;
    qreal fitMargin_ = -1;
};

// A régua do TAMANHO do pincel: uma cunha de madeira, da ponta fina à grossa, com a parte já escolhida coberta de tinta.
// (Um item pintado, e não um Shape: recorta certo dentro das listas em qualquer renderizador e densidade.)
class CraftWedge : public DensePaintedItem {
    Q_OBJECT
    Q_PROPERTY(bool vertical MEMBER vertical_ NOTIFY changed)   // o valor cresce para cima
    Q_PROPERTY(qreal position MEMBER position_ NOTIFY changed)  // 0..1: até onde vai a tinta
    Q_PROPERTY(QColor ink MEMBER ink_ NOTIFY changed)
    Q_PROPERTY(QColor edge MEMBER edge_ NOTIFY changed)         // o fio em volta (laranja no ajuste fino)
    Q_PROPERTY(qreal thin MEMBER thin_ NOTIFY changed)
    Q_PROPERTY(qreal thick MEMBER thick_ NOTIFY changed)
public:
    explicit CraftWedge(QQuickItem* parent = nullptr);
    void paint(QPainter* painter) override;

signals:
    void changed();

private:
    bool vertical_ = false;
    qreal position_ = 0, thin_ = 2, thick_ = 18;
    QColor ink_ = Qt::black, edge_ = QColor(0xB0, 0x8B, 0x60);
};

// O cartão de papel da versão anterior (PaperCard) com o volume da PaperCraft e a mesma interface. As telas reaproveitadas
// (Teatro, exportação, bibliotecas...) usam este no lugar do antigo: a troca é feita nas cópias que a compilação monta
// (cmake/MergeQml.cmake), sem mexer nos arquivos do projeto atual.
class CraftCard : public PaperCard {
    Q_OBJECT
public:
    using PaperCard::PaperCard;
    void paint(QPainter* painter) override;

protected:
    QSGNode* updatePaintNode(QSGNode* old, UpdatePaintNodeData* data) override;
    void geometryChange(const QRectF& now, const QRectF& before) override;
    void itemChange(ItemChange change, const ItemChangeData& data) override;
    void updatePolish() override;

private:
    bool slab(SlabStyle* style, QRectF* face) const; // falso: fica a pintura antiga (transparências, xadrez)
    bool skipped_ = false;                           // pedida enquanto estava escondida: pinta ao aparecer
};

} // namespace flippad::papercraft
