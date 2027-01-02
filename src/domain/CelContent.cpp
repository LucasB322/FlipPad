#include "domain/CelContent.h"
#include <functional>

#include <cstring>

#include <cmath>

#include <algorithm>
#include <utility>
#include "domain/MathConstants.h"

namespace flippad {

QRect CelContent::strokeBounds(const Stroke& s)
{
    if (!s.patch.isEmpty()) // mistura e preenchimento: exatamente o retângulo dos pixels guardados
        return s.patch.rect();
    if (s.isText())
        return s.text.canvasBounds();
    if (s.points.isEmpty())
        return {};
    float minX = s.points.first().x, maxX = minX, minY = s.points.first().y, maxY = minY;
    for (const StrokePoint& p : s.points) {
        minX = std::min(minX, p.x);
        maxX = std::max(maxX, p.x);
        minY = std::min(minY, p.y);
        maxY = std::max(maxY, p.y);
    }
    // raio máximo do pincel (pressão 1) + folga para as bordas suavizadas
    const double margin = s.brush.boundsMargin();
    return QRectF(QPointF(minX - margin, minY - margin), QPointF(maxX + margin, maxY + margin)).toAlignedRect();
}

void CelContent::noteAnimation(const Stroke& s)
{
    if (s.isAnimated() && !animations_.contains(s.brush.animation))
        animations_.append(s.brush.animation);
}

CelContent::Ptr CelContent::create(ContentId id, QList<Stroke> strokes)
{
    auto* c = new CelContent(id);
    c->count_ = strokes.size();
    for (const Stroke& s : strokes) {
        c->bounds_ = c->bounds_.united(strokeBounds(s));
        c->noteAnimation(s);
    }
    c->flat_ = std::move(strokes);
    c->ready_.store(true, std::memory_order_release);
    return Ptr(c);
}

CelContent::Ptr CelContent::withStroke(ContentId newId, Stroke stroke) const
{
    auto* c = new CelContent(newId);
    c->count_ = count_ + 1;
    c->bounds_ = bounds_.united(strokeBounds(stroke));
    c->animations_ = animations_;
    c->noteAnimation(stroke);
    c->hasLast_ = true;
    c->parentId_ = id_;
    if (depth_ + 1 >= kMaxChainDepth) { // compacta: este nó guarda a lista completa e solta o ancestral
        QList<Stroke> list = strokes();
        list.append(stroke);
        c->flat_ = std::move(list);
        c->ready_.store(true, std::memory_order_release);
        c->last_ = std::move(stroke);
        c->depth_ = 0;
    } else {
        c->last_ = std::move(stroke);
        c->parent_ = shared_from_this();
        c->depth_ = depth_ + 1;
    }
    return Ptr(c);
}

CelContent::Ptr CelContent::translated(ContentId newId, QPointF delta, const std::function<StrokeId()>& newStrokeId) const
{
    QList<Stroke> list = strokes(); // cópia (os traços são valores)
    for (Stroke& s : list) {
        if (newStrokeId)
            s.id = newStrokeId();
        for (StrokePoint& p : s.points) {
            p.x += float(delta.x());
            p.y += float(delta.y());
        }
        if (!s.patch.isEmpty()) // pixels prontos andam em passos inteiros (continuam exatos)
            s.patch.origin += QPoint(qRound(delta.x()), qRound(delta.y()));
        if (s.isText())
            s.text.transform = s.text.transform * QTransform::fromTranslate(delta.x(), delta.y());
    }
    return create(newId, std::move(list));
}

CelContent::Ptr CelContent::mirrored(ContentId newId, Qt::Orientation orientation, const QRect& stage,
                                     const std::function<StrokeId()>& newStrokeId) const
{
    const bool horizontal = orientation == Qt::Horizontal;
    // eixo: esq + dir (em coordenadas contínuas o quadro vai de left() a left()+width())
    const float axis2 = horizontal ? float(2 * stage.left() + stage.width()) : float(2 * stage.top() + stage.height());
    QList<Stroke> list = strokes();
    for (Stroke& s : list) {
        if (newStrokeId)
            s.id = newStrokeId();
        if (s.isText()) // o texto espelha junto (a transformação dele ganha a reflexão)
            s.text.transform = s.text.transform * (horizontal ? QTransform(-1, 0, 0, 1, axis2, 0) : QTransform(1, 0, 0, -1, 0, axis2));
        for (StrokePoint& p : s.points) {
            if (horizontal) {
                p.x = axis2 - p.x;
                p.tiltX = -p.tiltX;
            } else {
                p.y = axis2 - p.y;
                p.tiltY = -p.tiltY;
            }
        }
        // a direção de um pincel chanfrado é uma reta: espelhar em qualquer eixo leva o ângulo a para 180 - a
        if (s.brush.angle != 0.f) {
            float a = std::fmod(180.f - s.brush.angle, 180.f);
            s.brush.angle = a < 0.f ? a + 180.f : a;
        }
        if (s.brush.material.active() && s.brush.material.angle != 0.f) // a textura vira junto
            s.brush.material.angle = -s.brush.material.angle;
        if (!s.patch.isEmpty()) {
            // pixels de 4 bytes, linhas sem preenchimento (o formato do RasterPatch): inverte a ordem dos pixels de cada
            // linha (horizontal) ou a ordem das linhas (vertical); bytes exatos, sem passar por imagem
            const int w = s.patch.size.width(), h = s.patch.size.height();
            const QByteArray src = s.patch.pixels;
            QByteArray dst(src.size(), Qt::Uninitialized);
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x) {
                    const qsizetype from = (qsizetype(y) * w + x) * 4;
                    const qsizetype to = horizontal ? (qsizetype(y) * w + (w - 1 - x)) * 4 : (qsizetype(h - 1 - y) * w + x) * 4;
                    memcpy(dst.data() + to, src.constData() + from, 4);
                }
            s.patch.pixels = dst;
            if (horizontal)
                s.patch.origin.setX(2 * stage.left() + stage.width() - (s.patch.origin.x() + s.patch.size.width()));
            else
                s.patch.origin.setY(2 * stage.top() + stage.height() - (s.patch.origin.y() + s.patch.size.height()));
        }
    }
    return create(newId, std::move(list));
}

