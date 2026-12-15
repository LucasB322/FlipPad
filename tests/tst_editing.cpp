// Núcleo de edição da fase 5, sem interface: máscara de seleção (4 modos, substituir/adicionar/remover, inverter,
// limpar, contorno), geometria da transformação (alças, escala uniforme e livre, rotação, pivô, encaixe, alinhamento),
// conteúdo flutuante (buraco + seleção, sem reamostrar fora do necessário), filtros e máscaras de camada.
#include <QElapsedTimer>
#include <algorithm>
#include <QRandomGenerator>
#include <QPainter>
#include <QtTest>

#include <cmath>

#include "drawing/Filters.h"
#include "drawing/LayerComposite.h"
#include "editing/FloatingContent.h"
#include "editing/SelectionMask.h"
#include "editing/TransformState.h"

using namespace flippad;

namespace {
const QRect kArea(-50, -40, 300, 200); // área de trabalho com Backstage (coordenadas negativas)

// raster com um quadrado colorido em `r` (coordenadas do quadro)
CelRaster square(const QRect& r, QColor c, QRect raster = QRect(0, 0, 200, 120))
{
    QImage img(raster.size(), QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.fillRect(r.translated(-raster.topLeft()), c);
    p.end();
    return CelRaster{img, raster.topLeft()};
}

QRgb pixelAt(const CelRaster& r, QPoint canvas)
{
    if (!r.rect().contains(canvas))
        return 0;
    return r.image.pixel(canvas - r.origin);
}

// gaussiana exata (separável) para comparar com a aproximação por caixas
QImage exactGaussian(const QImage& in, double sigma)
{
    const int R = int(std::ceil(3 * sigma));
    std::vector<double> k(size_t(2 * R + 1));
    double sum = 0;
    for (int i = -R; i <= R; ++i)
        sum += k[size_t(i + R)] = std::exp(-i * i / (2 * sigma * sigma));
    for (double& v : k)
        v /= sum;
    const int w = in.width(), h = in.height();
    std::vector<double> tmp(size_t(w) * h * 4), out(size_t(w) * h * 4);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            for (int c = 0; c < 4; ++c) {
                double s = 0;
                for (int i = -R; i <= R; ++i) {
                    const int xx = x + i;
                    if (xx < 0 || xx >= w)
                        continue;
                    const QRgb p = in.pixel(xx, y);
                    const int v = c == 0 ? qRed(p) : c == 1 ? qGreen(p) : c == 2 ? qBlue(p) : qAlpha(p);
                    s += k[size_t(i + R)] * v;
                }
                tmp[(size_t(y) * w + x) * 4 + c] = s;
            }
    QImage res(w, h, QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            double v[4];
            for (int c = 0; c < 4; ++c) {
                double s = 0;
                for (int i = -R; i <= R; ++i) {
                    const int yy = y + i;
                    if (yy >= 0 && yy < h)
                        s += k[size_t(i + R)] * tmp[(size_t(yy) * w + x) * 4 + c];
                }
                v[c] = s;
            }
            res.setPixel(x, y, qRgba(int(std::lround(v[0])), int(std::lround(v[1])), int(std::lround(v[2])), int(std::lround(v[3]))));
        }
    return res;
}
} // namespace

class TstEditing : public QObject {
    Q_OBJECT
private slots:
    // ------------------------------------------------------------------------------------------ seleção
    void rectangleEllipseLassoAndCombinationModes()
    {
        SelectionMask m(kArea);
        QVERIFY(m.isEmpty());
        m.combineRect(QRectF(10, 10, 40, 30), SelectionMask::Op::Replace);
        QCOMPARE(m.bounds(), QRect(10, 10, 40, 30));
        QCOMPARE(m.selectedPixels(), qint64(40 * 30));
        QCOMPARE(m.coverageAt(QPoint(10, 10)), 255);
        QCOMPARE(m.coverageAt(QPoint(50, 10)), 0);
        // adicionar uma elipse longe: bordas suaves (coberturas intermediárias)
        m.combineEllipse(QRectF(100, 20, 40, 40), SelectionMask::Op::Add);
        QCOMPARE(m.bounds(), QRect(10, 10, 130, 50));
        QVERIFY(m.coverageAt(QPoint(120, 40)) == 255);
        bool soft = false;
        for (int x = 100; x < 110; ++x)
            soft = soft || (m.coverageAt(QPoint(x, 40)) > 0 && m.coverageAt(QPoint(x, 40)) < 255);
        QVERIFY(soft);
        const qint64 circle = m.selectedPixels() - 1200;
        QVERIFY(std::abs(circle - qint64(3.14159 * 20 * 20)) < 40);
        // remover parte do retângulo
        m.combineRect(QRectF(10, 10, 20, 30), SelectionMask::Op::Subtract);
        QCOMPARE(m.coverageAt(QPoint(15, 15)), 0);
        QCOMPARE(m.coverageAt(QPoint(35, 15)), 255);
        // laço (triângulo) substituindo tudo
        QPainterPath lasso;
        lasso.moveTo(0, 0);
        lasso.lineTo(60, 0);
        lasso.lineTo(0, 60);
        lasso.closeSubpath();
        m.combine(lasso, SelectionMask::Op::Replace);
        QCOMPARE(m.coverageAt(QPoint(120, 40)), 0);
        QVERIFY(std::abs(m.selectedPixels() - 1800) < 60);
        QVERIFY(m.coverageAt(QPoint(5, 5)) == 255 && m.coverageAt(QPoint(50, 50)) == 0);
        // no Backstage (coordenadas negativas) também
        m.combineRect(QRectF(-40, -30, 20, 10), SelectionMask::Op::Add);
        QCOMPARE(m.coverageAt(QPoint(-30, -25)), 255);
        // fora da área: nada
        m.combineRect(QRectF(-500, -500, 100, 100), SelectionMask::Op::Add);
        QCOMPARE(m.bounds().left(), -40);
    }

