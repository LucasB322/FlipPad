#pragma once
#include <memory>
#include <functional>
#include <vector>

#include <QObject>
#include <QPainterPath>
#include <QPointer>
#include <QTimer>
#include <QVariantList>

#include "app/SliderControl.h"
#include "domain/Layer.h"
#include "domain/Media.h"
#include "editing/CelEdit.h"
#include "editing/FloatingContent.h"
#include "editing/SelectionMask.h"
#include "editing/TransformState.h"

namespace flippad {

class AnimationDocument;
class EditorController;
class StageController;
class TimelineController;

// Fachada do QML para a V.3 fase 5: SELEÇÃO, TRANSFORMAÇÃO e FILTROS dentro de quadros e camadas.
//
// Seleção (ferramenta "select"): automática (cores parecidas, tolerância, contígua ou não), laço, retângulo e elipse;
// cada gesto substitui, adiciona (Shift) ou remove (Alt) da seleção. Inverter, selecionar tudo e limpar. A seleção é uma
// ÁREA do quadro (Stage + Backstage) e vale para qualquer quadro e camada; não entra no histórico (é estado de edição).
//
// Transformação (ferramenta "transform"): mover, escala uniforme/livre, rotação, espelhar, pivô, ajuste fino pelo teclado,
// alinhar ao Stage e encaixe opcional. Nada é gravado até confirmar: a pré-visualização substitui só a imagem da célula
// na vista (FrameRenderer::setPreviewOverride) e é refeita a partir do ORIGINAL a cada mudança. Confirmar grava UM passo
// no histórico para a camada atual, no quadro atual ou nos quadros selecionados na timeline (mesma seleção e mesma matriz).
// Fora da seleção e nas outras camadas nada muda. Quando a seleção pega todo o desenho e a transformação é uma semelhança,
// os traços são refeitos (vetorial, sem perder nitidez); nos outros casos, pixels prontos reamostrados uma única vez.
//
// Filtros: matiz/saturação/brilho, desfoque gaussiano, ruído, nitidez e desfoque de lente (este só quando o custo cabe no
// orçamento). Com seleção: destrutivo com pré-visualização, aplicado dentro da seleção. Sem seleção (alvo "camada"): entra
// na cadeia NÃO destrutiva de efeitos da camada (pré-visualizada como rascunho); a cadeia pode ser ligada/desligada,
// removida ou "aplicada definitivamente" (vira pixels prontos em todos os quadros da camada, num só passo).
class SelectionController : public QObject {
    Q_OBJECT
    // --- seleção ---
    Q_PROPERTY(QString mode READ mode WRITE setMode NOTIFY optionsChanged)            // auto, lasso, rect, ellipse
    Q_PROPERTY(QString op READ op WRITE setOp NOTIFY optionsChanged)                  // replace, add, subtract
    Q_PROPERTY(bool contiguous READ contiguous WRITE setContiguous NOTIFY optionsChanged)
    Q_PROPERTY(flippad::SliderControl* toleranceControl READ toleranceControl CONSTANT)
    Q_PROPERTY(bool hasSelection READ hasSelection NOTIFY selectionChanged)
    Q_PROPERTY(QString selectionLabel READ selectionLabel NOTIFY selectionChanged)
    // --- transformação ---
    Q_PROPERTY(bool transforming READ transforming NOTIFY transformChanged)
    Q_PROPERTY(bool placing READ placing NOTIFY transformChanged) // V.3 fase 7: colocando uma imagem importada
    Q_PROPERTY(QString transformLabel READ transformLabel NOTIFY transformChanged)
    Q_PROPERTY(bool uniform READ uniform WRITE setUniform NOTIFY optionsChanged)
    Q_PROPERTY(bool snap READ snap WRITE setSnap NOTIFY optionsChanged)
    Q_PROPERTY(bool allSelectedFrames READ allSelectedFrames WRITE setAllSelectedFrames NOTIFY optionsChanged)
    Q_PROPERTY(int scopeFrameCount READ scopeFrameCount NOTIFY scopeChanged)
    // --- filtros ---
    Q_PROPERTY(bool filtering READ filtering NOTIFY filterChanged)
    Q_PROPERTY(QString filterType READ filterType WRITE setFilterType NOTIFY filterChanged)
    Q_PROPERTY(QString filterTarget READ filterTarget WRITE setFilterTarget NOTIFY filterChanged) // selection, layer
    Q_PROPERTY(QVariantList filterControls READ filterControls NOTIFY filterChanged)
    Q_PROPERTY(bool monochrome READ monochrome WRITE setMonochrome NOTIFY filterChanged)
    Q_PROPERTY(bool filterAllowed READ filterAllowed NOTIFY filterChanged)
    Q_PROPERTY(QStringList filterTypes READ filterTypes CONSTANT)
    Q_PROPERTY(QStringList filterLabels READ filterLabels NOTIFY languageChanged)
    // Mega Update, Parte 2 (VFX): catálogo em grupos, editar um efeito da cadeia, chaves de animação e linha viva
    Q_PROPERTY(QStringList filterGroups READ filterGroups CONSTANT)
    Q_PROPERTY(QString filterGroup READ filterGroup WRITE setFilterGroup NOTIFY filterChanged)
    Q_PROPERTY(QStringList groupTypes READ groupTypes NOTIFY filterChanged)
    Q_PROPERTY(QStringList groupLabels READ groupLabels NOTIFY filterChanged)
    Q_PROPERTY(QString filterLabel READ filterLabel NOTIFY filterChanged)
    Q_PROPERTY(QString filterDescription READ filterDescription NOTIFY filterChanged)
    Q_PROPERTY(bool filterAnimated READ filterAnimated NOTIFY filterChanged)
    Q_PROPERTY(bool filterSeeded READ filterSeeded NOTIFY filterChanged)
    Q_PROPERTY(bool filterUsesColor READ filterUsesColor NOTIFY filterChanged)
    Q_PROPERTY(QString filterColor READ filterColor WRITE setFilterColor NOTIFY filterChanged)
    Q_PROPERTY(QStringList outlineColors READ outlineColors CONSTANT)
    Q_PROPERTY(int editingEffect READ editingEffect NOTIFY filterChanged) // -1 = efeito novo
    Q_PROPERTY(bool filterKeyable READ filterKeyable NOTIFY filterChanged)
    Q_PROPERTY(QVariantList filterKeys READ filterKeys NOTIFY filterChanged)
    Q_PROPERTY(bool keyHere READ keyHere NOTIFY filterChanged)
    Q_PROPERTY(QString keyEase READ keyEase WRITE setKeyEase NOTIFY filterChanged)
    Q_PROPERTY(QStringList keyEases READ keyEases CONSTANT)
    Q_PROPERTY(QStringList keyEaseLabels READ keyEaseLabels NOTIFY languageChanged)
    Q_PROPERTY(int currentFrameNumber READ currentFrameNumber NOTIFY filterChanged)
    // --- efeitos e máscara da camada atual ---
    Q_PROPERTY(QVariantList layerEffects READ layerEffects NOTIFY layerChanged)
    Q_PROPERTY(QString layerMask READ layerMask NOTIFY layerChanged)
    Q_PROPERTY(bool canMask READ canMask NOTIFY layerChanged)
    Q_PROPERTY(QStringList maskModes READ maskModes CONSTANT)
    Q_PROPERTY(QStringList maskLabels READ maskLabels NOTIFY languageChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
public:
    SelectionController(EditorController* editor, StageController* stage, QObject* parent = nullptr);
    ~SelectionController() override;
    void setTimeline(TimelineController* timeline); // escopo "quadros selecionados"

    // seleção
    QString mode() const { return mode_; }
    void setMode(const QString& mode);
    QString op() const { return op_; }
    void setOp(const QString& op);
    bool contiguous() const { return contiguous_; }
    void setContiguous(bool contiguous);
    SliderControl* toleranceControl() const { return tolerance_.get(); }
    bool hasSelection() const { return !mask_.isEmpty(); }
    QString selectionLabel() const;
    const SelectionMask& mask() const { return mask_; }
    Q_INVOKABLE void selectAll();
    Q_INVOKABLE void clear();
    Q_INVOKABLE void invert();
    // Gestos (o canvas manda pelo StageViewport; os testes podem chamar direto). Coordenadas do quadro.
    void pointer(int phase, QPointF stagePoint, int modifiers);
    void hover(QPointF stagePoint);

    // transformação
    bool transforming() const { return transforming_; }
    QString transformLabel() const;
    bool uniform() const { return uniform_; }
    void setUniform(bool uniform);
    bool snap() const { return snap_; }
    void setSnap(bool snap);
    bool allSelectedFrames() const { return allFrames_; }
    void setAllSelectedFrames(bool all);
    int scopeFrameCount() const { return int(scopeIndexes().size()); }
    const TransformState& transformState() const { return state_; }
    void setTransformState(const TransformState& state); // testes e entrada numérica
    Q_INVOKABLE bool beginTransform();  // da seleção; sem seleção, todo o desenho da camada no quadro
    // V.3 fase 7: coloca uma imagem importada com a MESMA caixa de transformação (mover, escala, girar, espelhar, alinhar).
    // `target` = onde ela começa (quadro). Destino: a camada atual neste quadro (por cima do desenho) ou uma camada NOVA
    // (`layerName`) neste quadro ou em todos (o mesmo conteúdo compartilhado: nenhuma cópia de pixels por quadro).
    // Confirmar grava UM passo ("Importar imagem"); cancelar não muda nada.
    bool beginPlacement(const QImage& image, const QRectF& target, bool newLayer, bool allFrames, const QString& layerName);
    // Mega Update: a imagem vira uma CAMADA DE IMAGEM (o arquivo original fica no projeto; nada vira pixel de desenho).
    // A mesma caixa; confirmar cria a camada a partir do quadro atual (um passo, "Importar imagem").
    bool beginMediaPlacement(const MediaAsset& asset, const QImage& decoded, const QRectF& target, const QString& layerName);
    // Camada de imagem/vídeo já existente: a caixa mexe na colocação (posição, escala, rotação, espelho), sem tocar no
    // arquivo; confirmar grava UM passo. beginTransform() chama isto quando a camada atual é de mídia.
    bool beginMediaTransform();
    bool placing() const { return transforming_ && placement_.active; }
    Q_INVOKABLE bool confirmTransform();
    Q_INVOKABLE void cancelTransform();
    Q_INVOKABLE void resetTransform();
    Q_INVOKABLE void flip(bool horizontal);
    Q_INVOKABLE void rotateBy(double degrees);
    Q_INVOKABLE void scaleBy(double factor); // uniforme, em torno do pivô (ajuste fino: + / -)
    Q_INVOKABLE void nudge(int dx, int dy);  // pixels do quadro (setas; Shift = 10)
    Q_INVOKABLE void align(const QString& where);

    // filtros
    bool filtering() const { return filtering_; }
    QString filterType() const { return effectTypeName(effect_.type); }
    void setFilterType(const QString& type);
    QString filterTarget() const { return target_; }
    void setFilterTarget(const QString& target);
    QVariantList filterControls() const;
    bool monochrome() const { return effect_.monochrome; }
    void setMonochrome(bool mono);
    bool filterAllowed() const { return filterAllowed_; }
    QStringList filterTypes() const;
    QStringList filterLabels() const;
    const LayerEffect& draftEffect() const { return effect_; }
    void setDraftEffect(const LayerEffect& effect); // testes
    Q_INVOKABLE bool beginFilter(const QString& type = QString());
    Q_INVOKABLE bool confirmFilter();
    Q_INVOKABLE void cancelFilter();
    Q_INVOKABLE void reseedNoise(); // "Variar": nova semente (ruído, grão, tremor, linha viva...)

    // Mega Update, Parte 2 (SelectionEffects.cpp)
    QStringList filterGroups() const;
    QString filterGroup() const;
    void setFilterGroup(const QString& group);
    QStringList groupTypes() const;
    QStringList groupLabels() const;
    QString filterLabel() const;
    QString filterDescription() const;
    bool filterAnimated() const;
    bool filterSeeded() const;
    bool filterUsesColor() const;
    QString filterColor() const;
    void setFilterColor(const QString& color);
    QStringList outlineColors() const;
    int editingEffect() const { return filtering_ ? editIndex_ : -1; }
    bool filterKeyable() const;
    QVariantList filterKeys() const;
    bool keyHere() const;
    QString keyEase() const;
    void setKeyEase(const QString& ease);
    QStringList keyEases() const;
    QStringList keyEaseLabels() const;
    int currentFrameNumber() const;
    Q_INVOKABLE bool editLayerEffect(int index);  // abre o efeito `index` da cadeia para ajustar e animar
    Q_INVOKABLE bool recordKey();                 // grava os valores atuais como chave neste quadro
    Q_INVOKABLE bool removeKey();                 // apaga a chave deste quadro
    Q_INVOKABLE void clearKeys();                 // tira a animação (fica o valor deste quadro)
    Q_INVOKABLE void goToKey(int frameIndex);
    // Linha viva em desenhos: aplica `animation` aos traços dentro da seleção (sem seleção: ao desenho inteiro) nos
    // quadros do escopo. Um passo no histórico. Devolve quantos traços mudaram.
    int applyLineAnimation(const StrokeAnimation& animation);
    Q_INVOKABLE int applyBrushLineAnimation(QObject* brushes); // a linha viva do pincel atual (BrushController)
    // Variação manual: cada quadro do escopo recebe o SEU desenho, já com a variação daquele quadro, parado e editável.
    Q_INVOKABLE int convertLineAnimation();

    // efeitos e máscara da camada atual
    QVariantList layerEffects() const;
    QString layerMask() const;
    bool canMask() const;
    QStringList maskModes() const;
    QStringList maskLabels() const;
    Q_INVOKABLE void setLayerEffectEnabled(int index, bool enabled);
    Q_INVOKABLE void removeLayerEffect(int index);
    Q_INVOKABLE bool bakeLayerEffects();
    Q_INVOKABLE void setLayerMask(const QString& mask);

    QString status() const { return status_; }
    Q_INVOKABLE void clearStatus() { setStatus(QString()); }
    static QString effectLabel(EffectType type);
    void flushPreview(); // aplica já a pré-visualização pendente (testes)

signals:
    void languageChanged(); // os textos das propriedades foram traduzidos de novo
    void optionsChanged();
    void selectionChanged();
    void transformChanged();
    void scopeChanged();
    void filterChanged();
    void layerChanged();
    void statusChanged();

private:
    AnimationDocument* doc() const;
    QRect workspace() const;
    QRectF stageRect() const;
    EditIds ids() const;
    void onSessionChanged();
    void onToolChanged();
    void selectionEdited();
    void refreshOverlay();
    void schedulePreview();
    void updatePreview();
    void setStatus(const QString& text);
    QList<int> scopeIndexes() const;
    // Aplica `edit` à camada `layer` nos quadros do escopo (cada desenho compartilhado uma vez) e grava UM passo.
    bool applyToFrames(const QString& text, LayerId layer, const QList<int>& indexes,
                       const std::function<CelEdit(const CelPtr&, const CelRaster&)>& edit, int* vector, int* pixels);
    void pushLayer(const Layer& after, const QString& text);
    SelectionMask::Op gestureOp(int modifiers) const;
    void endTransformSession();
    bool confirmPlacement(); // SelectionPlacement.cpp
    void endFilterSession();
    void rebuildFilterControls();
    void updateFilterAllowed();
    void refreshFilterControls(); // valores no quadro atual (chaves)
    void editDraftValue(const QString& key, double value);
    void onFilterFrameChanged();
    LayerEffect* keyedDraft(); // o rascunho, se o tipo aceita chaves

    EditorController* editor_;
    StageController* stage_;
    QPointer<TimelineController> timeline_;
    QList<QMetaObject::Connection> sessionConnections_;
    QTimer previewTimer_;
    QString status_;
    bool applying_ = false; // gravando no histórico: as mudanças do documento são nossas

    // seleção
    SelectionMask mask_{QRect()};
    QPainterPath outline_;
    QString mode_ = QStringLiteral("rect");
    QString op_ = QStringLiteral("replace");
    bool contiguous_ = true;
    std::unique_ptr<SliderControl> tolerance_;
    bool gesture_ = false;
    QPointF pressPoint_;
    QPainterPath lasso_;
    QPainterPath draft_;
    SelectionMask::Op gestureOp_ = SelectionMask::Op::Replace;

    // transformação
    bool transforming_ = false;
    bool wholeLayer_ = false;
    FrameId frame_ = kInvalidFrameId;
    LayerId layer_ = kInvalidLayerId;
    CelRaster raster_;
    SelectionMask transformMask_{QRect()};
    FloatingSelection floating_;
    TransformState state_;
    TransformState dragStart_;
    TransformHandle handle_ = TransformHandle::None;
    QPointF dragFrom_;
    bool uniform_ = true;
    bool snap_ = false;
    bool allFrames_ = false;
    struct Placement {
        bool active = false;
        bool newLayer = false;
        bool allFrames = false;
        QString name;
        QImage image;
        // Mega Update: camada de mídia (nova: `asset`; existente: `mediaLayer` e a colocação de antes)
        bool media = false;
        LayerId mediaLayer = kInvalidLayerId;
        MediaAsset asset;
        MediaPlacement base;
        QSize original; // tamanho da mídia no arquivo
        QSize decoded;  // tamanho da imagem decodificada inteira (a escala da colocação é relativa ao original)
    } placement_;
    bool confirmMediaPlacement();

    // filtros
    bool filtering_ = false;
    QString target_ = QStringLiteral("layer");
    LayerEffect effect_;
    std::vector<std::unique_ptr<SliderControl>> filterControls_;
    bool filterAllowed_ = true;
    int editIndex_ = -1;
    QString group_;
};

} // namespace flippad
