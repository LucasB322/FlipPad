#include "app/SplashSceneItem.h"

#include <QQuickWindow>
#include <QSGNode>
#include <QSGSimpleTextureNode>
#include <QSGTexture>

#include <algorithm>
#include <array>
#include <vector>

namespace flippad {

namespace {

// A raiz guarda as texturas das peças (uma por peça) e um conjunto de nós reaproveitados quadro a quadro.
class SplashRoot : public QSGNode {
public:
    ~SplashRoot() override
    {
        for (QSGTexture* t : textures)
            delete t;
        delete blank;
    }
    void dropTextures()
    {
        for (QSGTexture*& t : textures) {
            delete t;
            t = nullptr;
        }
    }
    struct Sprite {
        QSGTransformNode* transform = nullptr;
        QSGOpacityNode* opacity = nullptr;
        QSGSimpleTextureNode* texture = nullptr;
    };
    std::array<QSGTexture*, brand::kSplashPieceCount> textures{};
    std::array<QRectF, brand::kSplashPieceCount> homes{};
    std::vector<Sprite> pool;
    QSGTexture* blank = nullptr; // 1x1 transparente: nenhum nó fica sem textura (o desenho por software não aceita)
    int layoutSerial = -1;
    qreal dpr = 0;
};

} // namespace

SplashSceneItem::SplashSceneItem(QQuickItem* parent) : QQuickItem(parent)
{
    setFlag(ItemHasContents, true);
}

void SplashSceneItem::setTime(qreal t)
{
    if (qFuzzyCompare(t, time_))
        return;
    time_ = t;
    emit changed();
    update();
}

void SplashSceneItem::setStyle(int style)
{
    style = std::clamp(style, 0, brand::kSplashStyleCount - 1);
    if (style == style_)
        return;
    style_ = style;
    emit changed();
    update();
}

void SplashSceneItem::setProgress(qreal p)
{
    if (qFuzzyCompare(p, progress_))
        return;
    progress_ = p;
    emit changed();
    update();
}

void SplashSceneItem::setFinale(qreal f)
{
    if (qFuzzyCompare(f, finale_))
        return;
    finale_ = f;
    emit changed();
    update();
}

void SplashSceneItem::geometryChange(const QRectF& newGeometry, const QRectF& oldGeometry)
{
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    if (newGeometry.size() != oldGeometry.size())
        relayout();
}

void SplashSceneItem::relayout()
{
    layout_ = brand::splashLayout(size());
    ++layoutSerial_;
    emit layoutChanged();
    update();
}

QSGNode* SplashSceneItem::updatePaintNode(QSGNode* old, UpdatePaintNodeData*)
{
    if (width() < 8 || height() < 8 || !window()) {
        delete old;
        return nullptr;
    }
    auto* root = static_cast<SplashRoot*>(old);
    if (!root) {
        root = new SplashRoot;
        QImage none(1, 1, QImage::Format_ARGB32_Premultiplied);
        none.fill(Qt::transparent);
        root->blank = window()->createTextureFromImage(none, QQuickWindow::TextureHasAlphaChannel);
    }
    const qreal dpr = window()->effectiveDevicePixelRatio();
    if (root->layoutSerial != layoutSerial_ || !qFuzzyCompare(root->dpr, dpr)) { // tela nova: as peças são pintadas de novo
        for (const SplashRoot::Sprite& s : root->pool)
            s.texture->setTexture(root->blank);
        root->dropTextures();
        for (int i = 0; i < brand::kSplashPieceCount; ++i)
            root->homes[size_t(i)] = brand::splashPieceRect(i, layout_);
        root->layoutSerial = layoutSerial_;
        root->dpr = dpr;
    }
    const std::vector<brand::SplashSprite> sprites = brand::splashSprites(layout_, time_, progress_, finale_, style_);
    while (root->pool.size() < sprites.size()) { // nós novos só quando o quadro tem mais peças que os anteriores
        SplashRoot::Sprite s;
        s.transform = new QSGTransformNode;
        s.opacity = new QSGOpacityNode;
        s.texture = new QSGSimpleTextureNode;
        s.texture->setFiltering(QSGTexture::Linear);
        s.texture->setTexture(root->blank);
        s.opacity->setOpacity(0);
        s.opacity->appendChildNode(s.texture);
        s.transform->appendChildNode(s.opacity);
        root->appendChildNode(s.transform);
        root->pool.push_back(s);
    }
    int shown = 0;
    for (size_t i = 0; i < root->pool.size(); ++i) {
        const SplashRoot::Sprite& node = root->pool[i];
        if (i >= sprites.size() || sprites[i].opacity <= 0.002) {
            node.opacity->setOpacity(0); // fica na árvore, mas o desenho pula (subárvore bloqueada)
            continue;
        }
        const brand::SplashSprite& sp = sprites[i];
        QSGTexture*& tex = root->textures[size_t(sp.piece)];
        if (!tex) { // a peça é pintada na primeira vez que aparece, e só
            tex = window()->createTextureFromImage(brand::renderSplashPiece(sp.piece, layout_, dpr), QQuickWindow::TextureHasAlphaChannel);
            ++texturesMade_;
        }
        if (node.texture->texture() != tex)
            node.texture->setTexture(tex);
        node.texture->setRect(root->homes[size_t(sp.piece)]);
        node.transform->setMatrix(QMatrix4x4(sp.transform)); // com a perspectiva das folhas que viram
        node.opacity->setOpacity(std::min(1.0, sp.opacity));
        ++shown;
    }
    spriteCount_ = shown;
    return root;
}

} // namespace flippad
