#pragma once
#include <memory>
#include <mutex>

#include <QColor>
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QVariantList>

#include "app/EditorController.h"
#include "app/SliderControl.h"
#include "brushes/BrushLibrary.h"
#include "brushes/ColorLibrary.h"

class QQuickItem;
class QQmlEngine;

namespace flippad {

class StageController;

// Fachada do QML para a PINTURA: ferramentas (pintar, apagar, misturar), biblioteca de pincéis, controles de tamanho e
// opacidade, ajustes do pincel, cores (disco, saturação/brilho, paletas, recentes, conta-gotas) e "soltar uma cor no
// desenho" (preenchimento). Não pinta nada: monta o BrushSettings e entrega ao DrawingEngine.
//
// Cada ferramenta guarda o SEU tamanho e opacidade (trocar de ferramenta troca os valores dos controles). A borracha usa
// o formato do pincel de pintura atual (vínculo ligado por padrão) ou um pincel próprio.
class BrushController : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString activeTool READ activeTool NOTIFY toolChanged) // "paint" | "erase" | "smudge"
    Q_PROPERTY(QString presetId READ presetId NOTIFY presetChanged)
    Q_PROPERTY(QString presetName READ presetName NOTIFY presetChanged)
    Q_PROPERTY(bool presetIsCustom READ presetIsCustom NOTIFY presetChanged)
    Q_PROPERTY(bool eraserLinked READ eraserLinked WRITE setEraserLinked NOTIFY toolChanged)
    Q_PROPERTY(flippad::SliderControl* sizeControl READ sizeControl CONSTANT)
    Q_PROPERTY(flippad::SliderControl* opacityControl READ opacityControl CONSTANT)
    Q_PROPERTY(flippad::SliderControl* strengthControl READ strengthControl CONSTANT)
    Q_PROPERTY(QVariantList paramControls READ paramControls NOTIFY presetChanged)
    Q_PROPERTY(QStringList categories READ categories NOTIFY libraryChanged)
    Q_PROPERTY(int revision READ revision NOTIFY libraryChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(QString exchangeFolder READ exchangeFolder CONSTANT)
    // cores
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY colorChanged)
    Q_PROPERTY(double hue READ hue NOTIFY colorChanged)
    Q_PROPERTY(double saturation READ saturation NOTIFY colorChanged)
    Q_PROPERTY(double brightness READ brightness NOTIFY colorChanged)
    Q_PROPERTY(QString hex READ hex NOTIFY colorChanged)
    Q_PROPERTY(QColor previousColor READ previousColor NOTIFY colorChanged)
    Q_PROPERTY(flippad::SliderControl* saturationControl READ saturationControl CONSTANT)
    Q_PROPERTY(flippad::SliderControl* brightnessControl READ brightnessControl CONSTANT)
    Q_PROPERTY(QVariantList recentColors READ recentColors NOTIFY colorsChanged)
    Q_PROPERTY(QVariantList palettes READ palettes NOTIFY colorsChanged)
    Q_PROPERTY(bool colorDragActive READ colorDragActive WRITE setColorDragActive NOTIFY colorDragChanged)
    Q_PROPERTY(QObject* canvas READ canvas WRITE setCanvas NOTIFY canvasChanged)
    // --- Mega Update, Parte 2: biblioteca nova (busca, coleções, descrição, prévia) e ajustes avançados --------------
    Q_PROPERTY(QString search READ search WRITE setSearch NOTIFY searchChanged)
    Q_PROPERTY(QStringList collections READ collections NOTIFY libraryChanged)
    Q_PROPERTY(QStringList presetCollections READ presetCollections NOTIFY libraryChanged)
    Q_PROPERTY(QString presetDescription READ presetDescription NOTIFY presetChanged)
    Q_PROPERTY(bool presetCanReset READ presetCanReset NOTIFY libraryChanged)
    Q_PROPERTY(bool presetIsDab READ presetIsDab NOTIFY presetChanged)
    // coleção Papercraft: o pincel atual desenha peças de um material (nome dele; "" = tinta)
    Q_PROPERTY(QString presetMaterial READ presetMaterial NOTIFY presetChanged)
    Q_PROPERTY(QVariantList toggles READ toggles NOTIFY libraryChanged)
    Q_PROPERTY(QString pressureCurve READ pressureCurve NOTIFY libraryChanged) // linear, suave, firme, s, propria
    Q_PROPERTY(QVariantList pressureCurves READ pressureCurves NOTIFY languageChanged)
    Q_PROPERTY(QString tip READ tip NOTIFY libraryChanged)
    Q_PROPERTY(QVariantList tipChoices READ tipChoices NOTIFY libraryChanged)
    Q_PROPERTY(QString animationMode READ animationMode NOTIFY libraryChanged)
    Q_PROPERTY(QVariantList animationModes READ animationModes NOTIFY languageChanged)
    Q_PROPERTY(QVariantList animationControls READ animationControls NOTIFY presetChanged)
    // balde (3 tipos): "region" = só a camada atual; "gaps" = fecha falhas nas linhas; "all" = enxerga todas as camadas
    Q_PROPERTY(QString fillMode READ fillMode WRITE setFillMode NOTIFY fillChanged)
    Q_PROPERTY(QVariantList fillModes READ fillModes NOTIFY languageChanged)
    Q_PROPERTY(flippad::SliderControl* fillToleranceControl READ fillToleranceControl CONSTANT)
    Q_PROPERTY(flippad::SliderControl* fillGapControl READ fillGapControl CONSTANT)
