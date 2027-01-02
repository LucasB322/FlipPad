#pragma once
#include <QObject>
#include <QQuickPaintedItem>

namespace flippad {

// A interface pode ser mostrada AMPLIADA (PaperCraft: Acessibilidade > Tamanho da interface): a raiz das telas ganha uma escala, e
// textos e formas do Qt Quick continuam nítidos. Os itens PINTADOS não: a imagem deles tem o tamanho lógico e seria esticada.
// Este número é a escala da raiz; os itens abaixo pintam com essa quantidade a mais de pontos. Vale 1 enquanto ninguém amplia
// (a versão anterior nunca amplia), e então nada muda.
class PaintDensity : public QObject {
    Q_OBJECT
public:
    static PaintDensity* instance();
    static double scale() { return instance()->scale_; }
    void setScale(double scale);

signals:
    void changed();

private:
    double scale_ = 1.0;
};

// Um QQuickPaintedItem que acompanha a ampliação da interface.
class DensePaintedItem : public QQuickPaintedItem {
    Q_OBJECT
public:
    explicit DensePaintedItem(QQuickItem* parent = nullptr);

protected:
    void geometryChange(const QRectF& newGeometry, const QRectF& oldGeometry) override;

private:
    void fit();
};

} // namespace flippad
