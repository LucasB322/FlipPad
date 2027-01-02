#pragma once
#include <functional>

#include <QList>
#include <QString>

namespace flippad {

// Qual "backend" do Qt Multimedia usar (V.3.1). O Qt 6.5 escolhe o plugin "ffmpeg" sempre que o ARQUIVO dele existe e,
// se ele não carrega (faltam as bibliotecas do FFmpeg que ele espera), passa a um backend VAZIO: sem decodificador e sem
// som, só com um aviso no registro (qtmultimedia v6.5.3, qplatformmediaintegration.cpp). O QAudioDecoder desse backend
// não faz nada e não avisa: o áudio ficava "lendo" para sempre. No Qt 6.4 o backend vazio encerra o programa.
// Esta escolha segue a ordem do Qt, mas confere ANTES se o plugin carrega: se o preferido falha e outro carrega, pede o
// outro; se nenhum carrega, o Qt Multimedia não é usado (o áudio próprio do FlipPad continua funcionando).
struct MediaPlugin {
    QString key;  // "ffmpeg", "windows", "gstreamer", "darwin", "android"...
    QString file; // caminho do plugin
};

struct MediaBackendChoice {
    QString request;    // valor para QT_MEDIA_BACKEND ("" = deixar o Qt escolher)
    bool usable = true; // false = nenhum backend carrega: não tocar no Qt Multimedia
    QString note;       // para o registro e o autoteste
};

// `requested`: QT_MEDIA_BACKEND que já veio do ambiente (é respeitado). `ffmpegFirst`: a regra do Qt em uso (6.5+:
// ffmpeg primeiro; antes: o nativo primeiro). `loads(plugin, &erro)` tenta carregar; só é chamado na ordem, até um carregar.
MediaBackendChoice chooseMediaBackend(const QList<MediaPlugin>& plugins, const QString& requested, bool ffmpegFirst,
                                      const std::function<bool(const MediaPlugin&, QString*)>& loads);

} // namespace flippad