    void invertClearSelectAllAndOutline()
    {
        SelectionMask m(kArea);
        m.combineRect(QRectF(0, 0, 10, 10), SelectionMask::Op::Replace);
        const QPainterPath outline = m.outline();
        QCOMPARE(outline.boundingRect(), QRectF(0, 0, 10, 10)); // contorno nas bordas dos pixels
        m.invert();
        QCOMPARE(m.coverageAt(QPoint(5, 5)), 0);
        QCOMPARE(m.coverageAt(QPoint(-50, -40)), 255);
        QCOMPARE(m.selectedPixels(), qint64(kArea.width()) * kArea.height() - 100);
        m.clear();
        QVERIFY(m.isEmpty());
        QVERIFY(m.outline().isEmpty());
        m.selectAll();
        QCOMPARE(m.bounds(), kArea);
        // a área muda (Backstage menor): o que saiu some
        m.setArea(QRect(0, 0, 100, 100));
        QCOMPARE(m.bounds(), QRect(0, 0, 100, 100));
    }

    // O contorno (formigas) bate, aresta por aresta, com a definição: borda entre um pixel dentro (>= 128) e um fora.
    void outlineMatchesEveryPixelEdge()
    {
        QRandomGenerator rng(11);
        for (int round = 0; round < 6; ++round) {
            SelectionMask m(QRect(-30, -20, 120, 90));
            for (int k = 0; k < 5; ++k) {
                const QRectF r(rng.bounded(100) - 30, rng.bounded(70) - 20, 5 + rng.bounded(50), 5 + rng.bounded(40));
                const auto op = k == 0 ? SelectionMask::Op::Replace : (rng.bounded(3) == 0 ? SelectionMask::Op::Subtract : SelectionMask::Op::Add);
                rng.bounded(2) ? m.combineEllipse(r, op) : m.combineRect(r, op);
            }
            QSet<QString> fromPath, expected;
            const QPainterPath path = m.outline();
            for (int i = 0; i + 1 < path.elementCount(); i += 2) { // pares moveTo/lineTo
                const QPointF a = path.elementAt(i), b = path.elementAt(i + 1);
                const int n = int(QLineF(a, b).length());
                for (int t = 0; t < n; ++t) {
                    const QPointF p = a + (b - a) * (double(t) / n), q = a + (b - a) * (double(t + 1) / n);
                    fromPath << QStringLiteral("%1,%2-%3,%4").arg(p.x()).arg(p.y()).arg(q.x()).arg(q.y());
                }
            }
            const auto in = [&](int x, int y) { return m.coverageAt(QPoint(x, y)) >= 128; };
            for (int y = -21; y <= 71; ++y)
                for (int x = -31; x <= 91; ++x) {
                    if (in(x, y - 1) != in(x, y))
                        expected << QStringLiteral("%1,%2-%3,%4").arg(x).arg(y).arg(x + 1).arg(y);
                    if (in(x - 1, y) != in(x, y))
                        expected << QStringLiteral("%1,%2-%3,%4").arg(x).arg(y).arg(x).arg(y + 1);
                }
            if (fromPath != expected) {
                QStringList extra = QStringList((fromPath - expected).values()), missing = QStringList((expected - fromPath).values());
                extra.sort();
                missing.sort();
                qWarning() << "sobrando" << extra.mid(0, 12) << extra.size() << "faltando" << missing.mid(0, 12) << missing.size();
            }
            QCOMPARE(fromPath, expected);
        }
    }

