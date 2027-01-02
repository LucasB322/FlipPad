#include "PaperCraftPrefs.h"

namespace flippad::papercraft {

PaperCraftPrefs::PaperCraftPrefs(QSettings* settings, QObject* parent) : QObject(parent), settings_(settings)
{
    assembled_ = qEnvironmentVariableIntValue("FLIPPAD_SEM_MONTAGEM") > 0;
    if (settings_) {
        maquette_ = settings_->value(QStringLiteral("papercraft/maquete"), true).toBool();
        assembly_ = settings_->value(QStringLiteral("papercraft/montagem"), true).toBool();
        layersFloating_ = settings_->value(QStringLiteral("papercraft/camadasSoltas"), false).toBool();
    }
    maquette_ = maquette_ && !assembled_;
}

void PaperCraftPrefs::setMaquette(bool on)
{
    if (on == maquette_)
        return;
    maquette_ = on;
    if (settings_)
        settings_->setValue(QStringLiteral("papercraft/maquete"), on);
    emit changed();
}

void PaperCraftPrefs::setAssembly(bool on)
{
    if (on == assembly_)
        return;
    assembly_ = on;
    if (settings_)
        settings_->setValue(QStringLiteral("papercraft/montagem"), on);
    emit changed();
}

void PaperCraftPrefs::setLayersFloating(bool on)
{
    if (on == layersFloating_)
        return;
    layersFloating_ = on;
    if (settings_)
        settings_->setValue(QStringLiteral("papercraft/camadasSoltas"), on);
    emit changed();
}

void PaperCraftPrefs::setAssembled(bool done)
{
    if (done == assembled_)
        return;
    assembled_ = done;
    emit assembledChanged();
}

} // namespace flippad::papercraft
