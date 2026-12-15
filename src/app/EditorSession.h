#pragma once
#include <utility>
#include <memory>

#include <QByteArray>
#include <QObject>
#include <QThread>

#include "animation/PlaybackController.h"
#include "domain/AnimationDocument.h"
#include "drawing/DrawingEngine.h"
#include "history/UndoStack.h"
#include "rendering/FrameRenderer.h"
#include "timeline/LayerListModel.h"
#include "timeline/TimelineModel.h"

namespace flippad {

// Tudo o que pertence a UM documento aberto: o documento e as peças ligadas a ele. Abrir ou
// criar um projeto cria uma sessão nova e descarta a anterior (as peças nunca apontam para um
// documento que mudou de dono). A ordem de declaração garante a destruição na ordem certa.
class EditorSession : public QObject {
    Q_OBJECT
public:
    explicit EditorSession(std::unique_ptr<AnimationDocument> document, QObject* parent = nullptr)
        : QObject(parent)
        , document_(std::move(document))
        , engine_(std::make_unique<DrawingEngine>(document_.get()))
        , renderer_(std::make_unique<FrameRenderer>(engine_.get()))
        , undo_(std::make_unique<UndoStack>())
        , timeline_(std::make_unique<TimelineModel>(document_.get()))
        , layers_(std::make_unique<LayerListModel>(document_.get()))
        , playback_(std::make_unique<PlaybackController>(document_.get()))
    {
        renderer_->setPrefetchEnabled(prefetchDefault()); // pré-carrega os próximos quadros em segundo plano
    }

    AnimationDocument* document() const { return document_.get(); }
    DrawingEngine* engine() const { return engine_.get(); }
    FrameRenderer* renderer() const { return renderer_.get(); }
    UndoStack* undo() const { return undo_.get(); }
    TimelineModel* timeline() const { return timeline_.get(); }
    LayerListModel* layers() const { return layers_.get(); }
    PlaybackController* playback() const { return playback_.get(); }

private:
    // Com 1 núcleo a thread de fundo só disputa a CPU com a interface (e renderiza quadros que o relógio pode pular):
    // medido, piora a reprodução. Por padrão liga a partir de 2 núcleos; FLIPPAD_PREFETCH=0/1 força.
    static bool prefetchDefault()
    {
        const QByteArray env = qgetenv("FLIPPAD_PREFETCH");
        if (env == "0")
            return false;
        if (env == "1")
            return true;
        return QThread::idealThreadCount() >= 2;
    }

    std::unique_ptr<AnimationDocument> document_;
    std::unique_ptr<DrawingEngine> engine_;
    std::unique_ptr<FrameRenderer> renderer_;
    std::unique_ptr<UndoStack> undo_;
    std::unique_ptr<TimelineModel> timeline_;
    std::unique_ptr<LayerListModel> layers_;
    std::unique_ptr<PlaybackController> playback_;
};

} // namespace flippad