    void automaticSelectionByColorWithTolerance()
    {
        // dois quadrados de vermelhos parecidos encostados e um azul separado
        QImage img(200, 120, QImage::Format_ARGB32_Premultiplied);
        img.fill(Qt::transparent);
        {
            QPainter p(&img);
            p.fillRect(10, 10, 30, 30, QColor(200, 20, 20));
            p.fillRect(40, 10, 30, 30, QColor(215, 30, 20)); // diferença 15
            p.fillRect(120, 10, 30, 30, QColor(200, 20, 20)); // mesma cor, mas longe
            p.fillRect(80, 60, 20, 20, QColor(20, 20, 220));
        }
        const CelRaster layer{img, QPoint(0, 0)};
        SelectionMask m(kArea);
        m.combineSimilar(layer, QPoint(20, 20), 5, true, SelectionMask::Op::Replace);
        QCOMPARE(m.bounds(), QRect(10, 10, 30, 30)); // tolerância baixa: só o primeiro
        m.combineSimilar(layer, QPoint(20, 20), 20, true, SelectionMask::Op::Replace);
        QCOMPARE(m.bounds(), QRect(10, 10, 60, 30)); // tolerância maior: os dois vizinhos
        QCOMPARE(m.coverageAt(QPoint(130, 20)), 0);    // contígua: o de longe não
        m.combineSimilar(layer, QPoint(20, 20), 20, false, SelectionMask::Op::Replace);
        QCOMPARE(m.coverageAt(QPoint(130, 20)), 255);  // não contígua: todos da cor
        QCOMPARE(m.coverageAt(QPoint(90, 70)), 0);
        // selecionar o vazio (transparente) em volta, e tirar o azul
        m.combineSimilar(layer, QPoint(5, 100), 0, true, SelectionMask::Op::Replace);
        QCOMPARE(m.coverageAt(QPoint(90, 70)), 0);
        QCOMPARE(m.coverageAt(QPoint(-40, -30)), 255); // o Backstage vazio também é "parecido"
        m.combineSimilar(layer, QPoint(90, 70), 10, true, SelectionMask::Op::Add);
        QCOMPARE(m.coverageAt(QPoint(90, 70)), 255);
        m.combineSimilar(layer, QPoint(90, 70), 10, true, SelectionMask::Op::Subtract);
        QCOMPARE(m.coverageAt(QPoint(90, 70)), 0);
    }

    // ------------------------------------------------------------------------------------------ geometria
    void transformMatrixPivotAndHandles()
    {
        TransformState s = TransformState::forSource(QRectF(0, 0, 100, 50));
        QVERIFY(s.isIdentity());
        QCOMPARE(s.anchor, QPointF(50, 25));
        s.rotation = 90;
        // gira em torno do pivô: o centro fica, o canto vai para o lugar certo (sentido horário na tela)
        QCOMPARE(s.matrix().map(QPointF(50, 25)), QPointF(50, 25));
        const QPointF tl = s.matrix().map(QPointF(0, 0));
        QVERIFY(QLineF(tl, QPointF(75, -25)).length() < 1e-9);
        // mover o pivô não mexe no conteúdo
        const QPolygonF before = s.quad();
        s.setAnchorOnCanvas(QPointF(10, 10));
        for (int i = 0; i < 4; ++i)
            QVERIFY(QLineF(before[i], s.quad()[i]).length() < 1e-9);
        QVERIFY(QLineF(s.anchorOnCanvas(), QPointF(10, 10)).length() < 1e-9);
        // espelhar em torno do pivô
        TransformState f = TransformState::forSource(QRectF(0, 0, 100, 50));
        f.flipH = true;
        QCOMPARE(f.matrix().map(QPointF(0, 10)), QPointF(100, 10));
        // alças
        TransformState h = TransformState::forSource(QRectF(0, 0, 100, 50));
        QCOMPARE(transform::hitTest(h, QPointF(0, 0), 5, 20), TransformHandle::ScaleTopLeft);
        QCOMPARE(transform::hitTest(h, QPointF(50, 0), 5, 20), TransformHandle::ScaleTop);
        QCOMPARE(transform::hitTest(h, QPointF(50, -20), 5, 20), TransformHandle::Rotate);
        QCOMPARE(transform::hitTest(h, QPointF(50, 25), 5, 20), TransformHandle::Anchor);
        QCOMPARE(transform::hitTest(h, QPointF(30, 30), 5, 20), TransformHandle::Move);
        QCOMPARE(transform::hitTest(h, QPointF(300, 300), 5, 20), TransformHandle::None);
    }

