#include "app/QmlTypes.h"

#include <QtQml>

#include "rendering/DrawingCanvasItem.h"
#include "rendering/FrameRenderer.h"
#include "rendering/ThumbnailItem.h"
#include "app/AppShell.h"
#include "app/SplashSceneItem.h"
#include "app/AtelierItems.h"
#include "app/CraftItems.h"
#include "app/BrushController.h"
#include "app/AudioController.h"
#include "app/AudioLibrary.h"
#include "app/MediaLayerController.h"
#include "app/ColorWheelItem.h"
#include "app/ImportController.h"
#include "app/TextController.h"
#include "app/WaveformItem.h"
#include "app/SelectionController.h"
#include "app/GesturePreferences.h"
#include "app/Keymap.h"
#include "app/SliderControl.h"
#include "app/TimelineController.h"
#include "stage/StageViewport.h"
#include "timeline/LayerListModel.h"
#include "timeline/TimelineModel.h"
#include "library/ProjectLibrary.h"

namespace flippad {

void registerQmlTypes()
{
    qmlRegisterType<DrawingCanvasItem>("FlipPad", 1, 0, "DrawingCanvasItem");
    qmlRegisterType<ThumbnailItem>("FlipPad", 1, 0, "ThumbnailItem");
    qmlRegisterType<ColorWheelItem>("FlipPad", 1, 0, "ColorWheel");
    qmlRegisterType<WaveformItem>("FlipPad", 1, 0, "Waveform");
    // V.3 redesign: ilustrações da marca, cartões de papel, texturas e o traço à mão dos ícones
    qmlRegisterType<ArtItem>("FlipPad", 1, 0, "ArtItem");
    qmlRegisterType<PaperCard>("FlipPad", 1, 0, "PaperCard");
    qmlRegisterType<PaperShadow>("FlipPad", 1, 0, "PaperShadow");
    qmlRegisterType<PaperNotebook>("FlipPad", 1, 0, "PaperNotebook");
    // papercraft 3D de verdade (protótipo de dez/2026): peças com parede, altura e sombra projetada
    qmlRegisterType<CraftSlab>("FlipPad", 1, 0, "CraftSlab");
    qmlRegisterType<CraftIcon>("FlipPad", 1, 0, "CraftIcon");
    qmlRegisterType<CraftSpiral>("FlipPad", 1, 0, "CraftSpiral");
    qmlRegisterType<CraftShadow>("FlipPad", 1, 0, "CraftShadow");
    qmlRegisterSingletonType<CraftMotion>("FlipPad", 1, 0, "Craft", [](QQmlEngine*, QJSEngine*) -> QObject* { return new CraftMotion; });
    qmlRegisterType<TextureItem>("FlipPad", 1, 0, "TextureItem");
    qmlRegisterType<SplashSceneItem>("FlipPad", 1, 0, "SplashScene");
    qmlRegisterUncreatableType<AppShell>("FlipPad", 1, 0, "AppShell", QStringLiteral("criado no main"));
    qmlRegisterUncreatableType<ProjectLibrary>("FlipPad", 1, 0, "ProjectLibrary", QStringLiteral("criado no main"));
    qmlRegisterSingletonType<Atelier>("FlipPad", 1, 0, "Atelier", [](QQmlEngine*, QJSEngine*) -> QObject* { return new Atelier; });
    qmlRegisterUncreatableType<ImportController>("FlipPad", 1, 0, "ImportController", QStringLiteral("criado no main"));
    qmlRegisterUncreatableType<TextController>("FlipPad", 1, 0, "TextController", QStringLiteral("criado no main"));
    qmlRegisterUncreatableType<AudioController>("FlipPad", 1, 0, "AudioController", QStringLiteral("criado no main"));
    qmlRegisterUncreatableType<AudioLibrary>("FlipPad", 1, 0, "AudioLibrary", QStringLiteral("criado no main"));
    qmlRegisterUncreatableType<MediaLayerController>("FlipPad", 1, 0, "MediaLayerController", QStringLiteral("criado no main"));
    qmlRegisterUncreatableType<AudioLanesModel>("FlipPad", 1, 0, "AudioLanesModel", QStringLiteral("do AudioController"));
    qmlRegisterUncreatableType<AudioClipsModel>("FlipPad", 1, 0, "AudioClipsModel", QStringLiteral("do AudioController"));
    qmlRegisterUncreatableType<SliderControl>("FlipPad", 1, 0, "SliderControl", QStringLiteral("criado pelos controladores"));
    qmlRegisterUncreatableType<TimelineController>("FlipPad", 1, 0, "TimelineController", QStringLiteral("criado no main"));
    qmlRegisterUncreatableType<BrushController>("FlipPad", 1, 0, "BrushController", QStringLiteral("criado no main"));
    qmlRegisterUncreatableType<SelectionController>("FlipPad", 1, 0, "SelectionController", QStringLiteral("criado no main"));
    qmlRegisterUncreatableType<GesturePreferences>("FlipPad", 1, 0, "GesturePreferences", QStringLiteral("criado no main"));
    qmlRegisterUncreatableType<Keymap>("FlipPad", 1, 0, "Keymap", QStringLiteral("criado no main"));
    qmlRegisterUncreatableType<StageViewport>("FlipPad", 1, 0, "StageViewport", QStringLiteral("criado pelo StageController"));
    qmlRegisterUncreatableType<FrameRenderer>("FlipPad", 1, 0, "FrameRenderer", QStringLiteral("criado pelo EditorController"));
    qmlRegisterUncreatableType<TimelineModel>("FlipPad", 1, 0, "TimelineModel", QStringLiteral("criado pelo EditorController"));
    qmlRegisterUncreatableType<LayerListModel>("FlipPad", 1, 0, "LayerListModel", QStringLiteral("criado pelo EditorController"));
}

} // namespace flippad
