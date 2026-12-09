#pragma once
#include <memory>

#include <QColor>
#include <QObject>
#include <QPointer>
#include <QVariantList>

#include "app/EditorController.h"
#include "app/SliderControl.h"
#include "brushes/BrushLibrary.h"
#include "brushes/ColorLibrary.h"

class QQuickItem;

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

signals:
    void toolChanged();
    void presetChanged();
    void libraryChanged();
    void colorChanged();
    void colorsChanged();
    void statusChanged();
    void colorDragChanged();
    void canvasChanged();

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
    QColor color_ = QColor(0x1b, 0x1b, 0x1b);
    QColor previousColor_ = QColor(0x1b, 0x1b, 0x1b);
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
