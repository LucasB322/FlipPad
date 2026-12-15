#pragma once
#include <QColor>
#include <QHash>
#include <QObject>
#include <QQuickPaintedItem>
#include <QString>

#include "brand/SvgArt.h"

namespace flippad {

// Itens visuais do ATELIÊ (V.3 redesign). Tudo é desenhado em C++ (QPainter) a partir da marca em branding/, então a
// interface não carrega imagens pesadas e o QML só posiciona.

// Uma ilustração da marca (logo, ícone, ferramenta). source: nome em branding/ ("logo-horizontal.svg",
// "ferramentas/lapis.svg") ou um caminho completo. reveal < 1 desenha "à mão" (telas de abertura).
class ArtItem : public QQuickPaintedItem {
    Q_OBJECT
    Q_PROPERTY(QString source READ source WRITE setSource NOTIFY sourceChanged)
    Q_PROPERTY(qreal reveal READ reveal WRITE setReveal NOTIFY revealChanged)
    Q_PROPERTY(QString group READ group WRITE setGroup NOTIFY groupChanged)
    Q_PROPERTY(qreal aspectRatio READ aspectRatio NOTIFY sourceChanged) // largura / altura do desenho
    Q_PROPERTY(bool valid READ isValid NOTIFY sourceChanged)
public:
    explicit ArtItem(QQuickItem* parent = nullptr);
    QString source() const { return source_; }
    void setSource(const QString& source);
    qreal reveal() const { return reveal_; }
    void setReveal(qreal reveal);
    QString group() const { return group_; }
    void setGroup(const QString& group);
    qreal aspectRatio() const;
    bool isValid() const { return !art_.isNull(); }
    void paint(QPainter* painter) override;
    static QString resolve(const QString& source); // nome curto -> ":/branding/..."
signals:
    void sourceChanged();
    void revealChanged();
    void groupChanged();
private:
    QString source_;
    QString group_;
    qreal reveal_ = 1.0;
    brand::SvgArt art_;
};

// Cartão de papel com o contorno levemente irregular (recortado à mão), sombra curta e, opcionalmente, textura de papel.
// Fundo dos botões, painéis e cartões do Teatro.
class PaperCard : public QQuickPaintedItem {
    Q_OBJECT
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY styleChanged)
    Q_PROPERTY(QColor edgeColor READ edgeColor WRITE setEdgeColor NOTIFY styleChanged)
    Q_PROPERTY(qreal edgeWidth READ edgeWidth WRITE setEdgeWidth NOTIFY styleChanged)
    Q_PROPERTY(qreal radius READ radius WRITE setRadius NOTIFY styleChanged)
    Q_PROPERTY(qreal wobble READ wobble WRITE setWobble NOTIFY styleChanged)   // amplitude do tremor, em px
    Q_PROPERTY(qreal shadow READ shadow WRITE setShadow NOTIFY styleChanged)   // deslocamento da sombra, em px (0 = sem)
    Q_PROPERTY(bool textured READ textured WRITE setTextured NOTIFY styleChanged) // fibras de papel no preenchimento
    Q_PROPERTY(QString texture READ texture WRITE setTexture NOTIFY styleChanged) // "", "papel", "madeira" ou "xadrez"
    Q_PROPERTY(QColor color2 READ color2 WRITE setColor2 NOTIFY styleChanged)     // segundo tom da textura
    Q_PROPERTY(QString seedKey READ seedKey WRITE setSeedKey NOTIFY styleChanged) // cada cartão treme do seu jeito
public:
    explicit PaperCard(QQuickItem* parent = nullptr);
    QColor color() const { return color_; }
    void setColor(const QColor& c);
    QColor edgeColor() const { return edge_; }
    void setEdgeColor(const QColor& c);
    qreal edgeWidth() const { return edgeWidth_; }
    void setEdgeWidth(qreal w);
    qreal radius() const { return radius_; }
    void setRadius(qreal r);
    qreal wobble() const { return wobble_; }
    void setWobble(qreal w);
    qreal shadow() const { return shadow_; }
    void setShadow(qreal s);
    bool textured() const { return textured_; }
    void setTextured(bool t);
    QString seedKey() const { return seedKey_; }
    void setSeedKey(const QString& key);
    QString texture() const { return texture_; }
    void setTexture(const QString& t);
    QColor color2() const { return color2_; }
    void setColor2(const QColor& c);
    void paint(QPainter* painter) override;
signals:
    void styleChanged();
private:
    QString texture_;
    QColor color2_ = QColor(0xC2, 0x9E, 0x6C);
    QColor color_ = Qt::white;
    QColor edge_ = QColor(0x2A, 0x2F, 0x45);
    qreal edgeWidth_ = 2.0;
    qreal radius_ = 12.0;
    qreal wobble_ = 0.8;
    qreal shadow_ = 1.5;
    bool textured_ = false;
    QString seedKey_;
};

// Superfície com textura repetida: "papel" (tom em `color`) ou "madeira" (veios entre `color` e `color2`).
class TextureItem : public QQuickPaintedItem {
    Q_OBJECT
    Q_PROPERTY(QString kind READ kind WRITE setKind NOTIFY styleChanged)
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY styleChanged)
    Q_PROPERTY(QColor color2 READ color2 WRITE setColor2 NOTIFY styleChanged)
    Q_PROPERTY(qreal strength READ strength WRITE setStrength NOTIFY styleChanged)
public:
    explicit TextureItem(QQuickItem* parent = nullptr);
    QString kind() const { return kind_; }
    void setKind(const QString& k);
    QColor color() const { return color_; }
    void setColor(const QColor& c);
    QColor color2() const { return color2_; }
    void setColor2(const QColor& c);
    qreal strength() const { return strength_; }
    void setStrength(qreal s);
    void paint(QPainter* painter) override;
    // textura pronta (em cache): a mesma usada pelo canvas para a mesa e o papel do Backstage
    static QImage texture(const QString& kind, const QColor& color, const QColor& color2, qreal strength);
signals:
    void styleChanged();
private:
    QString kind_ = QStringLiteral("papel");
    QColor color_ = QColor(0xFB, 0xF6, 0xEA);
    QColor color2_ = QColor(0xC9, 0x9A, 0x63);
    qreal strength_ = 1.0;
};

// Serviços da marca para o QML (singleton "Atelier"): o traço "à mão" dos ícones, calculado uma vez por ícone.
class Atelier : public QObject {
    Q_OBJECT
public:
    explicit Atelier(QObject* parent = nullptr) : QObject(parent) {}
    // Caminho SVG do ícone com o tremor de mão (mesma chave = mesmo desenho). `pass` 0 = traço principal; 1 = a segunda
    // passada do lápis, mais leve e um pouco deslocada.
    Q_INVOKABLE QString sketch(const QString& key, const QString& path, int pass = 0);
    // Os ícones do ateliê pelo nome (tabela única em IconTable): contorno com o tremor (pass 0/1), o preenchido e o nome
    // falado. "" quando o ícone não tem aquela parte.
    Q_INVOKABLE QString icon(const QString& name, int pass = 0);
    Q_INVOKABLE QString iconFill(const QString& name);
    Q_INVOKABLE QString iconLabel(const QString& name) const;
private:
    QHash<QString, QString> cache_;
};

} // namespace flippad