    void dragMovesScalesUniformlyOrFreelyAndRotates()
    {
        const TransformState s = TransformState::forSource(QRectF(0, 0, 100, 50));
        TransformDragOptions o;
        o.stage = QRectF(0, 0, 200, 120);
        // mover
        TransformState m = transform::drag(s, TransformHandle::Move, QPointF(10, 10), QPointF(33, 17), o);
        QCOMPARE(m.translate, QPointF(23, 7));
        // escala uniforme pelo canto: puxar o canto de baixo-direita de (100,50) para (150,75) = 2x em torno do centro
        TransformState u = transform::drag(s, TransformHandle::ScaleBottomRight, QPointF(100, 50), QPointF(150, 75), o);
        QVERIFY(std::abs(u.scaleX - 2.0) < 1e-9 && std::abs(u.scaleY - 2.0) < 1e-9);
        QCOMPARE(u.matrix().map(QPointF(50, 25)), QPointF(50, 25)); // o pivô fica
        // uniforme mesmo puxando torto: mantém a proporção
        TransformState u2 = transform::drag(s, TransformHandle::ScaleBottomRight, QPointF(100, 50), QPointF(150, 50), o);
        QVERIFY(u2.isUniform());
        // escala livre
        o.uniform = false;
        TransformState fr = transform::drag(s, TransformHandle::ScaleBottomRight, QPointF(100, 50), QPointF(150, 50), o);
        QVERIFY(std::abs(fr.scaleX - 2.0) < 1e-9 && std::abs(fr.scaleY - 1.0) < 1e-9);
        // pela borda: só um eixo
        TransformState e = transform::drag(s, TransformHandle::ScaleRight, QPointF(100, 25), QPointF(75, 25), o);
        QVERIFY(std::abs(e.scaleX - 0.5) < 1e-9 && e.scaleY == 1.0);
        // não inverte nem zera atravessando o pivô
        TransformState z = transform::drag(s, TransformHandle::ScaleRight, QPointF(100, 25), QPointF(-300, 25), o);
        QCOMPARE(z.scaleX, TransformState::kMinScale);
        // escala depois de girar: a alça "direita" segue o conteúdo girado
        TransformState r = s;
        r.rotation = 90;
        TransformState rs = transform::drag(r, TransformHandle::ScaleRight, QPointF(50, 75), QPointF(50, 125), o);
        QVERIFY2(std::abs(rs.scaleX - 2.0) < 1e-9, qPrintable(QString::number(rs.scaleX)));
        // rotação a partir do pivô
        TransformState rot = transform::drag(s, TransformHandle::Rotate, QPointF(50, -20), QPointF(95, 25), o);
        QVERIFY(std::abs(rot.rotation - 90.0) < 1e-6);
        // encaixe de 15 graus
        o.snap = true;
        TransformState snapRot = transform::drag(s, TransformHandle::Rotate, QPointF(50, -20), QPointF(90, -5), o);
        QCOMPARE(std::fmod(snapRot.rotation, 15.0), 0.0);
    }

    void snappingAndAlignmentUseTheStage()
    {
        const TransformState s = TransformState::forSource(QRectF(20, 20, 40, 30));
        TransformDragOptions o;
        o.stage = QRectF(0, 0, 200, 120);
        o.snap = true;
        o.snapDistance = 6;
        // soltar perto da borda esquerda: encaixa nela
        TransformState m = transform::drag(s, TransformHandle::Move, QPointF(0, 0), QPointF(-17, 0), o);
        QCOMPARE(m.boundingRect().left(), 0.0);
        // perto do centro: o centro encaixa no centro
        m = transform::drag(s, TransformHandle::Move, QPointF(0, 0), QPointF(58, 21), o);
        QCOMPARE(m.boundingRect().center(), QPointF(100, 60));
        // longe de tudo: sem encaixe
        m = transform::drag(s, TransformHandle::Move, QPointF(0, 0), QPointF(10, -5), o);
        QCOMPARE(m.translate, QPointF(10, -5));
        // alinhar
        QCOMPARE(transform::align(s, QStringLiteral("right"), o.stage).boundingRect().right(), 200.0);
        QCOMPARE(transform::align(s, QStringLiteral("bottom"), o.stage).boundingRect().bottom(), 120.0);
        QCOMPARE(transform::align(s, QStringLiteral("center"), o.stage).boundingRect().center(), QPointF(100, 60));
        QCOMPARE(transform::align(s, QStringLiteral("top"), o.stage).boundingRect().top(), 0.0);
    }

