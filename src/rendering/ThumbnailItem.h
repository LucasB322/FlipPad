#pragma once
#include <QQuickPaintedItem>

#include "rendering/FrameRenderer.h"

namespace flippad {

// Miniatura REAL (versão reduzida do conteúdo, sobre o papel): de um quadro inteiro (layerId == 0)
// ou de uma única camada daquele quadro. `revision` só força o repaint quando o desenho muda.
class ThumbnailItem : public QQuickPaintedItem {
    Q_OBJECT
    Q_PROPERTY(flippad::FrameRenderer* renderer READ renderer WRITE setRenderer NOTIFY rendererChanged)
    // ids viajam como número (double): o QML não aceita qulonglong; ids pequenos são exatos até 2^53
    Q_PROPERTY(double frameId READ frameId WRITE setFrameId NOTIFY frameIdChanged)
    Q_PROPERTY(double layerId READ layerId WRITE setLayerId NOTIFY layerIdChanged)
    Q_PROPERTY(double revision READ revision WRITE setRevision NOTIFY revisionChanged)
public:
    explicit ThumbnailItem(QQuickItem* parent = nullptr);

    FrameRenderer* renderer() const { return renderer_; }
    void setRenderer(FrameRenderer* renderer);
    double frameId() const { return double(frameId_); }
    void setFrameId(double id);
    double layerId() const { return double(layerId_); }
    void setLayerId(double id);
    double revision() const { return double(revision_); }
    void setRevision(double revision);

    void paint(QPainter* painter) override;

signals:
    void rendererChanged();
    void frameIdChanged();
    void layerIdChanged();
    void revisionChanged();

private:
    QPointer<FrameRenderer> renderer_;
    quint64 frameId_ = 0;
    quint64 layerId_ = 0;
    quint64 revision_ = 0;
};

} // namespace flippad
