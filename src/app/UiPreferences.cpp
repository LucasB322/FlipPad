#include "app/UiPreferences.h"

#include <cmath>

#include <QDir>
#include <QStandardPaths>

#include "stage/WorkspaceLimits.h"

namespace flippad {

UiPreferences::UiPreferences(const QString& iniPath)
    : settings_(std::make_unique<QSettings>(iniPath.isEmpty() ? defaultPath() : iniPath, QSettings::IniFormat))
{
}

QString UiPreferences::defaultPath()
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    QDir().mkpath(dir);
    return dir + QStringLiteral("/interface.ini");
}

double UiPreferences::readDouble(const char* key, double fallback, double lo, double hi) const
{
    bool ok = false;
    const double v = settings_->value(QLatin1String(key)).toDouble(&ok);
    return ok && std::isfinite(v) && v >= lo && v <= hi ? v : fallback; // corrompido ou fora da faixa: volta ao padrão
}

bool UiPreferences::readBool(const char* key, bool fallback) const
{
    const QVariant v = settings_->value(QLatin1String(key));
    if (!v.isValid())
        return fallback;
    const QString s = v.toString().toLower();
    if (s == QLatin1String("true") || s == QLatin1String("1"))
        return true;
    if (s == QLatin1String("false") || s == QLatin1String("0"))
        return false;
    return fallback;
}

double UiPreferences::dividerRatio() const
{
    return readDouble("layout/dividerRatio", kDefaultDivider, kMinDivider, kMaxDivider);
}

void UiPreferences::setDividerRatio(double ratio)
{
    settings_->setValue(QStringLiteral("layout/dividerRatio"), qBound(kMinDivider, ratio, kMaxDivider));
}

bool UiPreferences::showTimecode() const
{
    return readBool("stage/showTimecode", true);
}

void UiPreferences::setShowTimecode(bool show)
{
    settings_->setValue(QStringLiteral("stage/showTimecode"), show);
}

bool UiPreferences::showUndoRedo() const
{
    return readBool("stage/showUndoRedo", true);
}

void UiPreferences::setShowUndoRedo(bool show)
{
    settings_->setValue(QStringLiteral("stage/showUndoRedo"), show);
}

double UiPreferences::workspaceExpansion() const
{
    return readDouble("stage/workspaceExpansion", kDefaultExpansion, 0.0, WorkspaceLimits::kMaxExpansion);
}

void UiPreferences::setWorkspaceExpansion(double expansion)
{
    settings_->setValue(QStringLiteral("stage/workspaceExpansion"), qBound(0.0, expansion, WorkspaceLimits::kMaxExpansion));
}

} // namespace flippad
