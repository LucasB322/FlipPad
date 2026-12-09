#pragma once
#include <memory>

#include <QSettings>
#include <QString>

namespace flippad {

// Preferências da INTERFACE (não fazem parte do projeto): posição do divisor Stage/timeline, timecode, botões de
// desfazer/refazer e o limite de expansão do Backstage. Gravadas num .ini (QSettings) na pasta de configuração do
// aplicativo; valores ausentes ou inválidos (arquivo editado à mão, corrompido) voltam ao padrão.
class UiPreferences {
public:
    static constexpr double kMinDivider = 0.15;     // fração da altura útil ocupada pelo Stage
    static constexpr double kMaxDivider = 0.90;
    static constexpr double kDefaultDivider = 0.55; // fase 4: a timeline ganhou linhas de camadas
    static constexpr double kDefaultExpansion = 1.0; // margem do Backstage = 100% do Stage por lado

    explicit UiPreferences(const QString& iniPath = QString()); // vazio = pasta de configuração padrão
    static QString defaultPath();
    QString path() const { return settings_->fileName(); }

    double dividerRatio() const;
    void setDividerRatio(double ratio);
    bool showTimecode() const;
    void setShowTimecode(bool show);
    bool showUndoRedo() const;
    void setShowUndoRedo(bool show);
    double workspaceExpansion() const;
    void setWorkspaceExpansion(double expansion);
    void sync() { settings_->sync(); }

private:
    double readDouble(const char* key, double fallback, double lo, double hi) const;
    bool readBool(const char* key, bool fallback) const;

    std::unique_ptr<QSettings> settings_;
};

} // namespace flippad
