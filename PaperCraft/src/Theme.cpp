#include "Theme.h"

#include <QSet>
#include <QStringList>

#include <algorithm>
#include <cmath>

namespace flippad::papercraft {

namespace {

struct Swatches {
    QRgb papel, claro, contraste, noite;
};

// clang-format off
const Swatches kColors[Theme::ColorCount] = {
    {0xF4E6CF, 0xFFFAEE, 0xFFFFFF, 0x1D1914}, // cream
    {0xEAD9BC, 0xF5EAD2, 0xF0EBE0, 0x2B251D}, // creamDark
    {0xF6EBD7, 0xFFFBF1, 0xFFFFFF, 0x201B15}, // panel
    {0xD6C09C, 0xA98F66, 0x4A3F30, 0xA5916B}, // panelEdge
    {0xB09775, 0x8A6F49, 0x4A3F30, 0xA5916B}, // pencil
    {0x3A3128, 0x1F1811, 0x000000, 0xFFF3D6}, // ink
    {0x74634D, 0x54452F, 0x2E2820, 0xDCCBA6}, // inkSoft
    {0x4A86C5, 0x2C6DB2, 0x0A56A6, 0x6DB6FF}, // blue
    {0x2F66A6, 0x174C86, 0x04325F, 0xCFE6FF}, // blueDark
    {0xD3E4F5, 0xC9E1F8, 0xA9D2FB, 0x174A7C}, // blueSoft
    {0xFF9F1C, 0xD97A00, 0xA34B00, 0xFFB64D}, // orange
    {0xFFE3B0, 0xFFE0A6, 0xFFD58A, 0x6B4308}, // orangeSoft
    {0xFBF5E8, 0xFFFDF7, 0xFFFFFF, 0x2D271E}, // paper
    {0xCFE3F2, 0xB4D2E8, 0x8FB8D6, 0x3C5568}, // gridLine
    {0xD7E6F2, 0xC6DAEA, 0xA9C6DB, 0x3A4853}, // ruled
    {0xF2A59C, 0xE88A7F, 0xC6483B, 0xC46A60}, // margin
    {0xBE4431, 0xA92F1D, 0x9C1C0B, 0xFF9C8C}, // danger
    {0xD8BC93, 0xE4CDA9, 0xEDE3D0, 0x17130F}, // desk
    {0xBD9A6D, 0xCDAE83, 0xCDBFA4, 0x0E0B08}, // deskDark
    {0xFFC83D, 0xFFC83D, 0xFFC83D, 0xFFC83D}, // pencilYellow
    {0x9BD6A8, 0x9BD6A8, 0x9BD6A8, 0x4E9A62}, // mediaImage
    {0xF4A9C6, 0xF4A9C6, 0xF4A9C6, 0xB8628A}, // mediaVideo
    {0x2E5283, 0x173B6B, 0x06264F, 0xA9D0FF}, // iconInk
    {0xEAD4B1, 0xF1E0C2, 0xE9DFCB, 0x3A3226}, // tan
    {0xD3B88F, 0xD9C09A, 0xB9AA8C, 0x5A4D38}, // tanDark
    {0x5B5148, 0x3F372F, 0x1C1712, 0x0E0B08}, // khaki
    {0xFBF6EA, 0xFFFCF4, 0xFFFFFF, 0x1B1712}, // page
    {0xC8A378, 0xD3B289, 0xCDB894, 0x4A3B28}, // wood
    {0xA4805A, 0x8A673F, 0x4F3A1F, 0xA5916B}, // woodDark
    {0xE8A33A, 0xC97A0E, 0x9A5A00, 0xFFB64D}, // amber
    {0xD6942C, 0x9A5F00, 0x6E4300, 0xFFC766}, // iconFolder
    {0x3E73B2, 0x1F528F, 0x083B77, 0x9CCBFF}, // iconSave
    {0x4E965A, 0x2C6E39, 0x0E4F1C, 0x8FE39D}, // iconGreen
    {0xC4574A, 0xA23325, 0x86190B, 0xFF9C8C}, // iconRed
    {0x5D7895, 0x3C566F, 0x22384D, 0xBFD8EF}, // iconGear
    {0xEBA753, 0xF5C889, 0xFBE3BE, 0x2E2212}, // orangePaper
    {0xD9913C, 0xEBB36B, 0xF3D2A0, 0x22180B}, // orangePaperDark
    {0x231F20, 0x231F20, 0x000000, 0xF6E7C6}, // cutInk
    {0xF3EEDC, 0xFBF7EA, 0xFFFFFF, 0x2B251D}, // notebook
    {0xECC24F, 0xECC24F, 0xECC24F, 0xECC24F}, // starYellow
    {0xB8860B, 0x7A5600, 0x5C4000, 0xFFD166}, // starInk
    {0x9BD6A8, 0x9BD6A8, 0x9BD6A8, 0x4E9A62}, // softGreen
    {0xF4A9C6, 0xF4A9C6, 0xF4A9C6, 0xB8628A}, // pastelPink
    {0x8FC1F2, 0x8FC1F2, 0x8FC1F2, 0x4A86C5}, // skyBlue
    {0x3B76B8, 0x24609F, 0x0A4C94, 0x1D66B6}, // action
    {0x2A5A92, 0x174777, 0x04294F, 0x8FC4FF}, // actionEdge
    {0x4A2E12, 0x2B1905, 0x000000, 0xFFEBCB}, // textOnOrange
    {0x8FC1F2, 0x8FC1F2, 0x8FC1F2, 0x4A86C5}, // kindDrawing
    {0x9BD6A8, 0x9BD6A8, 0x9BD6A8, 0x4E9A62}, // kindImage
    {0xF4A9C6, 0xF4A9C6, 0xF4A9C6, 0xB8628A}, // kindVideo
    {0xF6C177, 0xF6C177, 0xF6C177, 0xB97C2C}, // kindAudio
    {0xC9B6F2, 0xC9B6F2, 0xC9B6F2, 0x8267BD}, // kindEffects
    {0xE9D5B1, 0xF6E9D0, 0xF4EDDF, 0x17130F}, // table
    {0xE0C596, 0xEFDCB9, 0xE8DDC6, 0x241E16}, // board
    {0xB48F5C, 0x94713F, 0x6B5636, 0x0E0B08}, // boardWall
    {0xC89D62, 0xDDBB88, 0xE3D3B4, 0x30281D}, // kraft
    {0xA57944, 0x8E652F, 0x6B4F28, 0x14100B}, // kraftWall
    {0x9F7546, 0xC19A67, 0xCDBB99, 0x120F0B}, // kraftFloor
    {0xD9C9A8, 0xC2AE86, 0x8C7D61, 0x6B5C43}, // cardWall
    {0x9DBDE0, 0x7BA3CC, 0x2F6DAC, 0x0E3560}, // blueWall
    {0x28568C, 0x1A4472, 0x04294F, 0x0E3560}, // actionWall
    {0x5B5148, 0x3F372F, 0x1C1712, 0x0E0B08}, // label
    {0x6B5A44, 0x4A3B29, 0x000000, 0xCDBB95}, // wire
};
// clang-format on

int g_look = 0; // 0 papel, 1 claro, 2 contraste, 3 noite
double g_textScale = 1;
bool g_reduceMotion = false;

QSet<Theme*>& alive()
{
    static QSet<Theme*> set;
    return set;
}

void tellAll()
{
    const QSet<Theme*> all = alive(); // (uma tela pode nascer ou morrer enquanto as outras se refazem)
    for (Theme* t : all)
        if (alive().contains(t))
            emit t->changed();
}

int lookFrom(const QString& name)
{
    const int i = int(QStringList{QStringLiteral("papel"), QStringLiteral("claro"), QStringLiteral("contraste"), QStringLiteral("noite")}.indexOf(name));
    return std::max(0, i);
}

QColor pick(int look, Theme::Color which)
{
    const Swatches& s = kColors[which];
    return QColor(look == 1 ? s.claro : look == 2 ? s.contraste : look == 3 ? s.noite : s.papel);
}

} // namespace

Theme::Theme(QObject* parent) : QObject(parent) { alive().insert(this); }
Theme::~Theme() { alive().remove(this); }

QColor Theme::color(Color which) { return pick(g_look, which); }
QColor Theme::colorIn(const QString& look, Color which) { return pick(lookFrom(look), which); }
int Theme::scaled(int px) { return int(std::lround(px * g_textScale)); }
bool Theme::night() const { return g_look == 3; }
bool Theme::contrast() const { return g_look >= 2; }
bool Theme::reduceMotion() const { return g_reduceMotion; }

void Theme::setLook(const QString& name, double textScale)
{
    const int look = lookFrom(name);
    if (look == g_look && qFuzzyCompare(textScale, g_textScale))
        return;
    g_look = look;
    g_textScale = textScale;
    tellAll();
}

void Theme::setReduceMotion(bool on)
{
    if (on == g_reduceMotion)
        return;
    g_reduceMotion = on;
    tellAll();
}

} // namespace flippad::papercraft
