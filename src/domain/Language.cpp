#include "domain/Language.h"

#include <QMutex>
#include <QMutexLocker>

#include <cmath>

namespace flippad {

namespace {

QLocale plain(QLocale locale)
{
    // 1920 e não 1.920: são medidas, quadros e segundos, que as telas sempre escreveram sem separador
    locale.setNumberOptions(locale.numberOptions() | QLocale::OmitGroupSeparator);
    return locale;
}

QMutex g_mutex; // a exportação e a leitura de arquivos escrevem mensagens fora da thread da interface

QLocale& current()
{
    static QLocale locale = plain(QLocale(QLocale::Portuguese, QLocale::Brazil));
    return locale;
}

} // namespace

QLocale appLocale()
{
    const QMutexLocker lock(&g_mutex);
    return current();
}

QString localNumber(double value, int decimals)
{
    if (!std::isfinite(value))
        return QStringLiteral("—");
    const QLocale locale = appLocale();
    if (decimals >= 0)
        return locale.toString(value, 'f', decimals);
    for (int d = 0; d < 3; ++d) {
        const double p = std::pow(10.0, d);
        if (std::abs(std::round(value * p) / p - value) < 0.0005)
            return locale.toString(value, 'f', d);
    }
    return locale.toString(value, 'f', 3);
}

namespace {
constexpr QChar kPart(0x1f);    // antes de cada parte
constexpr QChar kToSay(0x1e);   // a parte é um texto a traduzir: contexto, kContext, texto
constexpr QChar kContext(0x1d);
} // namespace

QString later(const char* text) { return QString::fromUtf8(text); }
QString later(const char* text, const QString& part) { return QString::fromUtf8(text) + kPart + part; }
QString later(const char* text, qint64 part) { return later(text, QString::number(part)); }
QString keptText(const QString& source, const char* context) { return kToSay + QString::fromUtf8(context) + kContext + source; }

QString sayKept(const QString& kept)
{
    if (kept.isEmpty())
        return kept;
    const QStringList parts = kept.split(kPart);
    QString out = say(parts.first().toUtf8().constData());
    for (int i = 1; i < parts.size(); ++i) {
        const QString& part = parts[i];
        const qsizetype cut = part.startsWith(kToSay) ? part.indexOf(kContext) : -1;
        out = out.arg(cut < 0 ? part : QCoreApplication::translate(part.mid(1, cut - 1).toUtf8().constData(), part.mid(cut + 1).toUtf8().constData()));
    }
    return out;
}

LanguageNotifier* LanguageNotifier::instance()
{
    static LanguageNotifier notifier;
    return &notifier;
}

void setAppLocale(const QLocale& locale)
{
    {
        const QMutexLocker lock(&g_mutex);
        current() = plain(locale);
    }
    LanguageNotifier* n = LanguageNotifier::instance();
    ++n->revision_;
    emit n->changed();
}

} // namespace flippad
