#include "library/NewProject.h"

#include <QImage>
#include <QVariantMap>

#include "domain/Language.h"
#include "drawing/Paper.h"
#include "drawing/StrokeRenderer.h"

namespace flippad {

// idiomas: textos desta tabela
const QVector<FormatPreset>& formatPresets()
{
    static const QVector<FormatPreset> presets{
        {QStringLiteral("wide"), QStringLiteral("Wide Screen"), QStringLiteral("16:9"),
         {QSize(960, 540), QSize(1280, 720), QSize(1920, 1080), QSize(3840, 2160)},
         {QStringLiteral("Leve"), QStringLiteral("HD"), QStringLiteral("Full HD"), QStringLiteral("4K")}, 1},
        {QStringLiteral("ultrawide"), QStringLiteral("Ultrawide Screen"), QStringLiteral("21:9"),
         {QSize(1260, 540), QSize(1680, 720), QSize(2520, 1080), QSize(3360, 1440)},
         {QStringLiteral("Leve"), QStringLiteral("HD"), QStringLiteral("Full HD"), QStringLiteral("QHD")}, 1},
        {QStringLiteral("social"), QStringLiteral("Social"), QStringLiteral("9:16"),
         {QSize(540, 960), QSize(720, 1280), QSize(1080, 1920), QSize(2160, 3840)},
         {QStringLiteral("Leve"), QStringLiteral("HD"), QStringLiteral("Full HD"), QStringLiteral("4K")}, 1},
        {QStringLiteral("square"), QStringLiteral("Square"), QStringLiteral("1:1"),
         {QSize(540, 540), QSize(720, 720), QSize(1080, 1080), QSize(2048, 2048)},
         {QStringLiteral("Leve"), QStringLiteral("HD"), QStringLiteral("Full HD"), QStringLiteral("2K")}, 1},
    };
    return presets;
}
// idiomas: fim

const FormatPreset* findFormat(const QString& id)
{
    for (const FormatPreset& f : formatPresets())
        if (f.id == id)
            return &f;
    return nullptr;
}

// idiomas: textos desta tabela
const QVector<BackgroundPreset>& backgroundPresets()
{
    static const QVector<BackgroundPreset> presets{
        {QStringLiteral("papel"), QStringLiteral("Papel FlipPad"), paperColor(), false},
        {QStringLiteral("branco"), QStringLiteral("Branco"), QColor(0xFF, 0xFF, 0xFF), true},
        {QStringLiteral("creme"), QStringLiteral("Creme"), QColor(0xFB, 0xF1, 0xD9), true},
        {QStringLiteral("cinza"), QStringLiteral("Cinza"), QColor(0xD9, 0xDC, 0xE1), true},
        {QStringLiteral("noite"), QStringLiteral("Azul-noite"), QColor(0x1F, 0x2A, 0x4A), true},
        {QStringLiteral("preto"), QStringLiteral("Preto"), QColor(0x14, 0x14, 0x18), true},
    };
    return presets;
}
// idiomas: fim

std::unique_ptr<AnimationDocument> buildNewProject(const NewProjectSpec& spec, QString* error)
{
    const auto fail = [error](const QString& why) {
        if (error)
            *error = why;
        return std::unique_ptr<AnimationDocument>{};
    };
    if (spec.size.width() < AnimationSettings::kMinCanvasSide || spec.size.height() < AnimationSettings::kMinCanvasSide
        || spec.size.width() > AnimationSettings::kMaxCanvasSide || spec.size.height() > AnimationSettings::kMaxCanvasSide)
        return fail(say("Resolução fora do permitido (%1 a %2 px por lado).")
                        .arg(AnimationSettings::kMinCanvasSide).arg(AnimationSettings::kMaxCanvasSide));
    if (spec.fps < AnimationSettings::kMinFps || spec.fps > AnimationSettings::kMaxFps)
        return fail(say("Taxa de quadros fora do permitido (%1 a %2 fps).").arg(AnimationSettings::kMinFps).arg(AnimationSettings::kMaxFps));
    if (spec.frames < 1 || spec.frames > kNewProjectMaxFrames)
        return fail(say("A quantidade inicial de quadros vai de 1 a %1.").arg(kNewProjectMaxFrames));
    const BackgroundPreset* bg = nullptr;
    for (const BackgroundPreset& b : backgroundPresets())
        if (b.id == spec.background)
            bg = &b;
    if (!bg)
        return fail(say("Fundo desconhecido: %1").arg(spec.background));

    AnimationSettings settings;
    settings.canvasWidth = spec.size.width();
    settings.canvasHeight = spec.size.height();
    settings.framesPerSecond = spec.fps;
    auto doc = std::make_unique<AnimationDocument>(settings, spec.frames);
    if (bg->fill && doc->layerCount() > 0) {
        // o fundo é desenho de verdade na camada de baixo ("Fundo"), igual a um preenchimento feito com o balde
        QImage img(spec.size, QImage::Format_ARGB32_Premultiplied);
        img.fill(bg->color);
        Stroke s;
        s.id = doc->allocateStrokeId();
        s.brush.tool = ToolType::Fill;
        s.brush.engine = BrushEngine::Dab;
        s.brush.color = bg->color;
        s.patch = StrokeRenderer::makePatch(img, QPoint(0, 0), QRect(QPoint(0, 0), spec.size));
        const CelPtr cel = CelContent::create(doc->allocateContentId(), {s});
        const LayerId bottom = doc->layerAt(0).id;
        for (int f = 0; f < doc->frameCount(); ++f)
            doc->setCel(doc->frameAt(f).id(), bottom, cel); // o mesmo conteúdo em todos os quadros (só ponteiros)
    }
    // começa desenhando na camada dos personagens (a segunda de cima), como no projeto novo de sempre
    doc->setCurrentLayerIndex(std::max(0, doc->layerCount() - 2));
    doc->setCurrentIndex(0);
    if (error)
        error->clear();
    return doc;
}

QVariantList formatsForQml()
{
    QVariantList out;
    for (const FormatPreset& f : formatPresets()) {
        QVariantList sizes;
        for (int k = 0; k < f.sizes.size(); ++k)
            sizes.append(QVariantMap{{QStringLiteral("largura"), f.sizes[k].width()}, {QStringLiteral("altura"), f.sizes[k].height()},
                                     {QStringLiteral("rotulo"), say(f.labels.value(k).toUtf8().constData())},
                                     {QStringLiteral("texto"), QStringLiteral("%1 × %2").arg(f.sizes[k].width()).arg(f.sizes[k].height())}});
        out.append(QVariantMap{{QStringLiteral("id"), f.id}, {QStringLiteral("nome"), say(f.name.toUtf8().constData())}, {QStringLiteral("proporcao"), f.ratio},
                               {QStringLiteral("aspecto"), double(f.sizes.first().width()) / f.sizes.first().height()},
                               {QStringLiteral("resolucoes"), sizes}, {QStringLiteral("padrao"), f.defaultSize}});
    }
    return out;
}

QVariantList backgroundsForQml()
{
    QVariantList out;
    for (const BackgroundPreset& b : backgroundPresets())
        out.append(QVariantMap{{QStringLiteral("id"), b.id}, {QStringLiteral("nome"), say(b.name.toUtf8().constData())}, {QStringLiteral("cor"), b.color}});
    return out;
}

} // namespace flippad