    // ------------------------------------------------------------------------------------------ conteúdo flutuante
    void floatingContentMovesOnlyTheSelectionAndKeepsTheRestExact()
    {
        // dois quadrados; a seleção pega só o vermelho
        CelRaster base = square(QRect(10, 10, 20, 20), QColor(220, 30, 30));
        {
            QPainter p(&base.image);
            p.fillRect(QRect(100, 60, 30, 20), QColor(30, 30, 220));
        }
        SelectionMask m(kArea);
        m.combineRect(QRectF(5, 5, 40, 40), SelectionMask::Op::Replace);
        const FloatingSelection f(base, m, kArea);
        QCOMPARE(f.sourceRect(), QRect(10, 10, 20, 20)); // recortado à tinta
        QVERIFY(!f.coversWholeContent());
        // mover 7,3 px (inteiro): cópia exata, sem reamostrar
        const CelRaster moved = f.compose(QTransform::fromTranslate(7, 3));
        QCOMPARE(pixelAt(moved, QPoint(17, 13)), base.image.pixel(10, 10));
        QCOMPARE(pixelAt(moved, QPoint(36, 32)), base.image.pixel(29, 29));
        QCOMPARE(qAlpha(pixelAt(moved, QPoint(12, 11))), 0); // o lugar antigo ficou vazio
        QVERIFY(!moved.rect().contains(QPoint(110, 70)));     // o azul nem entra na área que muda
        // para o Backstage (coordenadas negativas)
        const CelRaster out = f.compose(QTransform::fromTranslate(-40, -35));
        QCOMPARE(pixelAt(out, QPoint(-25, -20)), base.image.pixel(15, 15));
        // além da área de trabalho: cortado no limite
        const CelRaster far = f.compose(QTransform::fromTranslate(-500, 0));
        QVERIFY(kArea.contains(far.rect()));
        // seleção que pega tudo
        SelectionMask all(kArea);
        all.selectAll();
        QVERIFY(FloatingSelection(base, all, kArea).coversWholeContent());
        // seleção sem tinta: vazio
        SelectionMask empty(kArea);
        empty.combineRect(QRectF(150, 10, 10, 10), SelectionMask::Op::Replace);
        QVERIFY(FloatingSelection(base, empty, kArea).isEmpty());
    }

    // ------------------------------------------------------------------------------------------ filtros
    void hueSaturationBrightnessKeepsAlpha()
    {
        QImage img(4, 1, QImage::Format_ARGB32_Premultiplied);
        img.setPixel(0, 0, qPremultiply(qRgba(255, 0, 0, 255)));
        img.setPixel(1, 0, qPremultiply(qRgba(255, 0, 0, 128)));
        img.setPixel(2, 0, qPremultiply(qRgba(128, 128, 128, 255)));
        img.setPixel(3, 0, 0);
        QImage h = img;
        filters::hueSaturationBrightness(h, 120, 0, 0); // vermelho -> verde
        QCOMPARE(QColor(h.pixel(0, 0)).green(), 255);
        QCOMPARE(qAlpha(h.pixel(1, 0)), 128);
        QCOMPARE(QColor::fromRgba(qUnpremultiply(h.pixel(1, 0))).hue(), 120);
        QCOMPARE(h.pixel(2, 0), img.pixel(2, 0)); // cinza não tem matiz
        QCOMPARE(h.pixel(3, 0), 0u);              // transparente continua transparente
        QImage s = img;
        filters::hueSaturationBrightness(s, 0, -1, 0); // sem saturação = cinza
        const QColor gray = QColor(s.pixel(0, 0));
        QCOMPARE(gray.red(), gray.green());
        QImage b = img;
        filters::hueSaturationBrightness(b, 0, 0, -0.5);
        QCOMPARE(QColor(b.pixel(0, 0)).red(), 128);
        filters::hueSaturationBrightness(b, 0, 0, 1);
        QCOMPARE(QColor(b.pixel(2, 0)).red(), 255);
    }