bool CelContent::isSimilarity(const QTransform& m, double* scale)
{
    if (m.isAffine() == false)
        return false;
    const double a = m.m11(), b = m.m12(), c = m.m21(), d = m.m22();
    const double s = std::sqrt(a * a + b * b);
    if (s < 1e-6 || !std::isfinite(s))
        return false;
    const double eps = 1e-6 * std::max(1.0, s);
    // rotação+escala: [a b; -b a]; com espelhamento: [a b; b -a]
    const bool rotation = std::abs(a - d) < eps && std::abs(b + c) < eps;
    const bool reflection = std::abs(a + d) < eps && std::abs(b - c) < eps;
    if (!rotation && !reflection)
        return false;
    if (scale)
        *scale = s;
    return true;
}

bool CelContent::movesPixelsExactly(const QTransform& m)
{
    double s = 0;
    if (!isSimilarity(m, &s) || std::abs(s - 1.0) > 1e-9)
        return false;
    const auto integral = [](double v) { return std::abs(v - std::round(v)) < 1e-6; };
    const auto unit = [](double v) { return std::abs(v) < 1e-9 || std::abs(std::abs(v) - 1.0) < 1e-9; };
    return unit(m.m11()) && unit(m.m12()) && unit(m.m21()) && unit(m.m22()) && integral(m.dx()) && integral(m.dy());
}

