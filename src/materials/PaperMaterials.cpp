#include "materials/Material.h"

// OS MATERIAIS DA COLEÇÃO PAPERCRAFT (dez/2026): papel, papelão, cartolina e papel amassado. Cada um é uma ficha: a
// superfície (o que `build` desenha no ladrilho), a borda da peça e os controles que fazem sentido para ele.
namespace flippad::materials {

namespace {

// ------------------------------------------------------------------------------------------------- superfícies
// A folha de caderno de desenho: manchas largas quase invisíveis, grão médio e fibras compridas.
void sheetSurface(TileBuilder& b)
{
    b.noise(b.tone, 128, 0.30);
    b.noise(b.tone, 46, 0.22);
    b.noise(b.tone, 17, 0.14);
    b.speckle(b.grain, 0.35);
    b.noise(b.grain, 3.0, 0.45);
    b.fibers(b.fiber, 520, 6, 22, 1.0, 0.85, 0.45, 1.0);
    b.noise(b.height, 9.0, 0.22);
    b.noise(b.height, 3.4, 0.20);
}

// Papel artesanal: grão grosso como o de aquarela, com ciscos presos na massa.
void roughSurface(TileBuilder& b)
{
    b.noise(b.tone, 90, 0.34);
    b.noise(b.tone, 28, 0.26);
    b.noise(b.tone, 9, 0.16);
    b.speckle(b.grain, 0.5);
    b.noise(b.grain, 2.6, 0.5);
    b.fibers(b.fiber, 300, 5, 26, 1.5, 1.0, 0.6, 1.0);
    b.fibers(b.fiber, 420, 1.5, 4, 1.8, 0.9, 0.75, 1.0); // ciscos
    b.noise(b.height, 14, 1.0);
    b.noise(b.height, 8.0, 0.95);
    b.noise(b.height, 4.2, 0.50);
}

// Papel de seda ou sulfite: quase liso.
void fineSurface(TileBuilder& b)
{
    b.noise(b.tone, 150, 0.20);
    b.noise(b.tone, 40, 0.10);
    b.speckle(b.grain, 0.22);
    b.noise(b.grain, 2.2, 0.28);
    b.fibers(b.fiber, 380, 5, 16, 0.7, 0.5, 0.35, 1.0);
    b.noise(b.height, 4.0, 0.14);
}

// A capa parda do papelão: nervuras quase apagadas das ondas por baixo, fibras claras e escuras.
void kraftSurface(TileBuilder& b)
{
    b.noise(b.tone, 110, 0.26);
    b.noise(b.tone, 64, 16, 0.14); // manchas deitadas, no sentido da massa
    b.noise(b.tone, 22, 7, 0.09);
    b.flutes(b.tone, 24, 0.08, 0.5);
    b.speckle(b.grain, 0.42);
    b.noise(b.grain, 6, 2.2, 0.5);
    b.fibers(b.fiber, 1000, 3, 13, 1.0, 0.85, 0.5, 0.55);
    b.fibers(b.fiber, 420, 1.5, 4, 1.4, 1.0, 0.7, 1.0);
    b.flutes(b.height, 24, 0.42, 0.5);
    b.noise(b.height, 8, 5, 0.34);
}

// O miolo à mostra: ondas fundas, com o vale na sombra.
void corrugatedSurface(TileBuilder& b)
{
    b.noise(b.tone, 100, 0.16);
    b.noise(b.tone, 40, 6, 0.12);
    b.flutes(b.tone, 22, 0.36, 0.35);
    b.speckle(b.grain, 0.38);
    b.noise(b.grain, 9, 2.4, 0.45);
    b.fibers(b.fiber, 620, 6, 22, 1.0, 0.8, 0.5, 0.10);
    b.flutes(b.height, 22, 4.0, 0.35);
    b.noise(b.height, 7, 4, 0.35);
}

// Papelão usado: a capa arrancada em alguns pontos deixa ver a onda, com a beirada clara do rasgo.
void wornSurface(TileBuilder& b)
{
    TileBuilder::Field patch(b.tone.size(), 0.f), waves(b.tone.size(), 0.f), deep(b.tone.size(), 0.f);
    b.noise(patch, 74, 0.75);
    b.noise(patch, 26, 0.38);
    b.noise(patch, 8, 0.20);
    b.flutes(waves, 24, 1.0, 0.45);
    b.flutes(deep, 24, 2.8, 0.45);
    b.noise(b.tone, 110, 0.24);
    b.noise(b.tone, 50, 12, 0.24);
    b.noise(b.height, 12, 7, 0.75);
    b.noise(b.height, 4, 0.42);
    for (size_t i = 0; i < patch.size(); ++i) {
        const float open = std::clamp((patch[i] - 0.34f) * 9.f, 0.f, 1.f);      // capa arrancada
        const float lip = std::exp(-std::abs(patch[i] - 0.34f) * 26.f);         // a beirada do rasgo
        b.tone[i] += -0.30f * open + 0.26f * waves[i] * open + 0.62f * lip;
        b.height[i] += deep[i] * open - 2.2f * open;
    }
    b.speckle(b.grain, 0.55);
    b.noise(b.grain, 5, 2.2, 0.5);
    b.fibers(b.fiber, 950, 4, 20, 1.1, 1.0, 0.5, 0.35);
}

// Cartolina: lisa e firme, com um grão de feltro bem fino.
void cardSurface(TileBuilder& b)
{
    b.noise(b.tone, 140, 0.22);
    b.noise(b.tone, 44, 0.12);
    b.speckle(b.grain, 0.30);
    b.noise(b.grain, 2.8, 0.38);
    b.fibers(b.fiber, 300, 3, 10, 0.8, 0.55, 0.4, 1.0);
    b.noise(b.height, 9.0, 0.07);
    b.noise(b.height, 2.6, 0.12);
}

// Amassado e aberto de novo: faces planas de vários tamanhos.
void crumpledSurface(TileBuilder& b)
{
    b.noise(b.tone, 130, 0.14);
    b.noise(b.tone, 30, 0.10);
    b.facets(104, 0.34, 0.55, 12);
    b.facets(52, 0.42, 0.42, 7);
    b.facets(25, 0.26, 0.16, 4);
    b.noise(b.creaseHeight, 70, 7.0);
    b.speckle(b.grain, 0.32);
    b.noise(b.grain, 3.0, 0.38);
    b.fibers(b.fiber, 420, 5, 18, 0.9, 0.7, 0.45, 1.0);
    b.noise(b.height, 5.0, 0.28);
}

// Rugas: cristas finas e irregulares, como papel que molhou e secou.
void wrinkledSurface(TileBuilder& b)
{
    b.noise(b.tone, 120, 0.18);
    b.noise(b.tone, 34, 0.12);
    TileBuilder::Field ridge(b.tone.size(), 0.f);
    b.ridges(ridge, 86, 0.60, 9.0, 34);
    b.ridges(ridge, 44, 0.42, 9.0, 18);
    b.ridges(ridge, 21, 0.20, 8.0, 9);
    for (size_t i = 0; i < ridge.size(); ++i) {
        b.creaseHeight[i] += 6.5f * ridge[i];
        b.tone[i] += 0.14f * ridge[i];
    }
    b.speckle(b.grain, 0.32);
    b.noise(b.grain, 3.0, 0.4);
    b.fibers(b.fiber, 420, 5, 18, 0.9, 0.7, 0.45, 1.0);
    b.noise(b.height, 5.0, 0.28);
}

// Dobrado em partes iguais, como um mapa.
void foldedSurface(TileBuilder& b)
{
    b.noise(b.tone, 130, 0.18);
    b.noise(b.tone, 38, 0.12);
    b.foldGrid(4, 4, 0.52, 2.6, 0.9, 2.6);
    b.speckle(b.grain, 0.30);
    b.noise(b.grain, 3.0, 0.38);
    b.fibers(b.fiber, 420, 5, 18, 0.9, 0.7, 0.45, 1.0);
    b.noise(b.height, 5.0, 0.28);
}

// Vincado: riscos de pressão (dobradeira, régua) em várias direções.
void creasedSurface(TileBuilder& b)
{
    b.noise(b.tone, 130, 0.18);
    b.noise(b.tone, 38, 0.12);
    b.pressedLines(20, 2.4, -2.7, 120, 340, 0.16);
    b.pressedLines(44, 1.5, -1.5, 40, 150, 0.12);
    b.speckle(b.grain, 0.30);
    b.noise(b.grain, 3.0, 0.38);
    b.fibers(b.fiber, 420, 5, 18, 0.9, 0.7, 0.45, 1.0);
    b.noise(b.height, 5.0, 0.28);
}

// ------------------------------------------------------------------------------------------------- fichas
MaterialSettings look(float texture, float grain, float fibers, float edge, float crease, float relief, float shadow, float variation)
{
    MaterialSettings s;
    s.texture = texture;
    s.grain = grain;
    s.fibers = fibers;
    s.edge = edge;
    s.crease = crease;
    s.relief = relief;
    s.shadow = shadow;
    s.variation = variation;
    return s;
}

constexpr quint32 kSurface = ControlTexture | ControlGrain | ControlFibers | ControlScale | ControlRelief | ControlShadow | ControlVariation;
const QColor kPaperWhite(0xF7, 0xF0, 0xE0);
const QColor kKraft(0xC6, 0x9A, 0x62);

// idiomas: textos desta tabela
Material paper(const char* id, const QString& name, const QString& description, MaterialSettings defaults, void (*build)(TileBuilder&))
{
    Material m;
    m.id = QStringLiteral("flippad.mat.%1@1").arg(QLatin1String(id));
    m.name = name;
    m.family = QStringLiteral("Papel");
    m.description = description;
    m.natural = kPaperWhite;
    m.controls = kSurface | ControlEdge;
    m.defaults = std::move(defaults);
    m.defaults.id = m.id;
    m.build = build;
    m.thickness = 2.6;
    m.brush.size = 48;
    return m;
}
// idiomas: fim

} // namespace

// idiomas: textos desta tabela
QList<Material> paperMaterials()
{
    QList<Material> out;

    // ---- papel
    Material m = paper("papel", QStringLiteral("Papel"), QStringLiteral("Folha de papel de desenho, com fibras e grão leves."),
                       look(0.50f, 0.45f, 0.40f, 0.25f, 0.f, 0.50f, 0.45f, 0.20f), sheetSurface);
    out << m;

    m = paper("papel-rustico", QStringLiteral("Papel rústico"), QStringLiteral("Papel artesanal, de superfície irregular e com ciscos na massa."),
              look(0.65f, 0.55f, 0.55f, 0.50f, 0.f, 0.70f, 0.45f, 0.25f), roughSurface);
    m.edgeReach = 3.0;
    m.thickness = 3.2;
    out << m;

    m = paper("papel-fino", QStringLiteral("Papel fino"), QStringLiteral("Papel de textura fina, leve e um pouco transparente."),
              look(0.40f, 0.35f, 0.35f, 0.12f, 0.f, 0.35f, 0.30f, 0.15f), fineSurface);
    m.natural = QColor(0xFB, 0xF8, 0xEF);
    m.thickness = 1.2;
    m.translucent = 0.14;
    out << m;

    m = paper("papel-rasgado", QStringLiteral("Papel rasgado"), QStringLiteral("Bordas rasgadas à mão, com o miolo claro do papel à mostra."),
              look(0.50f, 0.45f, 0.45f, 0.65f, 0.f, 0.50f, 0.50f, 0.20f), sheetSurface);
    m.edge = EdgeKind::Torn;
    m.edgeReach = 9.0;
    m.thickness = 2.2;
    m.brush.size = 60;
    out << m;

    // ---- papelão
    m = paper("papelao", QStringLiteral("Papelão"), QStringLiteral("Papelão pardo, com a onda aparecendo na lateral."),
              look(0.60f, 0.50f, 0.55f, 0.25f, 0.f, 0.60f, 0.55f, 0.20f), kraftSurface);
    m.family = QStringLiteral("Papelão");
    m.thickCore = true;
    m.natural = kKraft;
    m.controls |= ControlAngle;
    m.edge = EdgeKind::Corrugated;
    m.edgeReach = 1.6;
    m.thickness = 7.5;
    m.wallShade = 0.74;
    m.brush.size = 60;
    out << m;

    m = paper("papelao-ondulado", QStringLiteral("Papelão ondulado"), QStringLiteral("O miolo do papelão à mostra: ondas em relevo."),
              look(0.70f, 0.45f, 0.45f, 0.25f, 0.f, 0.75f, 0.55f, 0.20f), corrugatedSurface);
    m.family = QStringLiteral("Papelão");
    m.thickCore = true;
    m.natural = QColor(0xCB, 0xA0, 0x68);
    m.controls |= ControlAngle;
    m.edge = EdgeKind::Corrugated;
    m.edgeReach = 1.6;
    m.thickness = 6.0;
    m.wallShade = 0.70;
    m.brush.size = 64;
    out << m;

    m = paper("papelao-bruto", QStringLiteral("Papelão bruto"), QStringLiteral("Papelão grosso e gasto, com a capa arrancada em alguns pontos."),
              look(0.75f, 0.60f, 0.65f, 0.60f, 0.f, 0.75f, 0.60f, 0.25f), wornSurface);
    m.family = QStringLiteral("Papelão");
    m.thickCore = true;
    m.natural = QColor(0xB9, 0x8C, 0x57);
    m.controls |= ControlAngle;
    m.edge = EdgeKind::Corrugated;
    m.edgeReach = 5.0;
    m.thickness = 8.5;
    m.wallShade = 0.70;
    m.brush.size = 66;
    out << m;

    m = paper("borda-de-papelao", QStringLiteral("Borda de papelão"), QStringLiteral("A lateral cortada do papelão: capa, ondas e capa ao longo do traço."),
              look(0.55f, 0.50f, 0.40f, 0.20f, 0.f, 0.65f, 0.50f, 0.15f), kraftSurface);
    m.family = QStringLiteral("Papelão");
    m.thickCore = true;
    m.natural = QColor(0xC9, 0x9F, 0x68);
    m.edge = EdgeKind::Section;
    m.edgeReach = 1.4;
    m.thickness = 2.5;
    m.brush = {24, 0.045f, 0.f, 0.35f, true, false}; // espessura constante, como a chapa de onde ela foi cortada
    out << m;

    // ---- cartolina
    m = paper("cartolina", QStringLiteral("Cartolina"), QStringLiteral("Cartolina lisa e firme, com recorte limpo e espessura à vista."),
              look(0.40f, 0.35f, 0.25f, 0.12f, 0.f, 0.55f, 0.50f, 0.15f), cardSurface);
    m.family = QStringLiteral("Cartolina");
    m.natural = QColor(0xF3, 0xE7, 0xCD);
    m.edgeReach = 1.4;
    m.thickness = 4.0;
    m.wallShade = 0.76;
    out << m;

    m = paper("cartolina-colorida", QStringLiteral("Cartolina colorida"), QStringLiteral("Cartolina tingida: cor viva e o miolo mais claro na quina do corte."),
              look(0.50f, 0.40f, 0.35f, 0.15f, 0.f, 0.60f, 0.50f, 0.25f), cardSurface);
    m.family = QStringLiteral("Cartolina");
    m.natural = QColor(0xE4, 0x6A, 0x4F);
    m.edgeReach = 1.4;
    m.thickness = 3.6;
    m.wallShade = 0.84;
    out << m;

    m = paper("cartolina-em-camadas", QStringLiteral("Cartolina em camadas"), QStringLiteral("Várias cartolinas empilhadas, cada uma menor que a de baixo."),
              look(0.40f, 0.35f, 0.25f, 0.25f, 0.f, 0.60f, 0.55f, 0.15f), cardSurface);
    m.family = QStringLiteral("Cartolina");
    m.natural = QColor(0x5B, 0xA8, 0xA0);
    m.controls |= ControlLayers;
    m.defaults.layers = 3;
    m.edge = EdgeKind::Layered;
    m.edgeReach = 2.4;
    m.thickness = 3.0;
    m.wallShade = 0.76;
    m.brush.size = 76;
    out << m;

    m = paper("recorte", QStringLiteral("Recorte"), QStringLiteral("Desenhe o contorno: a forma fechada vira uma peça recortada, com altura e sombra."),
              look(0.40f, 0.35f, 0.30f, 0.15f, 0.f, 0.60f, 0.65f, 0.20f), cardSurface);
    m.family = QStringLiteral("Cartolina");
    m.natural = QColor(0xF2, 0xC1, 0x4E);
    m.edgeReach = 1.6;
    m.thickness = 4.6;
    m.wallShade = 0.74;
    m.solid = true;
    m.brush = {6, 0.12f, 0.f, 0.35f, false, true};
    out << m;

    // ---- papel amassado
    const auto creased = [&](const char* id, const QString& name, const QString& description, float crease, void (*build)(TileBuilder&)) {
        Material c = paper(id, name, description, look(0.45f, 0.40f, 0.35f, 0.30f, crease, 0.50f, 0.50f, 0.20f), build);
        c.family = QStringLiteral("Papel amassado");
        c.controls |= ControlCrease | ControlAngle;
        c.edgeReach = 2.0;
        c.brush.size = 64;
        return c;
    };
    out << creased("papel-amassado", QStringLiteral("Papel amassado"), QStringLiteral("Papel amassado e aberto de novo: faces planas e quinas."), 0.70f, crumpledSurface);
    out << creased("papel-enrugado", QStringLiteral("Papel enrugado"), QStringLiteral("Vincos finos e rugas, como papel que molhou e secou."), 0.65f, wrinkledSurface);
    out << creased("papel-dobrado", QStringLiteral("Papel dobrado"), QStringLiteral("Marcas de dobras em partes iguais, com o papel gasto na quina."), 0.65f, foldedSurface);
    out << creased("papel-vincado", QStringLiteral("Papel vincado"), QStringLiteral("Linhas de pressão e vincos marcados no papel."), 0.70f, creasedSurface);
    return out;
}
// idiomas: fim

} // namespace flippad::materials