    void gaussianBlurMatchesTheExactGaussian()
    {
        QImage img(80, 60, QImage::Format_ARGB32_Premultiplied);
        img.fill(Qt::transparent);
        {
            QPainter p(&img);
            p.fillRect(30, 20, 20, 20, QColor(20, 100, 220));
        }
        for (double sigma : {1.0, 3.0, 4.5, 6.0, 12.0}) {
            const QImage fast = filters::gaussianBlur(img, float(sigma));
            const QImage exact = exactGaussian(img, sigma);
            int worst = 0;
            for (int y = 0; y < img.height(); ++y)
                for (int x = 0; x < img.width(); ++x)
                    worst = std::max(worst, std::abs(qAlpha(fast.pixel(x, y)) - qAlpha(exact.pixel(x, y))));
            qInfo() << "desfoque gaussiano sigma" << sigma << ": maior diferença de alfa para a gaussiana exata =" << worst;
            QVERIFY2(worst <= 5, qPrintable(QString::number(worst)));
        }
        // a soma da tinta se conserva (desfocar não cria nem some tinta)
        const QImage b = filters::gaussianBlur(img, 3);
        qint64 s0 = 0, s1 = 0;
        for (int y = 0; y < img.height(); ++y)
            for (int x = 0; x < img.width(); ++x)
                s0 += qAlpha(img.pixel(x, y)), s1 += qAlpha(b.pixel(x, y));
        QVERIFY(std::abs(s0 - s1) < s0 / 100);
    }

    void noiseIsDeterministicAndOnlyOnInk()
    {
        QImage img(40, 20, QImage::Format_ARGB32_Premultiplied);
        img.fill(Qt::transparent);
        {
            QPainter p(&img);
            p.fillRect(0, 0, 20, 20, QColor(128, 128, 128));
        }
        QImage a = img, b = img;
        filters::noise(a, QPoint(5, 5), 0.5f, true, 7);
        filters::noise(b, QPoint(5, 5), 0.5f, true, 7);
        QCOMPARE(a, b); // determinístico
        int changed = 0;
        for (int x = 0; x < 20; ++x)
            changed += a.pixel(x, 3) != img.pixel(x, 3);
        QVERIFY(changed > 10);
        for (int x = 20; x < 40; ++x)
            QCOMPARE(a.pixel(x, 3), 0u); // nada onde não há tinta
        QCOMPARE(qRed(a.pixel(4, 4)), qGreen(a.pixel(4, 4))); // monocromático
        // o grão pertence ao lugar no quadro, não à imagem: deslocar a origem desloca o grão
        QImage c = img;
        filters::noise(c, QPoint(6, 5), 0.5f, true, 7);
        QCOMPARE(c.pixel(3, 3), a.pixel(4, 3));
    }

    void sharpenAndLensBlur()
    {
        QImage img(40, 40, QImage::Format_ARGB32_Premultiplied);
        img.fill(QColor(100, 100, 100));
        {
            QPainter p(&img);
            p.fillRect(20, 0, 20, 40, QColor(160, 160, 160));
        }
        const QImage sh = filters::sharpen(img, 1.0f, 2.0f);
        QVERIFY(qRed(sh.pixel(19, 20)) < 100); // o lado escuro da borda escurece
        QVERIFY(qRed(sh.pixel(20, 20)) > 160); // o lado claro clareia
        QCOMPARE(qRed(sh.pixel(5, 20)), 100);  // longe da borda, igual
        // lente: média num disco
        QImage dot(41, 41, QImage::Format_ARGB32_Premultiplied);
        dot.fill(Qt::transparent);
        dot.setPixel(20, 20, qRgba(255, 255, 255, 255));
        const QImage lens = filters::lensBlur(dot, 5.f);
        QVERIFY(qAlpha(lens.pixel(20, 24)) > 0);  // dentro do disco
        QCOMPARE(qAlpha(lens.pixel(24, 24)), 0); // fora (distância 5.66 > 5)
        QCOMPARE(qAlpha(lens.pixel(20, 20)), qAlpha(lens.pixel(23, 20))); // disco "chapado" (bokeh), não gaussiano
        QVERIFY(filters::lensCost(QSize(4000, 4000), 40) > filters::kLensBudget); // grande demais: a interface recusa
        QVERIFY(filters::lensCost(QSize(500, 500), 10) < filters::kLensBudget);
    }

