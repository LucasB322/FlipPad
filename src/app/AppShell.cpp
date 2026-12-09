#include "app/AppShell.h"

#include <QFileInfo>
#include <QLoggingCategory>
#include <QPainter>

#include <algorithm>

#include "app/EditorController.h"
#include "app/UiPreferences.h"
#include "brand/SplashScenes.h"
#include "library/ProjectLibrary.h"

namespace flippad {

// QT_LOGGING_RULES="flippad.shell.info=true" mostra as trocas de tela (abertura -> Teatro -> editor)
Q_LOGGING_CATEGORY(lcShell, "flippad.shell", QtWarningMsg)

AppShell::AppShell(EditorController* editor, ProjectLibrary* library, const QString& iniPath, QObject* parent)
    : QObject(parent), editor_(editor), library_(library),
      settings_(std::make_unique<QSettings>(iniPath.isEmpty() ? UiPreferences::defaultPath() : iniPath, QSettings::IniFormat))
{
    if (library_)
        connect(library_, &ProjectLibrary::progressChanged, this, &AppShell::splashChanged);
    if (editor_) // retorno visual das gravações pedidas pelo usuário (os erros já aparecem no editor)
        connect(editor_, &EditorController::ioFinished, this, [this](bool ok, const QString& kind, const QString&) {
            if (ok && kind == QLatin1String("save") && screen_ == QLatin1String("editor"))
                showNotice(QStringLiteral("Projeto salvo"));
        });
}

AppShell::~AppShell() = default;

void AppShell::start(quint32 random, const QString& startupProject)
{
    startupProject_ = startupProject;
    async_ = true;
    interfaceReady_ = false;
    animationDone_ = false;
    if (!splashEnabled()) {
        animationDone_ = true;
        setScreen(QStringLiteral("abertura")); // só a logo, enquanto a interface carrega
    } else {
        scene_ = brand::pickSplashScene(lastSplashScene(), random);
        settings_->setValue(QStringLiteral("abertura/ultima"), scene_);
        settings_->sync();
        emit splashChanged();
        setScreen(QStringLiteral("abertura"));
    }
}

QString AppShell::splashName() const { return QString::fromUtf8(brand::splashSceneInfo(scene_).name); }
qreal AppShell::splashDuration() const { return brand::splashSceneInfo(scene_).duration; }

qreal AppShell::splashProgress() const
{
    if (!interfaceReady_)
        return -1.0; // montando a interface: não há o que medir
    const int pending = library_ ? library_->pendingThumbnails() : 0;
    if (initialPending_ <= 0)
        return 1.0;
    return std::clamp(1.0 - double(pending) / initialPending_, 0.0, 1.0); // miniaturas do Teatro prontas
}

bool AppShell::splashEnabled() const { return settings_->value(QStringLiteral("abertura/ligada"), true).toBool(); }

void AppShell::setSplashEnabled(bool on)
{
    if (on == splashEnabled())
        return;
    settings_->setValue(QStringLiteral("abertura/ligada"), on);
    settings_->sync();
    emit preferencesChanged();
}

bool AppShell::leftHanded() const { return settings_->value(QStringLiteral("interface/canhoto"), false).toBool(); }

void AppShell::setLeftHanded(bool on)
{
    if (on == leftHanded())
        return;
    settings_->setValue(QStringLiteral("interface/canhoto"), on);
    settings_->sync();
    emit preferencesChanged();
}

qreal AppShell::layersPanelWidth() const
{
    bool ok = false;
    const double v = settings_->value(QStringLiteral("interface/larguraCamadas"), kDefaultLayersWidth).toDouble(&ok);
    return ok ? std::clamp(v, kMinLayersWidth, kMaxLayersWidth) : kDefaultLayersWidth;
}

void AppShell::setLayersPanelWidth(qreal width)
{
    width = std::clamp(width, kMinLayersWidth, kMaxLayersWidth);
    if (qFuzzyCompare(width, layersPanelWidth()))
        return;
    settings_->setValue(QStringLiteral("interface/larguraCamadas"), width);
    emit preferencesChanged();
}

int AppShell::lastSplashScene() const
{
    bool ok = false;
    const int v = settings_->value(QStringLiteral("abertura/ultima"), -1).toInt(&ok);
    return ok && v >= 0 && v < brand::kSplashSceneCount ? v : -1;
}

void AppShell::previewSplash(int scene)
{
    scene_ = std::clamp(scene, 0, brand::kSplashSceneCount - 1);
    animationDone_ = false;
    emit splashChanged();
    setScreen(QStringLiteral("abertura"));
}

void AppShell::setScreen(const QString& screen)
{
    if (screen == screen_)
        return;
    screen_ = screen;
    qCInfo(lcShell) << "tela:" << screen << "| abertura" << scene_ << "| interface pronta:" << interfaceReady_;
    emit screenChanged();
}

void AppShell::interfaceLoaded()
{
    if (interfaceReady_)
        return;
    interfaceReady_ = true;
    initialPending_ = library_ ? library_->pendingThumbnails() : 0;
    settings_->sync(); // largura do painel e afins gravados aos poucos
    emit splashChanged();
    leaveSplashIfDone();
}

void AppShell::splashFinished()
{
    animationDone_ = true;
    leaveSplashIfDone();
}

void AppShell::leaveSplashIfDone()
{
    if (screen_ != QLatin1String("abertura") || !interfaceReady_ || !animationDone_)
        return;
    if (!startupProject_.isEmpty() && QFileInfo::exists(startupProject_)) {
        const QString path = startupProject_;
        startupProject_.clear();
        openProject(path);
        return;
    }
    setScreen(QStringLiteral("teatro"));
}

bool AppShell::openProject(const QString& path)
{
    if (!editor_ || editor_->isBusy() || path.isEmpty())
        return false;
    if (library_)
        library_->markOpened(path);
    editor_->openProjectAsync(path);
    setScreen(QStringLiteral("editor"));
    return true;
}

QString AppShell::createProject(const QVariantMap& spec)
{
    if (!library_ || !editor_ || editor_->isBusy())
        return {};
    const QString path = library_->createProject(spec);
    if (path.isEmpty())
        return {};
    if (!editor_->openProject(path)) // projeto recém-criado: pequeno, abre na hora
        return {};
    setScreen(QStringLiteral("editor"));
    showNotice(QStringLiteral("Projeto criado: %1").arg(editor_->projectName()));
    return path;
}

bool AppShell::showTheater()
{
    if (!editor_ || editor_->isBusy())
        return false;
    // grava o que estiver aberto (com a mesma proteção de "Novo") e fecha: o Teatro pode mexer no arquivo com segurança
    if (!editor_->newProject()) {
        showNotice(QStringLiteral("Não foi possível salvar o projeto: continue no editor e tente salvar de novo."));
        return false;
    }
    if (library_)
        library_->refresh();
    setScreen(QStringLiteral("teatro"));
    return true;
}

void AppShell::showNotice(const QString& text)
{
    notice_ = text;
    emit noticeChanged();
}

void AppShell::clearNotice() { showNotice({}); }

// ------------------------------------------------------------------ SplashItem
SplashItem::SplashItem(QQuickItem* parent) : QQuickPaintedItem(parent)
{
    setOpaquePainting(true);
}

void SplashItem::setScene(int s)
{
    if (s == scene_)
        return;
    scene_ = s;
    emit changed();
    update();
}

void SplashItem::setTime(qreal t)
{
    if (qFuzzyCompare(t, time_))
        return;
    time_ = t;
    emit changed();
    update();
}

void SplashItem::setProgress(qreal p)
{
    if (qFuzzyCompare(p, progress_))
        return;
    progress_ = p;
    emit changed();
    update();
}

void SplashItem::paint(QPainter* painter)
{
    brand::paintSplash(*painter, size(), scene_, time_, progress_);
}

} // namespace flippad
