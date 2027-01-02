#include "TutorialService.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSettings>

#include <algorithm>
#include <cmath>

#include "app/AppShell.h"
#include "app/EditorController.h"
#include "domain/AnimationDocument.h"
#include "domain/Language.h"
#include "library/NewProject.h"
#include "library/ProjectLibrary.h"
#include "persistence/ProjectSerializer.h"

namespace flippad::papercraft {

namespace {

const char kState[] = "estado", kPart[] = "parte";
QString keyOf(const char* group, const QString& id) { return QStringLiteral("tutorial/%1/%2").arg(QLatin1String(group), id); }
const QString kLast = QStringLiteral("tutorial/ultimo");

// ---------------------------------------------------------------- o que já vem desenhado nas demonstrações
struct Pen {
    AnimationDocument& doc;
    QList<Stroke> strokes;
    // um traço por pontos, com a pressão de uma mão (entra leve, firma e sai leve)
    void line(const QList<QPointF>& at, const QColor& color, float width, bool even = false)
    {
        Stroke s;
        s.id = doc.allocateStrokeId();
        s.brush.color = color;
        s.brush.width = width;
        for (qsizetype i = 0; i < at.size(); ++i) {
            const double t = at.size() > 1 ? double(i) / double(at.size() - 1) : 0.5;
            const float pressure = even ? 1.f : float(0.55 + 0.45 * std::sin(t * 3.14159265));
            s.points.append({float(at[i].x()), float(at[i].y()), pressure});
        }
        strokes << s;
    }
    void ring(QPointF c, double rx, double ry, const QColor& color, float width)
    {
        QList<QPointF> at;
        for (int i = 0; i <= 40; ++i) {
            const double a = -1.2 + i * 2 * 3.14159265 / 39;
            at << c + QPointF(std::cos(a) * rx, std::sin(a) * ry);
        }
        line(at, color, width);
    }
    void disc(QPointF c, double rx, double ry, const QColor& color) // uma bola cheia: traços lado a lado
    {
        const float w = 16;
        for (double y = -ry + w * 0.45; y <= ry - w * 0.45; y += w * 0.62) {
            const double half = rx * std::sqrt(std::max(0.0, 1 - y * y / (ry * ry))) - w * 0.45;
            if (half > 0)
                line({c + QPointF(-half, y), c + QPointF(0, y), c + QPointF(half, y)}, color, w, true);
        }
        ring(c, rx - 4, ry - 4, color, 12);
    }
    CelPtr take()
    {
        CelPtr cel = CelContent::create(doc.allocateContentId(), strokes);
        strokes.clear();
        return cel;
    }
};

const QColor kBall(0xE8, 0x7A, 0x35), kBallLine(0x8A, 0x3E, 0x14), kGround(0x6E, 0x5B, 0x45), kHill(0x7D, 0xB2, 0x6B), kHillDark(0x4F, 0x8A, 0x44),
    kSun(0xF2, 0xC6, 0x4B), kSunLine(0xB8, 0x86, 0x14);

} // namespace

std::unique_ptr<AnimationDocument> TutorialService::demoScene(const QString& scene)
{
    NewProjectSpec spec;
    spec.size = QSize(960, 540);
    spec.fps = 12;
    spec.frames = scene == QLatin1String("bola") ? 6 : 1;
    std::unique_ptr<AnimationDocument> doc = buildNewProject(spec);
    if (!doc || scene == QLatin1String("vazio"))
        return doc;
    Pen pen{*doc, {}};
    const LayerId behind = doc->layerAt(std::min(1, doc->layerCount() - 1)).id, front = doc->layerAt(std::min(2, doc->layerCount() - 1)).id;
    if (scene == QLatin1String("bola")) { // uma bolinha que quica: alta, descendo, amassada no chão, subindo
        pen.line({{120, 452}, {400, 458}, {700, 455}, {850, 458}}, kGround, 7);
        const CelPtr ground = pen.take();
        const struct { double x, y, rx, ry; } pose[] = {{250, 150, 46, 46}, {330, 262, 43, 50}, {410, 416, 58, 34},
                                                        {490, 290, 43, 50}, {570, 180, 46, 46}, {650, 262, 44, 49}};
        for (int i = 0; i < doc->frameCount(); ++i) {
            const FrameId frame = doc->frameAt(i).id();
            doc->setCel(frame, behind, ground);
            pen.disc({pose[i].x, pose[i].y}, pose[i].rx, pose[i].ry, kBall);
            pen.ring({pose[i].x, pose[i].y}, pose[i].rx, pose[i].ry, kBallLine, 5);
            doc->setCel(frame, front, pen.take());
        }
    } else { // paisagem: morros e sol no Cenário, a bola no Personagem
        const FrameId frame = doc->currentFrameId();
        pen.disc({760, 130}, 52, 52, kSun);
        pen.ring({760, 130}, 52, 52, kSunLine, 5);
        for (double y = 0; y < 170; y += 15) {
            QList<QPointF> hill;
            for (int x = -10; x <= 970; x += 35)
                hill << QPointF(x, std::min(545.0, 400 + y - 46 * std::sin(x / 170.0) - 22 * std::sin(x / 67.0 + 1)));
            pen.line(hill, y == 0 ? kHillDark : kHill, y == 0 ? 9 : 22, true);
        }
        doc->setCel(frame, behind, pen.take());
        pen.disc({400, 300}, 62, 62, kBall);
        pen.ring({400, 300}, 62, 62, kBallLine, 6);
        doc->setCel(frame, front, pen.take());
    }
    doc->setCurrentLayerId(front);
    return doc;
}

// ---------------------------------------------------------------- progresso
TutorialService::TutorialService(QSettings* settings, EditorController* editor, AppShell* shell, ProjectLibrary* library, QObject* parent)
    : QObject(parent), settings_(settings), editor_(editor), shell_(shell), library_(library)
{
    if (settings_)
        demoFolder_ = QFileInfo(settings_->fileName()).absolutePath() + QStringLiteral("/tutorial");
    if (editor_)
        connect(editor_, &EditorController::projectChanged, this, [this] {
            if (!lesson_.isEmpty() && !switching_ && !inDemo()) // foi para o Teatro, ou abriu outro projeto: a lição ficou para trás
                endLesson(false);
        });
}

TutorialService::~TutorialService() = default;

void TutorialService::put(const QString& id, const char* group, const QVariant& value)
{
    const QString key = keyOf(group, id);
    if (!settings_)
        value.isValid() ? void(memory_.insert(key, value)) : void(memory_.remove(key));
    else if (value.isValid())
        settings_->setValue(key, value);
    else
        settings_->remove(key);
}

QString TutorialService::stateOf(const QString& id) const
{
    const QString key = keyOf(kState, id);
    return (settings_ ? settings_->value(key) : memory_.value(key)).toString();
}

int TutorialService::partOf(const QString& id) const
{
    const QString key = keyOf(kPart, id);
    return std::max(0, (settings_ ? settings_->value(key) : memory_.value(key)).toInt());
}

QString TutorialService::lastId() const
{
    const QString id = (settings_ ? settings_->value(kLast) : memory_.value(kLast)).toString();
    return stateOf(id) == QLatin1String("andamento") ? id : QString();
}

void TutorialService::visit(const QString& id, int part)
{
    if (id.isEmpty())
        return;
    if (stateOf(id) != QLatin1String("feito")) // reler um capítulo concluído não o "desconclui"
        put(id, kState, QStringLiteral("andamento"));
    put(id, kPart, std::max(0, part));
    settings_ ? settings_->setValue(kLast, id) : void(memory_.insert(kLast, id));
    ++revision_;
    emit progressChanged();
}

void TutorialService::setDone(const QString& id, bool done)
{
    if (id.isEmpty())
        return;
    put(id, kState, done ? QVariant(QStringLiteral("feito")) : partOf(id) > 0 ? QVariant(QStringLiteral("andamento")) : QVariant());
    if (done)
        put(id, kPart, {});
    if (settings_)
        settings_->sync();
    ++revision_;
    emit progressChanged();
}

void TutorialService::restart(const QString& id)
{
    put(id, kState, {});
    put(id, kPart, {});
    ++revision_;
    emit progressChanged();
}

void TutorialService::restartAll()
{
    memory_.clear();
    if (settings_) {
        settings_->remove(QStringLiteral("tutorial"));
        settings_->sync();
    }
    ++revision_;
    emit progressChanged();
}

// ---------------------------------------------------------------- ajuda das áreas
void TutorialService::showHelp(const QString& topic, QQuickItem* from)
{
    if (topic == helpTopic_ && from == helpItem_)
        return closeHelp();
    helpTopic_ = topic;
    helpItem_ = from;
    emit helpChanged();
}

void TutorialService::closeHelp()
{
    if (helpTopic_.isEmpty())
        return;
    helpTopic_.clear();
    emit helpChanged(); // (helpItem fica: o cartão se fecha no lugar em que abriu)
}

void TutorialService::openChapter(const QString& id)
{
    closeHelp();
    emit chapterRequested(id);
}

// ---------------------------------------------------------------- lições
bool TutorialService::inDemo() const
{
    return editor_ && !demoPath_.isEmpty() && QFileInfo(editor_->projectPath()) == QFileInfo(demoPath_);
}

void TutorialService::setError(const QString& why)
{
    error_ = why;
    emit lessonChanged();
}

void TutorialService::setStep(int step)
{
    step = std::max(0, step);
    if (lesson_.isEmpty() || step == step_)
        return;
    step_ = step;
    visit(lesson_, step_);
    emit lessonChanged();
}

void TutorialService::setPaused(bool on)
{
    if (lesson_.isEmpty() || on == paused_)
        return;
    paused_ = on;
    emit lessonChanged();
}

bool TutorialService::startLesson(const QString& id, const QString& scene, int step)
{
    if (id.isEmpty() || !editor_ || demoFolder_.isEmpty())
        return false;
    if (editor_->isBusy()) {
        setError(say("O FlipPad ainda está salvando ou abrindo um projeto. Tente de novo em um instante."));
        return false;
    }
    // 1. o projeto da pessoa: gravado onde ele já mora, e anotado para voltar. Se não der para gravar, nada acontece
    if (lesson_.isEmpty()) {
        if (editor_->isModified() && !editor_->saveProject()) {
            setError(say("Seu projeto não pôde ser salvo, então a lição não começou: %1").arg(editor_->lastError()));
            return false;
        }
        returnPath_ = editor_->projectPath();
        returnToEditor_ = !shell_ || shell_->screen() == QLatin1String("editor");
    }
    // 2. a demonstração: um arquivo só dela, refeito a cada lição
    switching_ = true;
    QDir().mkpath(demoFolder_);
    demoPath_ = demoFolder_ + u'/' + ProjectLibrary::sanitizeName(say("Demonstração")) + QStringLiteral(".flipad");
    QString why;
    const std::unique_ptr<AnimationDocument> doc = demoScene(scene);
    if (inDemo())
        editor_->newProject(); // recomeçar: solta a demonstração aberta antes de trocar o arquivo dela
    const bool ok = doc && ProjectSerializer::save(*doc, demoPath_, &why) && editor_->openProject(demoPath_);
    switching_ = false;
    if (!ok) {
        const QString reason = why.isEmpty() ? editor_->lastError() : why;
        if (!lesson_.isEmpty())
            endLesson(false);
        setError(say("O projeto de demonstração não pôde ser criado: %1").arg(reason));
        return false;
    }
    lesson_ = id;
    step_ = std::max(0, step);
    paused_ = false;
    error_.clear();
    if (shell_)
        shell_->showEditor();
    visit(lesson_, step_);
    emit lessonChanged();
    return true;
}

void TutorialService::endLesson(bool done)
{
    const QString id = lesson_;
    lesson_.clear();
    paused_ = false;
    if (done)
        setDone(id, true);
    emit lessonChanged();
    emit lessonEnded(id, done);
}

void TutorialService::leaveLesson(bool done)
{
    if (lesson_.isEmpty())
        return;
    const bool demo = inDemo();
    switching_ = true;
    endLesson(done);
    if (demo && editor_ && !editor_->isBusy()) {
        if (!returnToEditor_ && shell_) {
            shell_->showTheater();
        } else if (!returnPath_.isEmpty() && QFileInfo::exists(returnPath_)) {
            if (editor_->openProject(returnPath_) && library_)
                library_->markOpened(returnPath_);
        } else {
            editor_->newProject();
        }
    }
    switching_ = false;
    returnPath_.clear();
}

QString TutorialService::keepDemo()
{
    if (!inDemo() || !library_ || editor_->isBusy())
        return {};
    const QString name = library_->suggestedName();
    switching_ = true;
    const bool ok = editor_->saveProject(library_->root() + u'/' + name + QStringLiteral(".flipad"));
    switching_ = false;
    if (!ok) {
        setError(editor_->lastError());
        return {};
    }
    library_->refresh();
    returnPath_.clear();
    if (!lesson_.isEmpty())
        endLesson(true);
    return editor_->projectName();
}

} // namespace flippad::papercraft
