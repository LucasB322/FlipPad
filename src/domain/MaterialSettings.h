#pragma once
#include <algorithm>
#include <cmath>

#include <QString>
#include <QtGlobal>

namespace flippad {

// O MATERIAL de um traço (dez/2026, coleção Papercraft): com ele o traço vira uma peça de papel, papelão ou cartolina, com
// superfície, borda, espessura e sombra. Aqui só os números que o artista ajusta e que vão para o arquivo; quem sabe
// desenhar cada material é src/materials (um registro: materiais novos entram lá, sem mexer no motor de desenho).
struct MaterialSettings {
    static constexpr float kMinScale = 0.25f;
    static constexpr float kMaxScale = 4.f;
    static constexpr int kMaxLayers = 5;
    // Limites de qualquer material, em px, com os controles no máximo (o registro recusa o que passar deles): é o que deixa
    // a caixa do traço ser calculada aqui, sem conhecer material nenhum.
    static constexpr double kMaxEdgeReach = 10.0;  // quanto a borda sai do lugar
    static constexpr double kMaxThickness = 10.0;  // a lateral

    QString id;             // "flippad.mat.papel@1"...; vazio = pincel comum (nada muda)
    float texture = 0.5f;   // 0..1: manchas e desenho próprio do material (ondas, nervuras)
    float grain = 0.4f;     // 0..1: grão fino
    float fibers = 0.3f;    // 0..1: fibras e ciscos à vista
    float scale = 1.f;      // tamanho da textura (0,25..4)
    float angle = 0.f;      // orientação da textura, em graus
    float edge = 0.2f;      // 0..1: rugosidade da borda (recorte à mão, rasgado)
    float crease = 0.f;     // 0..1: vincos, dobras e amassados
    float relief = 0.5f;    // 0..1: relevo (luz na superfície, quina e espessura)
    float shadow = 0.4f;    // 0..1: sombra embaixo da peça
    float variation = 0.2f; // 0..1: quanto o tom muda de um traço para outro
    int layers = 1;         // camadas empilhadas (cartolina em camadas)
    quint32 seed = 0;       // que pedaço da folha: sorteado ao começar o traço e guardado com ele

    bool active() const { return !id.isEmpty(); }
    // Folga em volta do traço que cobre a borda irregular, a lateral e a sombra (px).
    double maxReach() const
    {
        const auto unit = [](float v) { return std::clamp(double(v), 0.0, 1.0); };
        const double s = unit(shadow);
        const double cast = s > 0 ? (2.2 + 6.5 * s) * 0.75 + 1.6 + 5.0 * s : 0.0;
        return std::ceil(kMaxEdgeReach * unit(edge) + kMaxThickness * unit(relief) * 0.91 + cast + 1.5);
    }
    friend bool operator==(const MaterialSettings&, const MaterialSettings&) = default;
};

} // namespace flippad