    void filtersInsideASelectionNeverTouchOutside()
    {
        const CelRaster base = square(QRect(10, 10, 60, 40), QColor(200, 60, 20));
        SelectionMask m(kArea);
        m.combineEllipse(QRectF(20, 15, 30, 30), SelectionMask::Op::Replace);
        LayerEffect blur;
        blur.type = EffectType::GaussianBlur;
        blur.radius = 4;
        LayerEffect hue;
        hue.type = EffectType::HueSaturation;
        hue.hue = 180;
        const CelRaster out = filterWithinSelection(base, m, {hue, blur}, kArea);
        QVERIFY(!out.isNull());
        QCOMPARE(out.rect(), m.bounds());
        int changedInside = 0;
        for (int y = out.rect().top(); y <= out.rect().bottom(); ++y)
            for (int x = out.rect().left(); x <= out.rect().right(); ++x) {
                const int c = m.coverageAt(QPoint(x, y));
                const QRgb was = pixelAt(base, QPoint(x, y)), now = pixelAt(out, QPoint(x, y));
                if (c == 0)
                    QCOMPARE(now, was); // fora da seleção: exatamente o original
                else if (c == 255)
                    changedInside += now != was;
            }
        QVERIFY(changedInside > 400);
        // sem efeito habilitado: nada
        blur.enabled = false;
        hue.enabled = false;
        QVERIFY(filterWithinSelection(base, m, {hue, blur}, kArea).isNull());
    }

    void effectChainGrowsAndIsCached()
    {
        const CelRaster base = square(QRect(40, 40, 20, 20), QColor(0, 0, 0), QRect(40, 40, 20, 20));
        LayerEffect blur;
        blur.type = EffectType::GaussianBlur;
        blur.radius = 3;
        const CelRaster out = filters::applyChain(base, {blur}, 1.0, kArea);
        QCOMPARE(out.rect(), QRect(31, 31, 38, 38)); // cresceu 3σ para cada lado
        QVERIFY(qAlpha(pixelAt(out, QPoint(37, 50))) > 0);
        // limite: não passa da área de trabalho
        const CelRaster edge = filters::applyChain(square(QRect(-50, -40, 5, 5), Qt::black, QRect(-50, -40, 5, 5)), {blur}, 1.0, kArea);
        QVERIFY(kArea.contains(edge.rect()));
        EffectCache cache;
        QElapsedTimer t;
        const CelRaster a = cache.effects(base, {blur}, 1.0, kArea);
        const CelRaster b = cache.effects(base, {blur}, 1.0, kArea);
        QCOMPARE(a.image.cacheKey(), b.image.cacheKey()); // a segunda veio do cache
        QCOMPARE(cache.count(), 1);
        blur.radius = 4;
        cache.effects(base, {blur}, 1.0, kArea);
        QCOMPARE(cache.count(), 2); // parâmetro novo = resultado novo
    }

    // Traço ao vivo numa camada com efeitos: o resultado incremental (só em volta do que mudou) bate com o cálculo
    // completo, amostra a amostra, para a cadeia inteira (cor, desfoque exato e por caixas, nitidez, ruído e lente).
    void liveEffectsMatchTheFullComputation()
    {
        CelRaster in = square(QRect(30, 30, 200, 120), QColor(40, 120, 200), QRect(-20, -10, 300, 200));
        LayerEffect hsb;
        hsb.type = EffectType::HueSaturation;
        hsb.hue = 25;
        LayerEffect smallBlur;
        smallBlur.type = EffectType::GaussianBlur;
        smallBlur.radius = 2;
        LayerEffect bigBlur;
        bigBlur.type = EffectType::GaussianBlur;
        bigBlur.radius = 9;
        LayerEffect sharp;
        sharp.type = EffectType::Sharpen;
        LayerEffect grain;
        grain.type = EffectType::Noise;
        grain.amount = 0.2f;
        LayerEffect lens;
        lens.type = EffectType::LensBlur;
        lens.radius = 4;
        const QList<LayerEffect> chain{hsb, smallBlur, sharp, grain, bigBlur, lens};
        EffectCache cache;
        cache.effectsLive(7, in, chain, 1.0, kArea, QRect()); // primeira vez: completo
        QRandomGenerator rng(3);
        int worst = 0;
        for (int k = 0; k < 25; ++k) {
            const QRect dab(rng.bounded(260) - 20, rng.bounded(170) - 10, 4 + rng.bounded(16), 4 + rng.bounded(16));
            {
                QPainter p(&in.image); // pintar na mesma imagem, como o traço ao vivo
                p.fillRect(dab.translated(-in.origin), QColor::fromHsv(rng.bounded(360), 200, 200, 120 + rng.bounded(135)));
            }
            const CelRaster inc = cache.effectsLive(7, in, chain, 1.0, kArea, dab.intersected(in.rect()));
            const CelRaster full = filters::applyChain(in, chain, 1.0, kArea);
            QCOMPARE(inc.rect(), full.rect());
            for (int y = 0; y < full.image.height(); ++y)
                for (int x = 0; x < full.image.width(); ++x) {
                    const QRgb a = inc.image.pixel(x, y), b = full.image.pixel(x, y);
                    worst = std::max({worst, std::abs(qRed(a) - qRed(b)), std::abs(qGreen(a) - qGreen(b)), std::abs(qBlue(a) - qBlue(b)),
                                      std::abs(qAlpha(a) - qAlpha(b))});
                }
        }
        qInfo() << "efeitos ao vivo (incremental x completo), maior diferença por canal em 25 amostras:" << worst;
        QVERIFY2(worst <= 2, qPrintable(QString::number(worst)));
        // sem mudança: o mesmo resultado, sem refazer
        const CelRaster again1 = cache.effectsLive(7, in, chain, 1.0, kArea, QRect(0, 0, 5, 5));
        const CelRaster again2 = cache.effectsLive(7, in, chain, 1.0, kArea, QRect(0, 0, 5, 5));
        QCOMPARE(again1.image.cacheKey(), again2.image.cacheKey());
        // outra fonte ou outros efeitos: completo de novo (e certo)
        const CelRaster other = cache.effectsLive(8, in, {bigBlur}, 1.0, kArea, QRect(0, 0, 5, 5));
        QCOMPARE(other.image, filters::applyChain(in, {bigBlur}, 1.0, kArea).image);
    }

