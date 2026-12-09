#pragma once
#include <QColor>
#include <QList>
#include <QPointF>
#include <QRectF>
#include <QString>

namespace flippad {

struct ColorPalette {
    QString name;
    QList<QColor> colors;
    friend bool operator==(const ColorPalette&, const ColorPalette&) = default;
};

// Cores recentes e paletas personalizadas (preferências do usuário, não do projeto). Arquivo JSON próprio:
// {"format":"flippad-colors","version":1,"recent":["#rrggbbaa",...],"palettes":[{"name":..,"colors":[...]}]}.
class ColorLibrary {
public:
    static constexpr int kMaxRecent = 12;
    static constexpr int kMaxPalettes = 30;
    static constexpr int kMaxPaletteColors = 60;

    ColorLibrary(); // paleta "FlipPad" de fábrica e nenhuma recente
    static QList<ColorPalette> factoryPalettes();

    const QList<QColor>& recent() const { return recent_; }
    bool pushRecent(const QColor& color);        // a mais nova primeiro; sem repetidas
    const QList<ColorPalette>& palettes() const { return palettes_; }
    int addPalette(const QString& name);         // índice da nova (-1 se o limite foi atingido)
    bool removePalette(int index);
    bool renamePalette(int index, const QString& name);
    bool addColor(int palette, const QColor& color);
    bool removeColor(int palette, int colorIndex);

    QByteArray serialize() const;
    bool load(const QByteArray& data, QString* error);

private:
    QList<QColor> recent_;
    QList<ColorPalette> palettes_;
};

// Geometria do disco cromático: um ANEL de matiz e um QUADRADO de saturação (x) e brilho (y) dentro dele.
// Só matemática: o item de interface e os testes usam as mesmas contas.
namespace colorwheel {
struct Geometry {
    QPointF center;
    double outer = 0, inner = 0; // raios do anel
    QRectF square;
};
Geometry geometry(double size);
enum class Hit { None, Ring, Square };
Hit hitTest(const Geometry& g, QPointF p);
double hueAt(const Geometry& g, QPointF p);              // 0..1 (0 = vermelho, no topo, sentido horário)
QPointF saturationValueAt(const Geometry& g, QPointF p); // (s, v) em 0..1, presos ao quadrado
QPointF hueHandle(const Geometry& g, double hue);
QPointF saturationValueHandle(const Geometry& g, double saturation, double value);
} // namespace colorwheel

} // namespace flippad
