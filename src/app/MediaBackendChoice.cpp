#include "app/MediaBackendChoice.h"

#include <QStringList>

namespace flippad {

MediaBackendChoice chooseMediaBackend(const QList<MediaPlugin>& plugins, const QString& requested, bool ffmpegFirst,
                                      const std::function<bool(const MediaPlugin&, QString*)>& loads)
{
    MediaBackendChoice choice;
    if (plugins.isEmpty()) { // embutidos no executável (iOS) ou numa pasta que não é a de plugins: o Qt decide
        choice.note = QStringLiteral("plugins de áudio do Qt não encontrados em disco: o Qt escolhe");
        return choice;
    }
    const auto find = [&](const QString& key) -> const MediaPlugin* {
        for (const MediaPlugin& p : plugins) {
            if (p.key == key)
                return &p;
        }
        return nullptr;
    };
    if (!requested.isEmpty()) { // pedido explícito no ambiente: respeitado, mas conferido
        const MediaPlugin* p = find(requested);
        QString error;
        if (p && loads(*p, &error)) {
            choice.note = QStringLiteral("backend %1 (QT_MEDIA_BACKEND)").arg(requested);
            return choice;
        }
        choice.usable = false;
        choice.note = p ? QStringLiteral("QT_MEDIA_BACKEND=%1 não carregou: %2").arg(requested, error)
                        : QStringLiteral("QT_MEDIA_BACKEND=%1 não existe neste pacote").arg(requested);
        return choice;
    }
    QList<const MediaPlugin*> order; // a ordem em que o Qt escolheria
    const MediaPlugin* ffmpeg = find(QStringLiteral("ffmpeg"));
    if (ffmpegFirst && ffmpeg)
        order << ffmpeg;
    for (const MediaPlugin& p : plugins) {
        if (&p != ffmpeg)
            order << &p;
    }
    if (!ffmpegFirst && ffmpeg)
        order << ffmpeg;
    QStringList failures;
    for (int i = 0; i < order.size(); ++i) {
        QString error;
        if (loads(*order[i], &error)) {
            if (i == 0) {
                choice.note = QStringLiteral("backend %1").arg(order[i]->key); // o mesmo que o Qt escolheria
            } else {
                choice.request = order[i]->key;
                choice.note = QStringLiteral("%1; usando %2").arg(failures.join(QStringLiteral("; ")), order[i]->key);
            }
            return choice;
        }
        failures << QStringLiteral("%1 não carregou (%2)").arg(order[i]->key, error);
    }
    choice.usable = false;
    choice.note = QStringLiteral("nenhum backend de áudio do Qt carregou: %1").arg(failures.join(QStringLiteral("; ")));
    return choice;
}

} // namespace flippad
