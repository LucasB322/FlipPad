#include "app/StartupLog.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QMutex>
#include <QQmlEngine>
#include <QQmlError>
#include <QStandardPaths>
#include <QTimer>

#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>

namespace flippad {

// No Android vai para o logcat. Ligado por padrão (são poucas linhas por abertura).
Q_LOGGING_CATEGORY(lcStartup, "flippad.startup", QtInfoMsg)

namespace {
constexpr int kMaxFileLines = 400; // um aviso repetido não enche o disco do aparelho
constexpr int kMaxQmlErrors = 12;
} // namespace

struct StartupLog::Watch {
    std::atomic<qint64> heartbeat{0}; // última vez (ms do relógio do registro) que a linha principal respondeu
    std::mutex mutex;
    std::condition_variable wake;
    bool stop = false;
    std::thread thread;
    QTimer beat;
};

// O arquivo e as linhas são compartilhados com a linha de vigia: um mutex só para os dois.
static QMutex& logMutex()
{
    static QMutex m;
    return m;
}

StartupLog::StartupLog(const QString& filePath, QObject* parent) : QObject(parent), path_(filePath)
{
    clock_.start();
    if (!path_.isEmpty()) {
        const QFileInfo fi(path_);
        QDir().mkpath(fi.absolutePath());
        const QString previous = fi.absolutePath() + QStringLiteral("/abertura-anterior.txt");
        if (fi.exists()) { // guarda a abertura anterior (útil quando a última travou e o aplicativo foi fechado à força)
            QFile::remove(previous);
            QFile::rename(path_, previous);
        }
        QFile f(path_);
        if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
            path_.clear(); // sem onde gravar: fica só o console
    }
}

StartupLog::~StartupLog() { stopStallWatch(); }

QString StartupLog::defaultPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/diagnostico/abertura.txt");
}

void StartupLog::append(const QString& text, bool warning, bool echo)
{
    const QString line = QStringLiteral("%1 ms · %2").arg(clock_.elapsed(), 6).arg(text);
    {
        QMutexLocker lock(&logMutex());
        lines_ << line;
        if (!path_.isEmpty() && lines_.size() <= kMaxFileLines + 1) {
            QFile f(path_);
            if (f.open(QIODevice::WriteOnly | QIODevice::Append)) {
                const QString out = lines_.size() <= kMaxFileLines ? line : QStringLiteral("(registro cortado aqui)");
                f.write(out.toUtf8() + '\n');
            }
        }
    }
    if (!echo)
        return;
    if (warning)
        qCWarning(lcStartup).noquote() << "[abertura]" << line;
    else
        qCInfo(lcStartup).noquote() << "[abertura]" << line;
}

void StartupLog::mark(const QString& step)
{
    append(step, false);
    emit changed();
}

void StartupLog::note(const QString& text)
{
    append(QStringLiteral("  ") + text, false);
    emit changed();
}

QString StartupLog::text() const
{
    QMutexLocker lock(&logMutex());
    return lines_.join(u'\n');
}

void StartupLog::watch(QQmlEngine* engine)
{
    if (!engine)
        return;
    connect(engine, &QQmlEngine::warnings, this, [this](const QList<QQmlError>& list) {
        for (const QQmlError& e : list) {
            const QString s = e.toString();
            append(QStringLiteral("QML: ") + s, true, false); // o Qt já mostra o aviso no console
            qmlErrors_ << s;
            while (qmlErrors_.size() > kMaxQmlErrors)
                qmlErrors_.removeFirst();
        }
        emit changed();
    });
}

void StartupLog::startStallWatch(int stallMs)
{
    if (watch_)
        return;
    watch_ = std::make_unique<Watch>();
    Watch* w = watch_.get();
    w->heartbeat = clock_.elapsed();
    w->beat.setInterval(200);
    connect(&w->beat, &QTimer::timeout, this, [this, w] { w->heartbeat = clock_.elapsed(); });
    w->beat.start();
    w->thread = std::thread([this, w, stallMs] {
        bool stalled = false;
        std::unique_lock<std::mutex> lock(w->mutex);
        while (!w->stop) {
            w->wake.wait_for(lock, std::chrono::milliseconds(500));
            if (w->stop)
                break;
            const qint64 quiet = clock_.elapsed() - w->heartbeat;
            if (!stalled && quiet > stallMs) {
                stalled = true;
                QString last;
                {
                    QMutexLocker l(&logMutex());
                    last = lines_.isEmpty() ? QString() : lines_.last();
                }
                append(QStringLiteral("AVISO: a linha principal está sem responder há %1 s (última anotação: %2)")
                           .arg(double(quiet) / 1000.0, 0, 'f', 1).arg(last), true);
            } else if (stalled && quiet < 1000) {
                stalled = false;
                append(QStringLiteral("a linha principal voltou a responder"), true);
            }
        }
    });
}

void StartupLog::stopStallWatch()
{
    if (!watch_)
        return;
    {
        std::lock_guard<std::mutex> lock(watch_->mutex);
        watch_->stop = true;
    }
    watch_->wake.notify_all();
    if (watch_->thread.joinable())
        watch_->thread.join();
    watch_->beat.stop();
    watch_.reset();
}

} // namespace flippad
