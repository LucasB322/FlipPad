#pragma once
#include <memory>
#include <optional>

#include <QColor>
#include <QObject>
#include <QPointF>
#include <QStringList>
#include <QTimer>
#include <QVariantList>

#include <functional>

#include "domain/CelContent.h"

namespace flippad {

class AnimationDocument;
class EditorController;
class FontLibrary;
class StageController;

// Ferramenta TEXTO (V.3 fase 7). O texto é um elemento editável dentro do desenho do quadro (domain/TextElement):
//   - tocar no Stage com a ferramenta Texto cria um texto ali; tocar num texto existente o abre para editar;
//   - enquanto edita: digitar, fonte (do sistema ou importada), tamanho, cor, alinhamento, negrito/itálico (quando a
//     fonte tem), espaçamento entre letras e entre linhas, girar; arrastar dentro da caixa move;
//   - "neste quadro" (o texto pertence à camada atual neste quadro) ou "na camada" (uma cópia em cada quadro da camada,
//     ligadas: editar o conteúdo ou o estilo atualiza todas; a posição de cada uma é dela);
//   - nada muda no documento até Confirmar (ou trocar de ferramenta/quadro, que confirma): a prévia é exata (o mesmo
//     desenho do cache) e confirmar grava UM passo no histórico;
//   - "Converter em desenho" troca o texto por pixels (a aparência não muda) para pintar, filtrar ou apagar por cima.
// Não há linha do tempo própria do texto nem animação tipográfica por quadros-chave: é um elemento do flipbook.
class TextController : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool editing READ editing NOTIFY editingChanged)
    Q_PROPERTY(bool isNew READ isNew NOTIFY editingChanged)
    Q_PROPERTY(int copies READ copies NOTIFY editingChanged) // em quantos quadros o texto editado aparece
    Q_PROPERTY(QString content READ content WRITE setContent NOTIFY textChanged)
    Q_PROPERTY(QString family READ family WRITE setFamily NOTIFY textChanged)
    Q_PROPERTY(qreal size READ size WRITE setSize NOTIFY textChanged)
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY textChanged)
    Q_PROPERTY(QString align READ align WRITE setAlign NOTIFY textChanged) // left, center, right
    Q_PROPERTY(bool bold READ bold WRITE setBold NOTIFY textChanged)
    Q_PROPERTY(bool italic READ italic WRITE setItalic NOTIFY textChanged)
    Q_PROPERTY(bool boldAvailable READ boldAvailable NOTIFY textChanged)
    Q_PROPERTY(bool italicAvailable READ italicAvailable NOTIFY textChanged)
    Q_PROPERTY(qreal letterSpacing READ letterSpacing WRITE setLetterSpacing NOTIFY textChanged)
    Q_PROPERTY(qreal lineHeight READ lineHeight WRITE setLineHeight NOTIFY textChanged)
    Q_PROPERTY(qreal rotation READ rotation WRITE setRotation NOTIFY textChanged)
    Q_PROPERTY(QString scope READ scope WRITE setScope NOTIFY textChanged) // frame, layer
    Q_PROPERTY(QStringList families READ families NOTIFY fontsChanged)
    Q_PROPERTY(QString fontFilter READ fontFilter WRITE setFontFilter NOTIFY fontsChanged)
    Q_PROPERTY(QVariantList importedFonts READ importedFonts NOTIFY fontsChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
public:
    static constexpr double kMinUiSize = 6;
    static constexpr double kMaxUiSize = 400;

    TextController(EditorController* editor, StageController* stage, FontLibrary* fonts, QObject* parent = nullptr);
    ~TextController() override;

    bool editing() const { return editing_; }
    bool isNew() const { return editing_ && !original_; }
    int copies() const;
    QString content() const { return draft_.content; }
    void setContent(const QString& content);
    QString family() const { return draft_.family; }
    void setFamily(const QString& family);
    qreal size() const { return draft_.pixelSize; }
    void setSize(qreal size);
    QColor color() const { return draft_.color; }
    void setColor(const QColor& color);
    QString align() const { return textAlignName(draft_.align); }
    void setAlign(const QString& align);
    bool bold() const { return draft_.bold; }
    void setBold(bool bold);
    bool italic() const { return draft_.italic; }
    void setItalic(bool italic);
    bool boldAvailable() const;
    bool italicAvailable() const;
    qreal letterSpacing() const { return draft_.letterSpacing; }
    void setLetterSpacing(qreal spacing);
    qreal lineHeight() const { return draft_.lineHeight; }
    void setLineHeight(qreal factor);
    qreal rotation() const { return rotation_; }
    void setRotation(qreal degrees);
    QString scope() const { return scope_; }
    void setScope(const QString& scope);
    QStringList families() const;
    QString fontFilter() const { return fontFilter_; }
    void setFontFilter(const QString& filter);
    QVariantList importedFonts() const;
    QString status() const { return status_; }
    const TextElement& draft() const { return draft_; }

    // Coordenadas do quadro. Começar = novo texto com o canto superior esquerdo no ponto.
    Q_INVOKABLE bool beginAt(qreal x, qreal y);
    Q_INVOKABLE bool editAt(qreal x, qreal y);   // abre o texto do quadro atual sob o ponto (o de cima)
    Q_INVOKABLE void moveBy(qreal dx, qreal dy); // move a caixa (pixels do quadro)
    Q_INVOKABLE bool confirm();
    Q_INVOKABLE void cancel();
    Q_INVOKABLE bool remove();                   // apaga o texto (e as cópias ligadas)
    Q_INVOKABLE bool convertToDrawing();         // vira pixels (a aparência não muda)
    Q_INVOKABLE bool importFont(const QString& pathOrUrl);
    Q_INVOKABLE bool removeFont(const QString& family);
    Q_INVOKABLE void clearStatus() { setStatus(QString()); }
    void pointer(int phase, QPointF stagePoint, int modifiers);
    void flushPreview(); // testes: aplica já a prévia pendente

signals:
    void editingChanged();
    void textChanged();
    void fontsChanged();
    void statusChanged();

private:
    AnimationDocument* doc() const;
    void setStatus(const QString& text);
    void onSessionChanged();
    void onToolChanged();
    void changed();          // o rascunho mudou: remede, prévia, guia
    void rebuildTransform(); // pos/rotação/escala -> draft_.transform
    void loadTransform();    // draft_.transform -> pos/rotação/escala
    void updatePreview();
    void updateGuide();
    void end();
    std::optional<int> hitText(const QList<Stroke>& strokes, QPointF p) const;
    void embedFontIfAllowed(const QString& family);
    // grava: no quadro atual (ou em todas as cópias ligadas) com `edit` aplicado a cada célula; UM passo
    bool applyToCopies(const QString& text, const std::function<CelPtr(const CelPtr& cel, int index)>& edit);

    EditorController* editor_;
    StageController* stage_;
    FontLibrary* fonts_;
    QList<QMetaObject::Connection> sessionConnections_;
    QTimer previewTimer_;
    QString status_;
    QString fontFilter_;
    bool applying_ = false;

    bool editing_ = false;
    FrameId frame_ = kInvalidFrameId;
    LayerId layer_ = kInvalidLayerId;
    std::optional<Stroke> original_; // o texto sendo editado (nullopt = novo)
    int originalIndex_ = -1;         // posição dele na lista de traços da célula
    TextElement draft_;
    TextElement style_;              // último estilo usado (o próximo texto novo começa com ele)
    QString scope_ = QStringLiteral("frame");
    QPointF pos_;
    double rotation_ = 0;
    double scale_ = 1;
    bool mirrored_ = false;
    bool dragging_ = false;
    QPointF dragFrom_;
};

} // namespace flippad