public:
    enum class Tool { Paint, Erase, Smudge };

    // `dataDir` vazio = pasta de dados do aplicativo (pincéis e cores do usuário). A troca (.flipbrush) fica em
    // Documentos/FlipPad/Pincéis, ou em `dataDir`/troca quando `dataDir` é dado (testes).
    BrushController(EditorController* editor, StageController* stage, const QString& dataDir = QString(), QObject* parent = nullptr);
    ~BrushController() override;

    // --- ferramentas ---------------------------------------------------------------------------------------------
    Tool tool() const { return tool_; }
    QString activeTool() const;
    Q_INVOKABLE void setActiveTool(const QString& tool);
    QString toolName() const; // nome usado pelo Stage: "pencil" | "eraser" | "smudge"
    bool eraserLinked() const { return eraserLinked_; }
    void setEraserLinked(bool linked);
    SliderControl* sizeControl() const { return size_.get(); }
    SliderControl* opacityControl() const { return opacity_.get(); }
    SliderControl* strengthControl() const { return strength_.get(); }

    // --- biblioteca -----------------------------------------------------------------------------------------------
    BrushLibrary& library() { return library_; }
    QString presetId() const;
    QString presetName() const;
    bool presetIsCustom() const;
    QVariantList paramControls() const;
    QStringList categories() const;
    int revision() const { return revision_; }
    Q_INVOKABLE QString categoryLabel(const QString& category) const; // o nome da aba no idioma ligado (as coleções da pessoa ficam como são)
    Q_INVOKABLE QVariantList presetsIn(const QString& category) const; // "Favoritos" = os favoritos
    Q_INVOKABLE void selectPreset(const QString& id);
    Q_INVOKABLE void toggleFavorite(const QString& id);
    Q_INVOKABLE QString saveAsNewPreset(const QString& name = QString());
    Q_INVOKABLE bool deletePreset(const QString& id);
    Q_INVOKABLE void restoreDefaults();
    QString exchangeFolder() const { return exchangeFolder_; }
    Q_INVOKABLE bool exportPresets(const QStringList& ids, const QString& fileName = QString());
    Q_INVOKABLE bool exportCurrent();
    Q_INVOKABLE bool exportFavorites();
    Q_INVOKABLE QStringList importableFiles() const;
    Q_INVOKABLE int importFile(const QString& path);
    QString status() const { return status_; }

    // --- cores ----------------------------------------------------------------------------------------------------
    QColor color() const { return color_; }
    void setColor(const QColor& color);
    QColor previousColor() const { return previousColor_; }
    double hue() const { return hue_; }
    double saturation() const { return saturation_; }
    double brightness() const { return value_; }
    QString hex() const;
    Q_INVOKABLE void setHsv(double hue, double saturation, double value);
    Q_INVOKABLE bool setHex(const QString& hex);
    SliderControl* saturationControl() const { return satControl_.get(); }
    SliderControl* brightnessControl() const { return valControl_.get(); }
    QVariantList recentColors() const;
    QVariantList palettes() const;
    ColorLibrary& colors() { return colors_; }
    Q_INVOKABLE void addColorToPalette(int palette);
    Q_INVOKABLE void removeColorFromPalette(int palette, int colorIndex);
    Q_INVOKABLE int createPalette(const QString& name = QString());
    Q_INVOKABLE void deletePalette(int palette);
    Q_INVOKABLE void startEyedropper();
    // Solta uma cor no desenho: se o ponto da cena (coordenadas da janela) cair no Stage/Backstage, preenche a região da
    // camada atual sob ele. O QML só passa a posição; a conversão para o quadro é do item de canvas.
    Q_INVOKABLE bool dropColor(QPointF scenePos, const QColor& color);
    bool colorDragActive() const { return colorDrag_; }
    void setColorDragActive(bool active);
    QObject* canvas() const;
    void setCanvas(QObject* canvas);

    // --- Mega Update, Parte 2 (BrushStudio.cpp) -------------------------------------------------------------------
    // Prévia do traço de cada pincel: image://brushpreview/<id>?f=<quadro>&r=<revisão> (o QML põe a revisão na URL)
    static void installImageProvider(QQmlEngine* engine, BrushController* controller);
    static QImage renderPreview(const BrushPreset& preset, QSize size, int frameIndex);
    QString search() const { return search_; }
    void setSearch(const QString& text);
    QStringList collections() const { return library_.collectionNames(); }
    QStringList presetCollections() const;
    QString presetDescription() const;
    bool presetCanReset() const;
    bool presetIsDab() const;
    QString presetMaterial() const;
    QVariantList toggles() const;
    QString pressureCurve() const;
    QVariantList pressureCurves() const;
    QString tip() const;
    QVariantList tipChoices() const;
    QString animationMode() const;
    StrokeAnimation currentAnimation() const; // a linha viva do pincel atual (para aplicar a desenhos prontos)
    QVariantList animationModes() const;
    QVariantList animationControls() const;
    Q_INVOKABLE QString duplicatePreset(const QString& id);
    Q_INVOKABLE bool resetPreset(const QString& id);
    Q_INVOKABLE bool renamePreset(const QString& id, const QString& name);
    Q_INVOKABLE QString createCollection(const QString& name);
    Q_INVOKABLE bool deleteCollection(const QString& name);
    Q_INVOKABLE bool toggleInCollection(const QString& collection);
    Q_INVOKABLE void setToggle(const QString& key, bool on);
    Q_INVOKABLE void setPressureCurve(const QString& id);
    Q_INVOKABLE void setTip(const QString& id);
    Q_INVOKABLE bool importTip(const QString& pathOrUrl);
    Q_INVOKABLE void setAnimationMode(const QString& mode);
    Q_INVOKABLE void reseedAnimation();
    QString fillMode() const { return fillMode_; }
    void setFillMode(const QString& mode);
    QVariantList fillModes() const;
    SliderControl* fillToleranceControl() const { return fillTolerance_.get(); }
    SliderControl* fillGapControl() const { return fillGap_.get(); }
    // Balde: preenche a região sob o ponto do quadro, com o tipo escolhido (usado pela ferramenta e pelo soltar cor).
    Q_INVOKABLE bool fillAtStage(QPointF stagePoint, const QColor& color);

