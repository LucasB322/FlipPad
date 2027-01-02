#pragma once
#include <QColor>
#include <QHash>
#include <QObject>
#include <QQuickPaintedItem>
#include <QString>

#include "brand/SvgArt.h"
#include "rendering/PaintDensity.h"

namespace flippad {

// Itens visuais do ATELIÊ (V.3 redesign). Tudo é desenhado em C++ (QPainter) a partir da marca em branding/, então a
// interface não carrega imagens pesadas e o QML só posiciona.

// Uma ilustração da marca (logo, ícone, ferramenta). source: nome em branding/ ("logo-horizontal.svg",
// "ferramentas/lapis.svg") ou um caminho completo. reveal < 1 desenha "à mão" (telas de abertura).
class ArtItem : public DensePaintedItem {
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
class PaperCard : public DensePaintedItem {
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
    // Papercraft 3D (dez/2026): o papel tem ESPESSURA — a borda lateral aparece embaixo da face, como papelão recortado —
    // e a face pode AFUNDAR nela (botão apertado). `highlight` acende a borda de cima (volume, luz vindo do alto).
    Q_PROPERTY(qreal thickness READ thickness WRITE setThickness NOTIFY styleChanged)   // px de espessura (0 = folha fina)
    Q_PROPERTY(qreal press READ press WRITE setPress NOTIFY styleChanged)               // 0..1: quanto a face afundou
    Q_PROPERTY(QColor sideColor READ sideColor WRITE setSideColor NOTIFY styleChanged)  // cor da espessura (inválida = a da face, mais escura)
    Q_PROPERTY(bool highlight READ highlight WRITE setHighlight NOTIFY styleChanged)
public:
    explicit PaperCard(QQuickItem* parent = nullptr);
    qreal thickness() const { return thickness_; }
    void setThickness(qreal t);
    qreal press() const { return press_; }
    void setPress(qreal p);
    QColor sideColor() const { return side_; }
    void setSideColor(const QColor& c);
    bool highlight() const { return highlight_; }
    void setHighlight(bool h);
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
    qreal thickness_ = 0.0;
    qreal press_ = 0.0;
    QColor side_;
    bool highlight_ = false;
};

// Sombra macia de uma peça de papel levantada da mesa (janelas, cartões erguidos). Pintada UMA vez por tamanho; quem
// usa move, escala e esmaece a sombra conforme a peça sobe ou assenta (na GPU, sem repintar).
class PaperShadow : public DensePaintedItem {
    Q_OBJECT
    Q_PROPERTY(qreal radius READ radius WRITE setRadius NOTIFY styleChanged)
    Q_PROPERTY(qreal spread READ spread WRITE setSpread NOTIFY styleChanged) // largura do esfumado, em px
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY styleChanged)
public:
    explicit PaperShadow(QQuickItem* parent = nullptr);
    qreal radius() const { return radius_; }
    void setRadius(qreal r);
    qreal spread() const { return spread_; }
    void setSpread(qreal s);
    QColor color() const { return color_; }
    void setColor(const QColor& c);
    void paint(QPainter* painter) override;
signals:
    void styleChanged();
private:
    qreal radius_ = 16.0;
    qreal spread_ = 18.0;
    QColor color_ = QColor(70, 40, 10, 120);
};

// Caderno de espiral (a timeline como nas imagens de referência, dez/2026): a folha creme com as folhas de baixo
// aparecendo, os furos e a espiral de arame (aço ou cobre) por cima da borda. Pintado uma vez por tamanho; o conteúdo
// fica dentro de `pageRect` (abaixo da espiral, a partir de `contentTop`).
class PaperNotebook : public DensePaintedItem {
    Q_OBJECT
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY styleChanged)
    Q_PROPERTY(QString metal READ metal WRITE setMetal NOTIFY styleChanged)       // "aco" (prata) ou "cobre"
    Q_PROPERTY(qreal ringPitch READ ringPitch WRITE setRingPitch NOTIFY styleChanged) // distância entre as argolas
    Q_PROPERTY(qreal ringRise READ ringRise WRITE setRingRise NOTIFY styleChanged)    // quanto o arame sobe acima da folha
    Q_PROPERTY(qreal radius READ radius WRITE setRadius NOTIFY styleChanged)
    Q_PROPERTY(int pages READ pages WRITE setPages NOTIFY styleChanged)               // folhas de baixo aparecendo (0..4)
    Q_PROPERTY(qreal contentTop READ contentTop NOTIFY styleChanged)                  // o conteúdo começa aqui
    Q_PROPERTY(qreal contentBottom READ contentBottom NOTIFY styleChanged)            // espaço reservado embaixo
public:
    explicit PaperNotebook(QQuickItem* parent = nullptr);
    QColor color() const { return color_; }
    void setColor(const QColor& c);
    QString metal() const { return metal_; }
    void setMetal(const QString& m);
    qreal ringPitch() const { return pitch_; }
    void setRingPitch(qreal p);
    qreal ringRise() const { return rise_; }
    void setRingRise(qreal r);
    qreal radius() const { return radius_; }
    void setRadius(qreal r);
    int pages() const { return pages_; }
    void setPages(int n);
    qreal contentTop() const { return rise_ + 16.0; }
    qreal contentBottom() const { return pages_ * 2.5 + 6.0; }
    QRectF pageRect() const;
    void paint(QPainter* painter) override;
signals:
    void styleChanged();
private:
    QColor color_ = QColor(0xF9, 0xF2, 0xE2);
    QString metal_ = QStringLiteral("aco");
    qreal pitch_ = 22.0;
    qreal rise_ = 12.0;
    qreal radius_ = 14.0;
    int pages_ = 2;
};

// Superfície com textura repetida: "papel" (tom em `color`) ou "madeira" (veios entre `color` e `color2`).
class TextureItem : public DensePaintedItem {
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
    // Muda junto com o idioma: uma ligação que pede um texto por função (iconLabel, categoryLabel...) lê este número para ser
    // refeita na troca. As que usam qsTr já são refeitas pelo próprio Qt.
    Q_PROPERTY(int language READ language NOTIFY languageChanged)
public:
    explicit Atelier(QObject* parent = nullptr);
    int language() const;
    Q_INVOKABLE QString number(double value, int decimals) const; // no formato do idioma: 0,5 / 0.5 (decimals < 0: só as casas que fizerem falta)
    // Caminho SVG do ícone com o tremor de mão (mesma chave = mesmo desenho). `pass` 0 = traço principal; 1 = a segunda
    // passada do lápis, mais leve e um pouco deslocada.
    Q_INVOKABLE QString sketch(const QString& key, const QString& path, int pass = 0);
    // Os ícones do ateliê pelo nome (tabela única em IconTable): contorno com o tremor (pass 0/1), o preenchido e o nome
    // falado. "" quando o ícone não tem aquela parte.
    Q_INVOKABLE QString icon(const QString& name, int pass = 0);
    Q_INVOKABLE QString iconFill(const QString& name);
    Q_INVOKABLE QString iconLabel(const QString& name) const;

signals:
    void languageChanged();

private:
    QHash<QString, QString> cache_;
};

} // namespace flippad
