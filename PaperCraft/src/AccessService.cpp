#include "AccessService.h"
#include "Theme.h"

#include <QAccessible>
#include <QHash>
#include <QSettings>

#include <algorithm>
#include <cmath>

#include "LegibleLook.h"
#include "rendering/PaintDensity.h"

namespace flippad::papercraft {

namespace {

constexpr double kMaxScale = 1.6;
const QString kGroup = QStringLiteral("acessibilidade/");

AccessService* g_service = nullptr;

// O Qt chama quando um leitor de tela (ou outra tecnologia assistiva) começa ou para de usar o aplicativo.
class ReaderWatch : public QAccessible::ActivationObserver {
public:
    void accessibilityActiveChanged(bool) override
    {
        if (g_service)
            QMetaObject::invokeMethod(g_service, "readerChanged", Qt::QueuedConnection);
    }
};

double step(double v) { return std::round(std::clamp(v, 1.0, kMaxScale) * 100) / 100; }

} // namespace

AccessService::AccessService(QSettings* settings, QObject* parent) : QObject(parent), settings_(settings)
{
    static ReaderWatch* watch = nullptr;
    if (!watch) {
        watch = new ReaderWatch; // vive com o processo: o Qt guarda o ponteiro
        QAccessible::installActivationObserver(watch);
    }
    g_service = this;
    connect(this, &QObject::destroyed, [this] {
        if (g_service == this)
            g_service = nullptr;
    });
    reader_ = QAccessible::isActive();
    connect(this, &AccessService::readerChanged, this, [this] { reader_ = QAccessible::isActive(); });
    load();
    apply();
}

void AccessService::load()
{
    if (!settings_)
        return;
    const Values d;
    const auto value = [this](const char* key, const QVariant& fallback) { return settings_->value(kGroup + QLatin1String(key), fallback); };
    v_.uiScale = step(value("interface", d.uiScale).toDouble());
    v_.textScale = step(value("textos", d.textScale).toDouble());
    const QString theme = value("tema", d.theme).toString();
    if (QStringList{QStringLiteral("papel"), QStringLiteral("claro"), QStringLiteral("contraste"), QStringLiteral("noite")}.contains(theme))
        v_.theme = theme;
    v_.outlines = value("contornos", d.outlines).toBool();
    v_.plain = value("semTexturas", d.plain).toBool();
    v_.iconLabels = value("nomesNosIcones", d.iconLabels).toBool();
    v_.announce = value("avisos", d.announce).toBool();
    v_.speak = value("voz", d.speak).toBool();
    v_.bigTargets = value("alvosMaiores", d.bigTargets).toBool();
    v_.spacious = value("maisEspaco", d.spacious).toBool();
    v_.stepButtons = value("botoesEmVezDeArrastar", d.stepButtons).toBool();
    v_.assistBar = value("barraDeApoio", d.assistBar).toBool();
    const QString side = value("ladoDaBarra", d.assistSide).toString();
    if (QStringList{QStringLiteral("direita"), QStringLiteral("esquerda"), QStringLiteral("embaixo")}.contains(side))
        v_.assistSide = side;
    v_.repeatGuard = std::clamp(value("toquesRepetidos", d.repeatGuard).toInt(), 0, 1000);
    v_.helpButtons = value("ajudaNasAreas", d.helpButtons).toBool();
    v_.confirmDeletes = value("confirmarExclusoes", d.confirmDeletes).toBool();
}

void AccessService::store(const char* key, const QVariant& value)
{
    if (settings_)
        settings_->setValue(kGroup + QLatin1String(key), value);
}

void AccessService::apply()
{
    const QColor ink = dark() ? QColor(0xFF, 0xF3, 0xD6) : contrast() ? QColor(0x14, 0x10, 0x0A) : QColor(0x3A, 0x31, 0x28);
    LegibleLook::instance()->set(flat(), strongOutlines() ? (contrast() ? 2.0 : 1.6) : 0.0, ink);
}

void AccessService::setUiScale(double s) { put(v_.uiScale, step(s), "interface"); }
void AccessService::setTextScale(double s) { put(v_.textScale, step(s), "textos"); }

void AccessService::setTheme(const QString& t)
{
    if (QStringList{QStringLiteral("papel"), QStringLiteral("claro"), QStringLiteral("contraste"), QStringLiteral("noite")}.contains(t))
        put(v_.theme, t, "tema");
}

void AccessService::setAssistSide(const QString& side)
{
    if (QStringList{QStringLiteral("direita"), QStringLiteral("esquerda"), QStringLiteral("embaixo")}.contains(side))
        put(v_.assistSide, side, "ladoDaBarra");
}

void AccessService::setRepeatGuard(int ms) { put(v_.repeatGuard, std::clamp(ms, 0, 1000), "toquesRepetidos"); }

void AccessService::setScale(double s)
{
    s = std::clamp(s, 0.5, kMaxScale);
    if (qFuzzyCompare(s, scale_))
        return;
    scale_ = s;
    PaintDensity::instance()->setScale(s);
    emit scaleChanged();
}

QColor AccessService::sample(const QString& look, const QString& part)
{
    static const QHash<QString, Theme::Color> parts{{QStringLiteral("papel"), Theme::Paper}, {QStringLiteral("tinta"), Theme::Ink},
                                                    {QStringLiteral("destaque"), Theme::Action}, {QStringLiteral("mesa"), Theme::Kraft},
                                                    {QStringLiteral("aviso"), Theme::Danger}, {QStringLiteral("fundo"), Theme::Panel}};
    return Theme::colorIn(look, parts.value(part, Theme::Paper));
}

void AccessService::confirm(const QString& question, const QString& action, const QJSValue& then)
{
    if (v_.confirmDeletes)
        ask(question, action, then);
    else if (then.isCallable())
        then.call();
}

void AccessService::ask(const QString& question, const QString& action, const QJSValue& then)
{
    then_ = then;
    question_ = question;
    questionAction_ = action;
    emit questionChanged();
}

void AccessService::answer(bool yes)
{
    const QJSValue then = then_;
    then_ = {};
    question_.clear();
    questionAction_.clear();
    emit questionChanged();
    if (yes && then.isCallable())
        then.call();
}

void AccessService::restoreDefaults()
{
    if (!customized())
        return;
    v_ = Values{};
    if (settings_)
        settings_->remove(QStringLiteral("acessibilidade"));
    apply();
    emit changed();
}

} // namespace flippad::papercraft
