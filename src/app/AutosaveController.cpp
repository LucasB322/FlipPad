#include "app/AutosaveController.h"

#include <QCoreApplication>
#include <QGuiApplication>
#include <QEventLoop>

#include "app/EditorController.h"

namespace flippad {

AutosaveController::AutosaveController(EditorController* editor, QObject* parent)
    : QObject(parent)
    , editor_(editor)
{
    timer_.setSingleShot(true);
    connect(&timer_, &QTimer::timeout, this, &AutosaveController::onTimer);
    // qualquer mudança (histórico, configurações, troca de projeto) arma o temporizador; ele não é reiniciado a cada
    // traço, então quem desenha sem parar também é salvo a cada ~45 s
    connect(editor_, &EditorController::projectChanged, this, &AutosaveController::scheduleIfModified);
    connect(editor_, &EditorController::historyChanged, this, &AutosaveController::scheduleIfModified);
    if (auto* app = qobject_cast<QGuiApplication*>(QCoreApplication::instance())) {
        connect(app, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
            if (state != Qt::ApplicationActive) // segundo plano: o sistema pode encerrar o app sem avisar
                saveIfModified();
        });
    }
    connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit, this, &AutosaveController::saveIfModified);
    // trocar de projeto (Novo/Abrir) só depois de gravar o atual; se a gravação falhar, a troca não acontece
    editor_->setLeaveGuard([this] { return saveIfModified(); });
}

void AutosaveController::scheduleIfModified()
{
    if (editor_->isModified() && !timer_.isActive())
        timer_.start(delayMs_);
}

void AutosaveController::onTimer()
{
    if (!editor_->isModified())
        return;
    // não interrompe quem está desenhando, reproduzindo ou já gravando/abrindo: tenta de novo em 2 s
    if (editor_->engine()->isStroking() || editor_->playback()->isPlaying() || editor_->isBusy()) {
        timer_.start(2000);
        return;
    }
    saveIfModified();
}

bool AutosaveController::saveIfModified()
{
    timer_.stop();
    if (!editor_->isModified())
        return true;
    if (editor_->isBusy()) { // uma gravação/abertura em andamento termina antes
        QEventLoop loop;
        connect(editor_, &EditorController::busyChanged, &loop, &QEventLoop::quit);
        while (editor_->isBusy())
            loop.exec();
        if (!editor_->isModified())
            return true;
    }
    if (!editor_->saveProject())
        return false;
    lastSaved_ = editor_->projectPath();
    emit saved(lastSaved_);
    return true;
}

} // namespace flippad