CelContent::Ptr CelContent::transformed(ContentId newId, const QTransform& m, const std::function<StrokeId()>& newStrokeId) const
{
    double scale = 1.0;
    if (!isSimilarity(m, &scale))
        return nullptr;
    QList<Stroke> list = strokes();
    const bool exactPixels = movesPixelsExactly(m);
    for (const Stroke& s : list)
        if (!s.patch.isEmpty() && !exactPixels)
            return nullptr;
    // parte linear sem a escala: rotação (det > 0) ou reflexão (det < 0)
    const double a = m.m11() / scale, b = m.m12() / scale, c = m.m21() / scale, d = m.m22() / scale;
    const auto mapDir = [&](double x, double y) { return QPointF(a * x + c * y, b * x + d * y); }; // QTransform: x' = m11 x + m21 y
    for (Stroke& s : list) {
        if (newStrokeId)
            s.id = newStrokeId();
        if (s.isText())
            s.text.transform = s.text.transform * m; // texto: só a semelhança muda (nada é reamostrado)
        for (StrokePoint& p : s.points) {
            const QPointF q = m.map(QPointF(p.x, p.y));
            p.x = float(q.x());
            p.y = float(q.y());
            if (p.tiltX != 0.f || p.tiltY != 0.f) {
                const QPointF t = mapDir(p.tiltX, p.tiltY);
                p.tiltX = float(t.x());
                p.tiltY = float(t.y());
            }
        }
        s.brush.width = std::clamp(float(s.brush.width * scale), BrushSettings::kMinWidth, BrushSettings::kMaxWidth);
        if (s.brush.angle != 0.f || s.brush.roundness < 1.f || s.brush.shape != BrushShape::Round) {
            const double r = double(s.brush.angle) * flippad::kPi / 180.0;
            const QPointF dir = mapDir(std::cos(r), std::sin(r));
            float deg = float(std::atan2(dir.y(), dir.x()) * 180.0 / flippad::kPi);
            deg = std::fmod(deg, 180.f); // a ponta é uma reta: a e a+180 são a mesma
            if (deg < 0.f)
                deg += 180.f;
            if (std::abs(deg - 180.f) < 1e-4f || std::abs(deg) < 1e-4f)
                deg = 0.f;
            s.brush.angle = deg;
        }
        if (s.brush.material.active()) { // a peça gira e cresce inteira: a textura dela também
            const double r = double(s.brush.material.angle) * flippad::kPi / 180.0;
            const QPointF dir = mapDir(std::cos(r), std::sin(r));
            const double deg = std::atan2(dir.y(), dir.x()) * 180.0 / flippad::kPi;
            s.brush.material.angle = std::abs(deg) < 1e-4 ? 0.f : float(deg);
            s.brush.material.scale = std::clamp(float(s.brush.material.scale * scale), MaterialSettings::kMinScale, MaterialSettings::kMaxScale);
        }
        if (!s.patch.isEmpty()) {
            // permutação exata dos pixels: o centro (x+.5, y+.5) vai para L·centro + t
            const int w = s.patch.size.width(), h = s.patch.size.height();
            const QRect target = m.mapRect(QRectF(s.patch.rect())).toAlignedRect();
            QByteArray dst(qsizetype(target.width()) * target.height() * 4, Qt::Uninitialized);
            const QByteArray& src = s.patch.pixels;
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x) {
                    const QPointF cpt = m.map(QPointF(s.patch.origin.x() + x + 0.5, s.patch.origin.y() + y + 0.5));
                    const int tx = int(std::floor(cpt.x())) - target.left(), ty = int(std::floor(cpt.y())) - target.top();
                    memcpy(dst.data() + (qsizetype(ty) * target.width() + tx) * 4, src.constData() + (qsizetype(y) * w + x) * 4, 4);
                }
            s.patch.pixels = dst;
            s.patch.origin = target.topLeft();
            s.patch.size = target.size();
        }
    }
    return create(newId, std::move(list));
}

const QList<Stroke>& CelContent::strokes() const
{
    if (ready_.load(std::memory_order_acquire))
        return flat_;
    std::lock_guard<std::mutex> lock(mutex_);
    if (!ready_.load(std::memory_order_relaxed)) {
        QList<const CelContent*> path; // do nó atual até o primeiro ancestral já montado
        const CelContent* n = this;
        while (!n->ready_.load(std::memory_order_acquire)) {
            path.append(n);
            n = n->parent_.get();
        }
        QList<Stroke> list = n->flat_;
        list.reserve(count_);
        for (qsizetype i = path.size() - 1; i >= 0; --i)
            list.append(path.at(i)->last_);
        flat_ = std::move(list);
        ready_.store(true, std::memory_order_release);
    }
    return flat_;
}

} // namespace flippad