signals:
    void languageChanged(); // os nomes das listas acima foram traduzidos de novo
    void toolChanged();
    void presetChanged();
    void libraryChanged();
    void colorChanged();
    void colorsChanged();
    void statusChanged();
    void colorDragChanged();
    void canvasChanged();
    void searchChanged();
    void fillChanged();

private:
    struct ToolState {
        QString presetId;
        double size = 6;
        double opacity = 1;
        double strength = 0.6;
    };
    ToolState& state(Tool t);
    const ToolState& state(Tool t) const;
    const BrushPreset* presetFor(Tool t) const;
    void loadToolIntoControls();
    void rebuildParamControls();
    void apply();
    void onEngineBrushChanged();
    void onSessionChanged();
    void onPicked(QPointF stagePoint, bool finished);
    void setStatus(const QString& text);
    void persistLibrary();
    void persistColors();
    void persistState();
    void loadState();
    // Mega Update, Parte 2
    void editCurrent(const std::function<void(BrushSettings&)>& change); // ajusta o pincel atual e guarda
    void rebuildAnimationControls();
    void rebuildMaterialControls(const BrushPreset& preset);
    void addParamControl(std::unique_ptr<SliderControl> control, double value, const QString& group,
                         const std::function<void(BrushSettings&, float&, double)>& write);
    void suggestColor(const BrushPreset& preset); // papelão começa pardo, papel começa branco...
    void warmMaterial();                          // a superfície fica pronta antes do primeiro traço
    void publishPreviews();
    void registerLibraryTips();

    EditorController* editor_;
    StageController* stage_;
    QString dataDir_, exchangeFolder_;
    BrushLibrary library_;
    ColorLibrary colors_;
    Tool tool_ = Tool::Paint;
    ToolState paint_, erase_, smudge_;
    bool eraserLinked_ = true;
    std::unique_ptr<SliderControl> size_, opacity_, strength_, satControl_, valControl_;
    std::vector<std::unique_ptr<SliderControl>> params_;
    std::vector<std::unique_ptr<SliderControl>> animParams_;
    std::unique_ptr<SliderControl> fillTolerance_, fillGap_;
    QString search_;
    QString fillMode_ = QStringLiteral("region");
public:
    struct PreviewStore { // lido pelo provedor de imagens (outra thread)
        std::mutex mutex;
        QHash<QString, BrushPreset> presets;
    };
private:
    std::shared_ptr<PreviewStore> previews_ = std::make_shared<PreviewStore>();
    QColor color_ = QColor(0x1b, 0x1b, 0x1b);
    QColor previousColor_ = QColor(0x1b, 0x1b, 0x1b);
    QColor suggested_, beforeSuggestion_; // a cor natural do material, e a tinta para onde voltar
    double hue_ = 0, saturation_ = 0, value_ = 0.1;
    int revision_ = 0;
    QString status_;
    bool applying_ = false;
    bool loadingControls_ = false;
    bool colorDrag_ = false;
    QString pickReturnTool_;
    QPointer<QQuickItem> canvas_;
    QList<QMetaObject::Connection> sessionConnections_;
};

} // namespace flippad