    // ------------------------------------------------------------------------------------------ máscaras
    void clipAlphaAndLuminanceMasks()
    {
        QList<Layer> layers(3);
        for (int i = 0; i < 3; ++i)
            layers[i].id = LayerId(i + 1);
        // 1: base (quadrado à esquerda, metade cinza-escuro, metade branco); 2: faixa vermelha atravessando; 3: azul
        QImage baseImg(100, 50, QImage::Format_ARGB32_Premultiplied);
        baseImg.fill(Qt::transparent);
        {
            QPainter p(&baseImg);
            p.fillRect(0, 0, 25, 50, QColor(40, 40, 40));
            p.fillRect(25, 0, 25, 50, Qt::white);
        }
        const CelRaster base{baseImg, QPoint(0, 0)};
        const CelRaster band = square(QRect(0, 20, 100, 10), Qt::red, QRect(0, 0, 100, 50));
        const auto rasterOf = [&](const Layer& l) { return l.id == 1 ? base : l.id == 2 ? band : CelRaster{}; };
        // sem máscara: base + faixa inteira
        auto s = composeLayers(layers, rasterOf, 1.0, QRect(0, 0, 100, 50), nullptr);
        QCOMPARE(s.size(), 2);
        // recorte: a faixa só aparece sobre a base (x < 50)
        layers[1].mask = LayerMask::Clip;
        s = composeLayers(layers, rasterOf, 1.0, QRect(0, 0, 100, 50), nullptr);
        QCOMPARE(s.size(), 2);
        QCOMPARE(qAlpha(pixelAt(s[1].raster, QPoint(10, 25))), 255);
        QCOMPARE(qAlpha(pixelAt(s[1].raster, QPoint(80, 25))), 0);
        // base oculta: o recorte some junto
        layers[0].visible = false;
        QCOMPARE(composeLayers(layers, rasterOf, 1.0, QRect(), nullptr).size(), 0);
        layers[0].visible = true;
        // alfa: a base vira máscara e some
        layers[1].mask = LayerMask::Alpha;
        s = composeLayers(layers, rasterOf, 1.0, QRect(), nullptr);
        QCOMPARE(s.size(), 1);
        QCOMPARE(s[0].layer, LayerId(2));
        QCOMPARE(qAlpha(pixelAt(s[0].raster, QPoint(10, 25))), 255);
        // luminância: no escuro quase some, no branco fica inteira
        layers[1].mask = LayerMask::Luminance;
        s = composeLayers(layers, rasterOf, 1.0, QRect(), nullptr);
        QCOMPARE(qAlpha(pixelAt(s[0].raster, QPoint(30, 25))), 255);
        QVERIFY(qAlpha(pixelAt(s[0].raster, QPoint(10, 25))) < 50);
        // a camada de baixo de todas não tem máscara
        layers[0].mask = LayerMask::Clip;
        layers[1].mask = LayerMask::None;
        QCOMPARE(composeLayers(layers, rasterOf, 1.0, QRect(), nullptr).size(), 2);
    }
};

QTEST_MAIN(TstEditing)
#include "tst_editing.moc"
