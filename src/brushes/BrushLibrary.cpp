#include "brushes/BrushLibrary.h"


#include "brushes/BrushCollections.h"
#include "domain/Language.h"

#include <QRegularExpression>

#include <cmath>
#include <functional>

#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QUuid>

namespace flippad {

namespace {

BrushPreset make(const char* id, const char* name, const char* category, BrushPreset::Kind kind, float size, float opacity,
                 const std::function<void(BrushSettings&)>& tune, float stabilization = 0.f, const char* description = "")
{
    BrushPreset p;
    p.id = QString::fromLatin1(id);
    p.name = QString::fromUtf8(name);
    p.category = QString::fromUtf8(category);
    p.kind = kind;
    p.builtin = true;
    p.stabilization = stabilization;
    p.description = QString::fromUtf8(description);
    p.settings.engine = BrushEngine::Dab;
    p.settings.width = size;
    p.settings.opacity = opacity;
    tune(p.settings);
    return p;
}

QString tipId(const char* name)
{
    return QStringLiteral("flippad.tip.%1@1").arg(QString::fromLatin1(name));
}

// Pincel de CARIMBOS de imagem (elementos e texturas): a ponta desenhada pelo FlipPad, espalhada ao longo do traço.
BrushPreset stamp(const char* id, const char* name, const char* category, const char* tip, float size, float spacing,
                  const std::function<void(BrushSettings&)>& tune, const char* description)
{
    return make(id, name, category, BrushPreset::Kind::Paint, size, 1, [&](BrushSettings& b) {
        b.tip = tipId(tip);
        b.spacing = spacing;
        b.pressureSize = 0.4f;
        b.hardness = 1.f;
        tune(b);
    }, 0.f, description);
}

// idiomas: textos desta tabela
BrushPreset living(const char* id, const char* name, LineAnimation mode, const char* description)
{
    return make(id, name, "Linha viva", BrushPreset::Kind::Paint, 6, 1, [mode](BrushSettings& b) {
        b.hardness = 0.95f;
        b.spacing = 0.05f;
        b.pressureSize = 0.8f;
        b.taperStart = 8;
        b.animation = StrokeAnimation::preset(mode);
        if (mode == LineAnimation::Custom) { // começa com os valores do boil, já livres para mudar
            b.animation = StrokeAnimation::preset(LineAnimation::LineBoil);
            b.animation.mode = LineAnimation::Custom;
        }
    }, 0.2f, description);
}

} // namespace

QList<BrushPreset> BrushLibrary::factoryPresets()
{
    using K = BrushPreset::Kind;
    QList<BrushPreset> l;
    // Principais (Mega Update, Parte 2) ---------------------------------------------------------------------------------
    l << make("flippad.redondo", "Redondo simples", "Principais", K::Paint, 6, 1, [](BrushSettings& b) {
        b.hardness = 1.f;
        b.spacing = 0.06f;
        b.pressureSize = 0.8f;
    }, 0.2f, "Traço redondo, limpo e uniforme: lineart, contornos e personagens. O mais leve de desenhar.");
    l << make("flippad.tinta", "Tinta", "Principais", K::Paint, 10, 1, [](BrushSettings& b) {
        b.hardness = 0.95f;
        b.spacing = 0.04f;
        b.pressureSize = 0.95f;
        b.speedSize = -0.4f; // traço rápido afina, como a tinta de verdade
        b.taperStart = 18;
        b.taperEnd = 28;
        b.pressureCurve = {0.2f, 0.35f, 0.65f, 0.95f};
    }, 0.35f, "Tinta tradicional: a espessura varia com a força e a velocidade, e as pontas afinam sozinhas.");
    l << make("flippad.carvao-natural", "Carvão", "Principais", K::Paint, 22, 0.9f, [](BrushSettings& b) {
        b.shape = BrushShape::Grain;
        b.grain = 0.8f;
        b.pressureGrain = 0.55f; // com força o carvão preenche o papel
        b.hardness = 0.45f;
        b.roundness = 0.5f;
        b.angle = 70;
        b.flow = 0.35f;          // o pigmento acumula no mesmo traço
        b.scatter = 0.08f;
        b.sizeJitter = 0.15f;
        b.pressureOpacity = 0.5f;
        b.tiltSize = 1.f;
    }, 0.f, "Carvão: textura granulada, bordas irregulares e acúmulo de pigmento quando passa de novo.");
    l << make("flippad.pastel", "Pastel", "Principais", K::Paint, 26, 0.95f, [](BrushSettings& b) {
        b.tip = tipId("pastel");
        b.grain = 0.6f;
        b.grainScale = 1.6f;
        b.flow = 0.45f;
        b.spacing = 0.12f;
        b.sizeJitter = 0.1f;
        b.opacityJitter = 0.25f;
        b.angleJitter = 1.f;
        b.pressureOpacity = 0.4f;
        b.pressureGrain = 0.4f;
    }, 0.f, "Giz pastel: seco, fosco, aplicação irregular e camadas que se sobrepõem.");
    l << make("flippad.lapis", "Lápis", "Principais", K::Paint, 4, 0.9f, [](BrushSettings& b) {
        b.shape = BrushShape::Grain;
        b.grain = 0.55f;
        b.grainScale = 0.8f;
        b.pressureGrain = 0.6f;
        b.hardness = 0.75f;
        b.spacing = 0.08f;
        b.pressureSize = 0.6f;
        b.pressureOpacity = 0.7f;
        b.tiltSize = 1.4f;
        b.taperStart = 6;
    }, 0.1f, "Lápis grafite: fino ou grosso pela força e pela inclinação, com a textura do papel. Rascunhos e animação.");
    // Tinta ------------------------------------------------------------------------------------------------------------
    l << make("flippad.caneta", "Caneta FlipPad", "Tinta", K::Paint, 6, 1, [](BrushSettings& b) {
        b.engine = BrushEngine::Classic; // o pincel original do FlipPad (motor vetorial)
    }, 0.f, "O pincel original do FlipPad, igual ao das versões anteriores.");
    l << make("flippad.nanquim", "Nanquim", "Tinta", K::Paint, 8, 1, [](BrushSettings& b) {
        b.hardness = 0.95f;
        b.spacing = 0.05f;
        b.pressureSize = 0.95f;
    }, 0.3f, "Nanquim firme, com bastante variação pela força.");
    l << make("flippad.pena", "Pena chata", "Tinta", K::Paint, 16, 1, [](BrushSettings& b) {
        b.shape = BrushShape::Chisel;
        b.roundness = 0.22f;
        b.angle = 40;
        b.tiltAngle = true;
        b.hardness = 0.95f;
        b.spacing = 0.04f;
        b.pressureSize = 0.5f;
    }, 0.2f, "Ponta chata de caligrafia: grossa num sentido, fina no outro.");
    l << make("flippad.marcador", "Marcador", "Tinta", K::Paint, 20, 0.75f, [](BrushSettings& b) {
        b.shape = BrushShape::Square;
        b.roundness = 0.7f;
        b.hardness = 0.9f;
        b.pressureSize = 0.f;
        b.spacing = 0.06f;
    }, 0.f, "Marcador de ponta quadrada, translúcido.");
    // Esboço ----------------------------------------------------------------------------------------------------------
    l << make("flippad.grafite", "Grafite HB", "Esboço", K::Paint, 4, 0.9f, [](BrushSettings& b) {
        b.shape = BrushShape::Grain;
        b.grain = 0.45f;
        b.hardness = 0.8f;
        b.spacing = 0.08f;
        b.pressureSize = 0.5f;
        b.pressureOpacity = 0.6f;
        b.tiltSize = 1.2f;
    }, 0.f, "Grafite médio para esboços.");
    l << make("flippad.lapis-macio", "Lápis macio", "Esboço", K::Paint, 10, 0.8f, [](BrushSettings& b) {
        b.shape = BrushShape::Grain;
        b.grain = 0.7f;
        b.hardness = 0.55f;
        b.pressureOpacity = 0.75f;
        b.tiltSize = 1.5f;
    }, 0.f, "Grafite macio: deitar a caneta faz sombra.");
    l << make("flippad.rascunho", "Rascunho azul", "Esboço", K::Paint, 5, 0.55f, [](BrushSettings& b) {
        b.hardness = 0.7f;
        b.pressureOpacity = 0.5f;
    }, 0.15f, "Traço claro para a construção do desenho.");
    // Pintura ---------------------------------------------------------------------------------------------------------
    l << make("flippad.guache", "Guache", "Pintura", K::Paint, 28, 1, [](BrushSettings& b) {
        b.hardness = 0.85f;
        b.pressureSize = 0.4f;
        b.pressureOpacity = 0.3f;
    }, 0.f, "Tinta opaca para cor chapada.");
    l << make("flippad.aerografo", "Aerógrafo", "Pintura", K::Paint, 70, 0.6f, [](BrushSettings& b) {
        b.hardness = 0.f;
        b.spacing = 0.04f;
        b.pressureSize = 0.2f;
        b.pressureOpacity = 0.85f;
    }, 0.f, "Névoa macia: sombras e brilhos suaves.");
    l << make("flippad.pincel-seco", "Pincel seco", "Pintura", K::Paint, 34, 0.9f, [](BrushSettings& b) {
        b.shape = BrushShape::Grain;
        b.grain = 0.85f;
        b.hardness = 0.7f;
        b.roundness = 0.6f;
        b.tiltAngle = true;
    }, 0.f, "Pincel com pouca tinta: falhas e textura.");
    // Formas (Blob) ----------------------------------------------------------------------------------------------------
    l << make("flippad.blob", "Blob", "Formas", K::Paint, 10, 1, [](BrushSettings& b) {
        b.blob = true;
        b.hardness = 1.f;
        b.spacing = 0.05f;
        b.pressureSize = 0.3f;
    }, 0.15f, "Desenha formas cheias: o que o traço contorna vira silhueta preenchida (e continua editável).");
    l << make("flippad.blob-macio", "Blob de borda macia", "Formas", K::Paint, 10, 1, [](BrushSettings& b) {
        b.blob = true;
        b.hardness = 0.5f;
        b.spacing = 0.05f;
        b.pressureSize = 0.3f;
    }, 0.15f, "Forma cheia com a borda do contorno suave.");
    // Texturas --------------------------------------------------------------------------------------------------------
    l << make("flippad.giz", "Giz", "Texturas", K::Paint, 22, 1, [](BrushSettings& b) {
        b.shape = BrushShape::Grain;
        b.grain = 0.9f;
        b.hardness = 0.6f;
        b.tiltSize = 0.8f;
    }, 0.f, "Giz de quadro: muito grão.");
    l << make("flippad.carvao", "Carvão em bastão", "Texturas", K::Paint, 18, 0.95f, [](BrushSettings& b) {
        b.shape = BrushShape::Grain;
        b.grain = 0.75f;
        b.roundness = 0.45f;
        b.angle = 70;
        b.hardness = 0.5f;
        b.pressureOpacity = 0.5f;
    }, 0.f, "Carvão de ponta chata.");
    l << stamp("flippad.t.aquarela", "Aquarela", "Texturas", "aquarela", 40, 0.15f, [](BrushSettings& b) {
        b.flow = 0.2f;
        b.opacity = 0.7f;
        b.angleJitter = 1.f;
        b.sizeJitter = 0.2f;
    }, "Manchas transparentes que se somam como aquarela.");
    l << stamp("flippad.t.respingo", "Respingos de tinta", "Texturas", "tinta", 34, 0.6f, [](BrushSettings& b) {
        b.scatter = 0.8f;
        b.angleJitter = 1.f;
        b.sizeJitter = 0.6f;
    }, "Respingos e gotas espalhados.");
    l << stamp("flippad.t.carvao", "Textura de carvão", "Texturas", "carvao", 36, 0.3f, [](BrushSettings& b) {
        b.flow = 0.3f;
        b.angleJitter = 1.f;
    }, "Carimbo granulado de carvão.");
    l << stamp("flippad.t.giz", "Textura de giz", "Texturas", "giz", 34, 0.3f, [](BrushSettings& b) { b.angleJitter = 1.f; },
               "Carimbo de giz seco.");
    l << stamp("flippad.t.grafite", "Textura de grafite", "Texturas", "grafite", 20, 0.25f, [](BrushSettings& b) {
        b.angleJitter = 1.f;
        b.opacity = 0.85f;
    }, "Grão fino de grafite.");
    l << stamp("flippad.t.pastel", "Textura de pastel", "Texturas", "pastel", 36, 0.3f, [](BrushSettings& b) {
        b.angleJitter = 1.f;
        b.flow = 0.5f;
    }, "Pastel seco em carimbos.");
    l << stamp("flippad.t.ruido", "Ruído analógico", "Texturas", "ruido", 48, 0.4f, [](BrushSettings& b) {
        b.angleJitter = 1.f;
        b.scatter = 0.5f;
    }, "Pontinhos de ruído, como filme ou fotocópia.");
    l << stamp("flippad.t.papel", "Fibras de papel", "Texturas", "papel", 60, 0.5f, [](BrushSettings& b) {
        b.angleJitter = 1.f;
        b.opacity = 0.5f;
    }, "Fibras de papel para fundos.");
    l << stamp("flippad.t.riscos", "Riscos", "Texturas", "riscos", 40, 0.5f, [](BrushSettings& b) {
        b.followPath = true;
        b.angleJitter = 0.1f;
    }, "Riscos e arranhões que seguem o traço.");
    l << stamp("flippad.t.grunge", "Grunge", "Texturas", "grunge", 50, 0.6f, [](BrushSettings& b) {
        b.angleJitter = 1.f;
        b.sizeJitter = 0.5f;
        b.scatter = 0.5f;
    }, "Manchas e sujeira.");
    // Natureza (elementos) ---------------------------------------------------------------------------------------------
    l << stamp("flippad.n.grama", "Grama", "Natureza", "grama", 36, 0.5f, [](BrushSettings& b) {
        b.scatter = 0.3f;
        b.sizeJitter = 0.4f;
        b.angleJitter = 0.04f;
    }, "Tufos de grama ao longo do traço.");
    l << stamp("flippad.n.folhas", "Folhas", "Natureza", "folha", 24, 0.8f, [](BrushSettings& b) {
        b.scatter = 1.f;
        b.angleJitter = 1.f;
        b.sizeJitter = 0.5f;
    }, "Folhas soltas, giradas ao acaso.");
    l << stamp("flippad.n.arvores", "Árvores", "Natureza", "arvore", 60, 1.1f, [](BrushSettings& b) {
        b.sizeJitter = 0.4f;
        b.scatter = 0.3f;
    }, "Uma fileira de árvores de tamanhos diferentes.");
    l << stamp("flippad.n.flores", "Flores", "Natureza", "flor", 26, 1.f, [](BrushSettings& b) {
        b.angleJitter = 1.f;
        b.sizeJitter = 0.5f;
        b.scatter = 0.6f;
    }, "Florzinhas espalhadas.");
    l << stamp("flippad.n.arbustos", "Arbustos", "Natureza", "arbusto", 44, 0.6f, [](BrushSettings& b) { b.sizeJitter = 0.3f; },
               "Moitas que se juntam numa cerca viva.");
    l << stamp("flippad.n.nuvens", "Nuvens", "Natureza", "nuvem", 70, 0.5f, [](BrushSettings& b) {
        b.sizeJitter = 0.4f;
        b.opacityJitter = 0.3f;
        b.scatter = 0.3f;
    }, "Nuvens fofas.");
    l << stamp("flippad.n.pedras", "Pedras", "Natureza", "pedra", 30, 1.f, [](BrushSettings& b) {
        b.angleJitter = 0.3f;
        b.sizeJitter = 0.6f;
        b.scatter = 0.4f;
    }, "Pedras e cascalho.");
    l << stamp("flippad.n.plantas", "Plantas", "Natureza", "planta", 46, 0.9f, [](BrushSettings& b) { b.sizeJitter = 0.4f; },
               "Mudas com folhas dos dois lados.");
    l << stamp("flippad.n.galhos", "Galhos", "Natureza", "galho", 50, 1.f, [](BrushSettings& b) {
        b.angleJitter = 0.4f;
        b.sizeJitter = 0.5f;
    }, "Galhos que se dividem.");
    // Cenários (elementos) ---------------------------------------------------------------------------------------------
    l << stamp("flippad.c.predios", "Prédios", "Cenários", "predio", 70, 1.05f, [](BrushSettings& b) { b.sizeJitter = 0.5f; },
               "Uma rua de prédios.");
    l << stamp("flippad.c.casas", "Casas", "Cenários", "casa", 50, 1.1f, [](BrushSettings& b) { b.sizeJitter = 0.3f; },
               "Casinhas lado a lado.");
    l << stamp("flippad.c.janelas", "Janelas", "Cenários", "janela", 28, 1.15f, [](BrushSettings&) {}, "Janelas em fileira.");
    l << stamp("flippad.c.cerca", "Cerca", "Cenários", "cerca", 40, 0.95f, [](BrushSettings& b) { b.followPath = true; },
               "Cerca de madeira que segue o caminho.");
    l << stamp("flippad.c.postes", "Postes", "Cenários", "poste", 60, 2.f, [](BrushSettings&) {}, "Postes de rua espaçados.");
    l << stamp("flippad.c.montanhas", "Montanhas", "Cenários", "montanha", 80, 0.7f, [](BrushSettings& b) { b.sizeJitter = 0.5f; },
               "Uma serra no horizonte.");
    l << stamp("flippad.c.estrelas", "Estrelas", "Cenários", "estrela", 20, 1.5f, [](BrushSettings& b) {
        b.scatter = 1.5f;
        b.sizeJitter = 0.7f;
        b.angleJitter = 0.3f;
    }, "Céu estrelado.");
    l << stamp("flippad.c.ornamento", "Ornamento", "Cenários", "ornamento", 36, 1.f, [](BrushSettings& b) { b.followPath = true; },
               "Arabescos decorativos em sequência.");
    // Elementos repetidos ----------------------------------------------------------------------------------------------
    l << stamp("flippad.e.corrente", "Corrente", "Elementos", "corrente", 22, 0.7f, [](BrushSettings& b) {
        b.followPath = true;
        b.roundness = 1.f;
    }, "Elos alinhados ao caminho.");
    l << stamp("flippad.e.escamas", "Escamas", "Elementos", "escama", 22, 0.45f, [](BrushSettings& b) { b.followPath = true; },
               "Escamas de peixe ou de dragão.");
    l << stamp("flippad.e.folhagem", "Folhagem", "Elementos", "folhagem", 30, 0.6f, [](BrushSettings& b) {
        b.scatter = 0.8f;
        b.angleJitter = 1.f;
    }, "Folhagem cheia.");
    l << stamp("flippad.e.estrelinhas", "Estrelinhas", "Elementos", "estrelinha", 16, 1.2f, [](BrushSettings& b) {
        b.scatter = 1.2f;
        b.sizeJitter = 0.7f;
    }, "Brilhos espalhados.");
    l << stamp("flippad.e.pontos", "Pontos", "Elementos", "ponto", 10, 1.2f, [](BrushSettings&) {}, "Pontilhado regular.");
    l << stamp("flippad.e.losangos", "Losangos", "Elementos", "losango", 18, 1.1f, [](BrushSettings& b) { b.followPath = true; },
               "Padrão decorativo de losangos.");
    // Linha viva (Animated Brushes) -------------------------------------------------------------------------------------
    l << living("flippad.v.estavel", "Linha estável", LineAnimation::Static, "Não se move: o traço fica igual em todos os quadros.");
    l << living("flippad.v.mao", "Feito à mão", LineAnimation::HandDrawn, "Pequenas irregularidades naturais, paradas no tempo.");
    l << living("flippad.v.boil", "Linha tremida (boil)", LineAnimation::LineBoil,
                "A vibração clássica do desenho animado: 3 variações que se repetem a cada 2 quadros.");
    l << living("flippad.v.organico", "Movimento orgânico", LineAnimation::Organic, "Variação maior e suave, para animações estilizadas.");
    l << living("flippad.v.custom", "Linha viva personalizada", LineAnimation::Custom, "Você escolhe cada parâmetro da variação.");
    // Mistura ---------------------------------------------------------------------------------------------------------
    l << make("flippad.dedo", "Dedo", "Mistura", K::Smudge, 26, 1, [](BrushSettings& b) {
        b.hardness = 0.5f;
        b.strength = 0.75f;
    }, 0.f, "Espalha a tinta como o dedo.");
    l << make("flippad.mistura-suave", "Mistura suave", "Mistura", K::Smudge, 60, 0.8f, [](BrushSettings& b) {
        b.hardness = 0.f;
        b.strength = 0.55f;
        b.spacing = 0.06f;
    }, 0.f, "Funde cores devagar.");
    l << make("flippad.arrasto", "Arrasto forte", "Mistura", K::Smudge, 16, 1, [](BrushSettings& b) {
        b.hardness = 0.9f;
        b.strength = 0.92f;
    }, 0.f, "Arrasta a cor para longe.");
    l << make("flippad.borrao-texturizado", "Borrão texturizado", "Mistura", K::Smudge, 30, 0.9f, [](BrushSettings& b) {
        b.shape = BrushShape::Grain;
        b.grain = 0.6f;
        b.hardness = 0.6f;
        b.strength = 0.7f;
    }, 0.f, "Mistura com grão de papel.");
    // coleções de fábrica (Papercraft...): logo depois dos principais, para não ficarem no fim da fila
    qsizetype at = 0;
    while (at < l.size() && l[at].category == QLatin1String("Principais"))
        ++at;
    for (const brushcollections::Collection& c : brushcollections::all())
        for (const BrushPreset& p : c.presets)
            l.insert(at++, p);
    return l;
}
// idiomas: fim

QStringList BrushLibrary::factoryFavorites()
{
    return {QStringLiteral("flippad.caneta"), QStringLiteral("flippad.redondo"), QStringLiteral("flippad.lapis"),
            QStringLiteral("flippad.tinta"), QStringLiteral("flippad.v.boil"), QStringLiteral("flippad.aerografo"),
            QStringLiteral("flippad.dedo")};
}

BrushLibrary::BrushLibrary()
    : presets_(factoryPresets())
{
    for (const QString& id : factoryFavorites())
        favorites_.insert(id);
}

QStringList BrushLibrary::categories() const
{
    QStringList out;
    for (const BrushPreset& p : presets_)
        if (p.category != kCustomCategory && !out.contains(p.category))
            out << p.category;
    for (const BrushPreset& p : presets_)
        if (p.category == kCustomCategory) {
            out << kCustomCategory;
            break;
        }
    return out;
}

QList<BrushPreset> BrushLibrary::inCategory(const QString& category) const
{
    QList<BrushPreset> out;
    for (const BrushPreset& p : presets_)
        if (p.category == category)
            out << p;
    return out;
}

QList<BrushPreset> BrushLibrary::favorites() const
{
    QList<BrushPreset> out;
    for (const BrushPreset& p : presets_)
        if (favorites_.contains(p.id))
            out << p;
    return out;
}

const BrushPreset* BrushLibrary::find(const QString& id) const
{
    for (const BrushPreset& p : presets_)
        if (p.id == id)
            return &p;
    return nullptr;
}

bool BrushLibrary::setFavorite(const QString& id, bool favorite)
{
    if (!find(id) || favorites_.contains(id) == favorite)
        return false;
    if (favorite)
        favorites_.insert(id);
    else
        favorites_.remove(id);
    return true;
}

bool BrushLibrary::update(const QString& id, const BrushSettings& settings, float stabilization)
{
    for (BrushPreset& p : presets_) {
        if (p.id != id)
            continue;
        BrushSettings s = settings;
        s.width = qBound(1.f, s.width, BrushSettings::kMaxUiWidth);
        s.opacity = qBound(0.f, s.opacity, 1.f);
        s.tool = ToolType::Brush;
        s.color = BrushSettings{}.color;
        if (p.kind == BrushPreset::Kind::Smudge)
            s.engine = BrushEngine::Dab;
        const float stab = qBound(0.f, stabilization, 1.f);
        if (p.settings == s && p.stabilization == stab)
            return false;
        p.settings = s;
        p.stabilization = stab;
        return true;
    }
    return false;
}

QString BrushLibrary::uniqueId(const QString& base) const
{
    QString id = base;
    while (id.isEmpty() || find(id))
        id = QStringLiteral("usuario.") + QUuid::createUuid().toString(QUuid::WithoutBraces).left(13);
    return id;
}

QString BrushLibrary::uniqueName(const QString& base) const
{
    const QString clean = base.trimmed().isEmpty() ? say("Pincel") : base.trimmed().left(60);
    const auto taken = [this](const QString& n) {
        for (const BrushPreset& p : presets_)
            if (p.name.compare(n, Qt::CaseInsensitive) == 0)
                return true;
        return false;
    };
    if (!taken(clean))
        return clean;
    for (int i = 2;; ++i)
        if (!taken(QStringLiteral("%1 (%2)").arg(clean).arg(i)))
            return QStringLiteral("%1 (%2)").arg(clean).arg(i);
}

QString BrushLibrary::createCustom(const QString& name, BrushPreset::Kind kind, const BrushSettings& settings, float stabilization)
{
    BrushPreset p;
    p.id = uniqueId(QString());
    p.name = uniqueName(name);
    p.category = kCustomCategory;
    p.kind = kind;
    p.builtin = false;
    presets_ << p;
    update(p.id, settings, stabilization);
    return p.id;
}

QString BrushLibrary::duplicate(const QString& id)
{
    const BrushPreset* source = find(id);
    if (!source)
        return {};
    BrushPreset p = *source;
    p.id = uniqueId(QString());
    p.name = uniqueName(say("%1 (cópia)").arg(source->builtin ? say(source->name.toUtf8().constData()) : source->name));
    p.category = kCustomCategory;
    p.builtin = false;
    presets_ << p;
    return p.id;
}

bool BrushLibrary::isModified(const QString& id) const
{
    const BrushPreset* p = find(id);
    if (!p || !p->builtin)
        return false;
    for (const BrushPreset& f : factoryPresets())
        if (f.id == id)
            return f.settings != p->settings || f.stabilization != p->stabilization;
    return false;
}

bool BrushLibrary::resetPreset(const QString& id)
{
    for (BrushPreset& p : presets_) {
        if (p.id != id || !p.builtin)
            continue;
        for (const BrushPreset& f : factoryPresets())
            if (f.id == id) {
                if (f.settings == p.settings && f.stabilization == p.stabilization)
                    return false;
                p.settings = f.settings;
                p.stabilization = f.stabilization;
                return true;
            }
    }
    return false;
}

bool BrushLibrary::setTip(const QString& id, const QString& tip, const QByteArray& tipData)
{
    for (BrushPreset& p : presets_) {
        if (p.id != id || p.kind != BrushPreset::Kind::Paint)
            continue;
        if (p.settings.tip == tip && p.tipData == tipData)
            return false;
        p.settings.tip = tip;
        p.tipData = tipData;
        return true;
    }
    return false;
}

QList<BrushPreset> BrushLibrary::search(const QString& text) const
{
    // sem acento e sem maiúsculas: "aquarela" acha "Aquarela", "pastel" acha a descrição do giz
    const auto fold = [](const QString& s) {
        QString n = s.normalized(QString::NormalizationForm_D);
        n.remove(QRegularExpression(QStringLiteral("[\\x{0300}-\\x{036f}]")));
        return n.toCaseFolded();
    };
    const QString q = fold(text.trimmed());
    QList<BrushPreset> out;
    if (q.isEmpty())
        return out;
    // (também no idioma ligado: os nomes de fábrica aparecem traduzidos)
    const auto matches = [&](const QString& text) { return fold(text).contains(q) || fold(say(text.toUtf8().constData())).contains(q); };
    for (const BrushPreset& p : presets_)
        if (matches(p.name) || matches(p.category) || (!p.description.isEmpty() && matches(p.description)))
            out << p;
    return out;
}

QStringList BrushLibrary::collectionNames() const
{
    QStringList out;
    for (const Collection& c : collections_)
        out << c.name;
    return out;
}

QList<BrushPreset> BrushLibrary::inCollection(const QString& name) const
{
    QList<BrushPreset> out;
    for (const Collection& c : collections_)
        if (c.name == name)
            for (const QString& id : c.ids)
                if (const BrushPreset* p = find(id))
                    out << *p;
    return out;
}

QStringList BrushLibrary::collectionsOf(const QString& id) const
{
    QStringList out;
    for (const Collection& c : collections_)
        if (c.ids.contains(id))
            out << c.name;
    return out;
}

QString BrushLibrary::createCollection(const QString& name)
{
    QString clean = name.trimmed().left(40);
    if (clean.isEmpty())
        clean = say("Coleção");
    if (collections_.size() >= kMaxCollections)
        return {};
    QString unique = clean;
    for (int i = 2; collectionNames().contains(unique, Qt::CaseInsensitive) || categories().contains(unique, Qt::CaseInsensitive); ++i)
        unique = QStringLiteral("%1 (%2)").arg(clean).arg(i);
    collections_.append(Collection{unique, {}});
    return unique;
}

bool BrushLibrary::removeCollection(const QString& name)
{
    for (int i = 0; i < collections_.size(); ++i)
        if (collections_[i].name == name) {
            collections_.removeAt(i);
            return true;
        }
    return false;
}

bool BrushLibrary::setInCollection(const QString& collection, const QString& id, bool in)
{
    if (!find(id))
        return false;
    for (Collection& c : collections_) {
        if (c.name != collection)
            continue;
        if (c.ids.contains(id) == in)
            return false;
        if (in)
            c.ids << id;
        else
            c.ids.removeAll(id);
        return true;
    }
    return false;
}

bool BrushLibrary::rename(const QString& id, const QString& name)
{
    for (BrushPreset& p : presets_) {
        if (p.id != id || p.builtin)
            continue;
        const QString clean = name.trimmed().left(60);
        if (clean.isEmpty() || clean == p.name)
            return false;
        p.name = uniqueName(clean);
        return true;
    }
    return false;
}

bool BrushLibrary::remove(const QString& id)
{
    for (int i = 0; i < presets_.size(); ++i) {
        if (presets_[i].id == id && !presets_[i].builtin) {
            presets_.removeAt(i);
            favorites_.remove(id);
            for (Collection& c : collections_)
                c.ids.removeAll(id);
            return true;
        }
    }
    return false;
}

void BrushLibrary::restoreDefaults()
{
    QList<BrushPreset> custom;
    for (const BrushPreset& p : presets_)
        if (!p.builtin)
            custom << p;
    presets_ = factoryPresets() + custom;
    QSet<QString> keep;
    for (const QString& id : std::as_const(favorites_))
        if (!id.startsWith(QLatin1String("flippad.")))
            keep.insert(id); // favoritos entre os pincéis personalizados continuam
    favorites_ = keep;
    for (const QString& id : factoryFavorites())
        favorites_.insert(id);
}

QByteArray BrushLibrary::serialize(const QStringList& onlyIds, bool withState) const
{
    QJsonObject root;
    root["format"] = QStringLiteral("flippad-brushes");
    root["version"] = kFormatVersion;
    QJsonArray list;
    for (const BrushPreset& p : presets_) {
        if (!onlyIds.isEmpty() && !onlyIds.contains(p.id))
            continue;
        QJsonObject o = brushjson::toJson(p);
        if (withState)
            o["builtin"] = p.builtin;
        list.append(o);
    }
    root["presets"] = list;
    if (withState) {
        QJsonArray fav;
        for (const BrushPreset& p : presets_)
            if (favorites_.contains(p.id))
                fav.append(p.id);
        root["favorites"] = fav;
        QJsonArray cols; // Mega Update, Parte 2: coleções do usuário (versões antigas ignoram o campo)
        for (const Collection& c : collections_) {
            QJsonObject o;
            o["name"] = c.name;
            o["ids"] = QJsonArray::fromStringList(c.ids);
            cols.append(o);
        }
        if (!cols.isEmpty())
            root["collections"] = cols;
    }
    return QJsonDocument(root).toJson(QJsonDocument::Indented);
}

static bool parseRoot(const QByteArray& data, QJsonObject* root, QString* error)
{
    if (data.size() > BrushLibrary::kMaxFileBytes) {
        *error = say("arquivo de pincéis grande demais");
        return false;
    }
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(data, &pe);
    if (pe.error != QJsonParseError::NoError || !doc.isObject()) {
        *error = say("não é um arquivo de pincéis do FlipPad (JSON inválido)");
        return false;
    }
    *root = doc.object();
    if (root->value(QLatin1String("format")).toString() != QLatin1String("flippad-brushes")) {
        *error = say("não é um arquivo de pincéis do FlipPad (campo \"format\")");
        return false;
    }
    const QJsonValue v = root->value(QLatin1String("version"));
    if (!v.isDouble() || v.toDouble() != std::floor(v.toDouble()) || v.toInt() < 1) {
        *error = say("versão inválida");
        return false;
    }
    if (v.toInt() > BrushLibrary::kFormatVersion) {
        *error = say("o arquivo foi criado por uma versão mais nova do FlipPad (pincéis versão %1)").arg(v.toInt());
        return false;
    }
    const QJsonArray list = root->value(QLatin1String("presets")).toArray();
    if (!root->value(QLatin1String("presets")).isArray() || list.size() > BrushLibrary::kMaxPresetsPerFile) {
        *error = say("lista de pincéis ausente ou grande demais");
        return false;
    }
    return true;
}

bool BrushLibrary::load(const QByteArray& data, QString* error)
{
    QString why;
    QJsonObject root;
    if (!parseRoot(data, &root, &why)) {
        if (error)
            *error = why;
        return false;
    }
    QList<BrushPreset> loaded = factoryPresets(); // os padrões sempre existem (e podem ter sido ajustados)
    for (const QJsonValue& v : root.value(QLatin1String("presets")).toArray()) {
        const std::optional<BrushPreset> p = brushjson::fromJson(v.toObject(), &why);
        if (!p) {
            if (error)
                *error = why;
            return false;
        }
        bool replaced = false;
        for (BrushPreset& f : loaded) {
            if (f.id == p->id && f.builtin) { // ajustes do usuário sobre um padrão (incluindo uma ponta trocada)
                f.settings = p->settings;
                f.stabilization = p->stabilization;
                f.tipData = p->tipData;
                replaced = true;
            }
        }
        if (!replaced) {
            BrushPreset custom = *p;
            custom.builtin = false;
            if (custom.id.startsWith(QLatin1String("flippad.")))
                continue; // padrão que não existe mais: ignora
            bool duplicate = false; // arquivo editado à mão com o mesmo id duas vezes: vale o primeiro
            for (const BrushPreset& q : std::as_const(loaded))
                duplicate = duplicate || q.id == custom.id;
            if (duplicate)
                continue;
            loaded << custom;
        }
    }
    presets_ = loaded;
    favorites_.clear();
    for (const QJsonValue& v : root.value(QLatin1String("favorites")).toArray())
        if (find(v.toString()))
            favorites_.insert(v.toString());
    if (!root.contains(QLatin1String("favorites")))
        for (const QString& id : factoryFavorites())
            favorites_.insert(id);
    collections_.clear();
    for (const QJsonValue& v : root.value(QLatin1String("collections")).toArray()) {
        const QJsonObject o = v.toObject();
        const QString name = o.value(QLatin1String("name")).toString().trimmed().left(40);
        if (name.isEmpty() || collectionNames().contains(name) || collections_.size() >= kMaxCollections)
            continue;
        Collection c{name, {}};
        for (const QJsonValue& id : o.value(QLatin1String("ids")).toArray())
            if (find(id.toString()) && !c.ids.contains(id.toString()))
                c.ids << id.toString();
        collections_.append(c);
    }
    return true;
}

bool BrushLibrary::saveFile(const QString& path, QString* error) const
{
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly) || f.write(serialize()) < 0 || !f.commit()) {
        if (error)
            *error = say("não foi possível gravar %1: %2").arg(path, f.errorString());
        return false;
    }
    return true;
}

