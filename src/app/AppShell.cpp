#include "app/AppShell.h"

#include <QClipboard>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QSysInfo>
#include <QLoggingCategory>

#include <algorithm>

#include "app/EditorController.h"
#include "app/StartupLog.h"
#include "app/UiPreferences.h"
#include "brand/SplashScenes.h"
#include "domain/Language.h"
#include "library/ProjectLibrary.h"

namespace flippad {

// QT_LOGGING_RULES="flippad.shell.info=true" mostra as trocas de tela (abertura -> Teatro -> editor)
Q_LOGGING_CATEGORY(lcShell, "flippad.shell", QtWarningMsg)

AppShell::AppShell(EditorController* editor, ProjectLibrary* library, const QString& iniPath, QObject* parent)
    : QObject(parent), editor_(editor), library_(library),
      settings_(std::make_unique<QSettings>(iniPath.isEmpty() ? UiPreferences::defaultPath() : iniPath, QSettings::IniFormat))
{
    onLanguageChange(this, &AppShell::languageChanged);
    if (library_)
        connect(library_, &ProjectLibrary::progressChanged, this, &AppShell::splashChanged);
    if (editor_) // retorno visual das gravações pedidas pelo usuário (os erros já aparecem no editor)
        connect(editor_, &EditorController::ioFinished, this, [this](bool ok, const QString& kind, const QString&) {
            if (ok && kind == QLatin1String("save") && screen_ == QLatin1String("editor"))
                showNotice(tr("Projeto salvo"));
        });
    slowTimer_.setSingleShot(true);
    slowTimer_.setInterval(kSlowStartupMs);
    connect(&slowTimer_, &QTimer::timeout, this, [this] {
        if (interfaceReady_ || !startupError_.isEmpty() || screen_ != QLatin1String("abertura"))
            return;
        startupSlow_ = true; // não esconde nada: a montagem continua, e a abertura passa a dizer que está demorando
        logStep(QStringLiteral("AVISO: a interface ainda não ficou pronta depois de %1 s").arg(kSlowStartupMs / 1000));
        emit splashChanged();
    });
}

AppShell::~AppShell() = default;

void AppShell::start(const QString& startupProject)
{
    startupProject_ = startupProject;
    async_ = true;
    interfaceReady_ = false;
    // sem a abertura (preferência): só o último quadro, com a logo, enquanto a interface carrega
    animationDone_ = !splashEnabled();
    // o estilo desta abertura: o escolhido, ou (alternar) o seguinte ao da última vez
    const int choice = splashStyleChoice();
    if (choice >= 0) {
        splashStyle_ = choice;
    } else {
        const int last = settings_->value(QStringLiteral("abertura/ultimoEstilo"), -1).toInt();
        splashStyle_ = (std::clamp(last, -1, brand::kSplashStyleCount - 1) + 1) % brand::kSplashStyleCount;
    }
    settings_->setValue(QStringLiteral("abertura/ultimoEstilo"), splashStyle_);
    startupError_.clear();
    startupSlow_ = false;
    slowTimer_.start();
    emit splashChanged();
    setScreen(QStringLiteral("abertura"));
    logStep(QStringLiteral("abertura na tela; montando a interface por trás"));
}

void AppShell::logStep(const QString& step) const
{
    if (log_)
        log_->mark(step);
}

qreal AppShell::splashIntro() const { return brand::kSplashIntro; }
qreal AppShell::splashFinale() const { return brand::kSplashFinale; }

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

int AppShell::splashStyleChoice() const
{
    bool ok = false;
    const int v = settings_->value(QStringLiteral("abertura/estilo"), int(brand::SplashBrilho)).toInt(&ok);
    return ok && v >= -1 && v < brand::kSplashStyleCount ? v : int(brand::SplashBrilho);
}

void AppShell::setSplashStyleChoice(int choice)
{
    choice = std::clamp(choice, -1, brand::kSplashStyleCount - 1);
    if (choice == splashStyleChoice())
        return;
    settings_->setValue(QStringLiteral("abertura/estilo"), choice);
    settings_->sync();
    emit preferencesChanged();
}

QStringList AppShell::splashStyleNames() const
{
    QStringList names;
    for (int i = 0; i < brand::kSplashStyleCount; ++i)
        names << brand::splashStyleName(i);
    return names;
}

QString AppShell::splashLeadsTo() const
{
    if (!returnTo_.isEmpty()) // prévia: volta para onde estava
        return returnTo_;
    return !startupProject_.isEmpty() && QFileInfo::exists(startupProject_) ? QStringLiteral("editor") : QStringLiteral("teatro");
}

void AppShell::showPrototype()
{
    if (screen_ == QLatin1String("prototipo"))
        return;
    prototypeReturn_ = screen_;
    setScreen(QStringLiteral("prototipo"));
}

void AppShell::closePrototype()
{
    if (screen_ != QLatin1String("prototipo"))
        return;
    const QString back = prototypeReturn_.isEmpty() ? QStringLiteral("editor") : prototypeReturn_;
    prototypeReturn_.clear();
    setScreen(back);
}

void AppShell::previewSplashStyle(int style)
{
    splashStyle_ = std::clamp(style, 0, brand::kSplashStyleCount - 1);
    if (screen_ != QLatin1String("abertura"))
        returnTo_ = screen_; // volta para onde estava (o editor, se a prévia veio dos Ajustes do editor)
    previewSplash();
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

void AppShell::previewSplash()
{
    animationDone_ = false;
    emit splashChanged();
    setScreen(QStringLiteral("abertura"));
}

void AppShell::setScreen(const QString& screen)
{
    if (screen == screen_)
        return;
    const bool leavingSplash = screen_ == QLatin1String("abertura");
    screen_ = screen;
    qCInfo(lcShell) << "tela:" << screen << "| interface pronta:" << interfaceReady_;
    if (leavingSplash)
        logStep(QStringLiteral("abertura concluída: %1").arg(screen == QLatin1String("teatro") ? QStringLiteral("Teatro na tela") : screen));
    emit screenChanged();
}

void AppShell::interfaceLoaded()
{
    if (interfaceReady_)
        return;
    interfaceReady_ = true;
    startupSlow_ = false;
    startupError_.clear();
    slowTimer_.stop();
    initialPending_ = library_ ? library_->pendingThumbnails() : 0;
    settings_->sync(); // largura do painel e afins gravados aos poucos
    logStep(QStringLiteral("interface montada (%1 miniaturas do Teatro a preparar)").arg(initialPending_));
    emit splashChanged();
    leaveSplashIfDone();
}

void AppShell::interfaceFailed()
{
    if (interfaceReady_)
        return;
    const QStringList errors = log_ ? log_->qmlErrors() : QStringList();
    // as últimas linhas do QML são as do erro; sem registro, uma mensagem genérica (o console tem os detalhes)
    startupError_ = errors.isEmpty() ? tr("A interface não pôde ser montada (sem detalhes do QML).")
                                     : errors.mid(std::max<qsizetype>(0, errors.size() - 3)).join(u'\n');
    slowTimer_.stop();
    startupSlow_ = false;
    logStep(QStringLiteral("ERRO: a interface não montou: ") + startupError_);
    emit splashChanged();
}

void AppShell::retryInterface()
{
    if (interfaceReady_)
        return;
    logStep(QStringLiteral("tentando montar a interface de novo"));
    startupError_.clear();
    interfaceActive_ = false; // o Loader solta o que montou...
    emit splashChanged();
    QTimer::singleShot(0, this, [this] { // ...e, na volta seguinte do laço, monta de novo
        interfaceActive_ = true;
        slowTimer_.start();
        emit splashChanged();
    });
}

void AppShell::splashFinished()
{
    animationDone_ = true;
    leaveSplashIfDone();
}

QString AppShell::startupLogText() const
{
    return log_ ? log_->text() : QString();
}

void AppShell::copyStartupLog()
{
    if (QClipboard* c = QGuiApplication::clipboard())
        c->setText(startupLogText() + (log_ && !log_->filePath().isEmpty() ? QStringLiteral("\n(arquivo: %1)").arg(log_->filePath()) : QString()));
    showNotice(tr("Registro da abertura copiado"));
}

void AppShell::leaveSplashIfDone()
{
    if (screen_ != QLatin1String("abertura") || !interfaceReady_ || !animationDone_)
        return;
    if (!returnTo_.isEmpty()) {
        const QString back = returnTo_;
        returnTo_.clear();
        setScreen(back);
        return;
    }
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
    showNotice(tr("Projeto criado: %1").arg(editor_->projectName()));
    return path;
}

bool AppShell::showTheater()
{
    if (!editor_ || editor_->isBusy())
        return false;
    // grava o que estiver aberto (com a mesma proteção de "Novo") e fecha: o Teatro pode mexer no arquivo com segurança
    if (!editor_->newProject()) {
        showNotice(tr("Não foi possível salvar o projeto: continue no editor e tente salvar de novo."));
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

QString AppShell::version() const
{
#ifdef FLIPPAD_VERSION
    return QStringLiteral(FLIPPAD_VERSION);
#else
    return QStringLiteral("?");
#endif
}

QString AppShell::buildInfo() const
{
    QStringList parts{QStringLiteral("Qt %1").arg(QString::fromLatin1(qVersion()))};
#if FLIPPAD_HAS_FFMPEG
    parts << tr("vídeo pelo FFmpeg");
#else
    parts << tr("sem vídeo (FFmpeg ausente nesta compilação)");
#endif
#if FLIPPAD_HAS_MULTIMEDIA
    parts << tr("som pelo Qt Multimedia");
#else
    parts << tr("sem tocar som (Qt Multimedia ausente)");
#endif
    parts << QSysInfo::prettyProductName();
    return parts.join(QStringLiteral(" · "));
}

QString AppShell::licensesText() const
{
    QFile f(QStringLiteral(":/docs/LICENCAS.md"));
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
}

} // namespace flippad
