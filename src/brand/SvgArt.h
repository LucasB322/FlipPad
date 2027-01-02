#pragma once
#include <QColor>
#include <QPainterPath>
#include <QRectF>
#include <QString>
#include <QStringList>
#include <QTransform>
#include <QVector>

#include <functional>

class QPainter;

namespace flippad::brand {

// Um elemento desenhável de uma ilustração da marca: caminho + estilo (já com as transformações aplicadas).
struct ArtElement {
    QString id;
    QString group;                    // atributo class: grupos que as animações desenham separadamente
    QPainterPath path;                // em unidades do viewBox
    QVector<QPainterPath> subpaths;   // o mesmo caminho em pedaços (o "desenhar a lápis" percorre um de cada vez)
    QColor fill = Qt::transparent;
    QColor stroke = Qt::transparent;
    double strokeWidth = 1.0;
    Qt::PenCapStyle cap = Qt::FlatCap;
    Qt::PenJoinStyle join = Qt::MiterJoin;
    double length = 0.0;              // comprimento do contorno (soma dos pedaços)
    bool hasFill() const { return fill.alpha() > 0; }
    bool hasStroke() const { return stroke.alpha() > 0 && strokeWidth > 0; }
};

// Ilustrações da marca (logo, ícone, ferramentas) a partir de arquivos SVG — a FONTE ÚNICA da identidade visual, em
// branding/. O mesmo código desenha a logo na interface, nas telas de abertura e nos ícones gerados para Windows, Linux,
// Android e iOS, então não há como as versões divergirem.
//
// Lê o subconjunto que um editor vetorial produz quando os objetos viram caminhos: <svg viewBox>, <g>, <path>, <rect>,
// <circle>, <ellipse>, <line>, <polyline>, <polygon>; fill/stroke/stroke-width/stroke-linecap/stroke-linejoin/opacity/
// fill-opacity/stroke-opacity como atributos ou em style="..."; transform (matrix, translate, scale, rotate, skewX/Y);
// herança de estilo pelos grupos. Texto, gradientes, filtros e imagens são ignorados com um aviso (converta em caminhos).
class SvgArt {
public:
    SvgArt() = default;
    static SvgArt parse(const QByteArray& svg, QString* error = nullptr);
    // Lê de arquivo ou recurso (":/branding/...") e guarda em cache: as ilustrações são pequenas e imutáveis.
    static SvgArt load(const QString& path, QString* error = nullptr);

    bool isNull() const { return elements_.isEmpty(); }
    QRectF viewBox() const { return viewBox_; }
    const QVector<ArtElement>& elements() const { return elements_; }
    const QStringList& warnings() const { return warnings_; }
    QRectF boundsOf(const QString& group) const; // caixa (viewBox) dos elementos de um grupo; vazio se não existe

    // Transformação que encaixa o viewBox em `target` mantendo a proporção (centralizado).
    QTransform fitTransform(const QRectF& target) const;
    // Desenha a ilustração em `target`. reveal < 1 desenha "à mão", na ordem do arquivo: cada elemento ocupa uma fatia do
    // tempo proporcional ao comprimento do contorno; o traço avança como um lápis e o preenchimento surge no fim da fatia.
    // `group` vazio = todos os elementos; senão só os desse grupo (atributo class).
    void paint(QPainter& painter, const QRectF& target, double reveal = 1.0, const QString& group = {}) const;
    // Igual, mas com uma transformação pronta (do viewBox para o pintor).
    void paintWith(QPainter& painter, const QTransform& transform, double reveal = 1.0, const QString& group = {}) const;
    // Só os elementos aceitos por `include` (o "desenhar à mão" percorre apenas esses, na ordem do arquivo).
    void paintFiltered(QPainter& painter, const QTransform& transform, double reveal,
                       const std::function<bool(const ArtElement&)>& include) const;
    // Desenha com `opacity` multiplicando a tinta de todos os elementos aceitos (aparecer/sumir).
    void paintFaded(QPainter& painter, const QTransform& transform, double opacity,
                    const std::function<bool(const ArtElement&)>& include = {}) const;

    static QPainterPath parsePathData(const QString& d, bool* ok = nullptr);
    static QColor parseColor(const QString& text, bool* ok = nullptr);
    static QTransform parseTransform(const QString& text, bool* ok = nullptr);

private:
    QRectF viewBox_;
    QVector<ArtElement> elements_;
    QStringList warnings_;
};

// Versão "desenhada à mão" de um caminho SVG: os contornos ganham uma leve oscilação (determinística pela semente) e
// viram curvas suaves. Pontos isolados (traços de comprimento ~0, usados como bolinhas) ficam como estão.
// amplitude e passo nas unidades do caminho (os ícones usam uma grade de 24).
QString sketchPathData(const QString& d, quint32 seed, double amplitude = 0.35, double step = 2.0);

} // namespace flippad::brand