bool BrushLibrary::loadFile(const QString& path, QString* error)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error)
            *error = say("não foi possível abrir %1").arg(path);
        return false;
    }
    return load(f.read(kMaxFileBytes + 1), error);
}

bool BrushLibrary::exportFile(const QString& path, const QStringList& ids, QString* error) const
{
    if (ids.isEmpty()) {
        if (error)
            *error = say("nenhum pincel para exportar");
        return false;
    }
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly) || f.write(serialize(ids, false)) < 0 || !f.commit()) {
        if (error)
            *error = say("não foi possível gravar %1: %2").arg(path, f.errorString());
        return false;
    }
    return true;
}

QStringList BrushLibrary::importData(const QByteArray& data, QString* error)
{
    QString why;
    QJsonObject root;
    if (!parseRoot(data, &root, &why)) {
        if (error)
            *error = why;
        return {};
    }
    QList<BrushPreset> incoming;
    for (const QJsonValue& v : root.value(QLatin1String("presets")).toArray()) {
        std::optional<BrushPreset> p = brushjson::fromJson(v.toObject(), &why);
        if (!p) { // tudo ou nada: um pincel inválido recusa o arquivo
            if (error)
                *error = say("pincel inválido no arquivo: %1").arg(why);
            return {};
        }
        incoming << *p;
    }
    if (incoming.isEmpty()) {
        if (error)
            *error = say("o arquivo não tem pincéis");
        return {};
    }
    QStringList created;
    for (BrushPreset p : incoming) {
        p.id = uniqueId(p.id.startsWith(QLatin1String("flippad.")) ? QString() : p.id);
        p.name = uniqueName(p.name);
        p.category = kCustomCategory;
        p.builtin = false;
        presets_ << p;
        created << p.id;
    }
    return created;
}

QStringList BrushLibrary::importFile(const QString& path, QString* error)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error)
            *error = say("não foi possível abrir %1").arg(QFileInfo(path).fileName());
        return {};
    }
    return importData(f.read(kMaxFileBytes + 1), error);
}

} // namespace flippad
