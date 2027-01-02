#pragma once
#include <QQuickItem>
#include <QRectF>
#include <QString>

#include <atomic>

#include "brand/SplashScenes.h"

namespace flippad {

// A abertura "Montando o ateliê" na tela (QML: SplashScene). A coreografia e as peças de papel vêm de
// brand::SplashScenes; aqui cada peça vira uma textura criada UMA vez (na primeira vez que aparece) e, a cada quadro, só
// mudam as matrizes e a opacidade dos nós da cena gráfica. Nada é redesenhado com QPainter durante a animação: a linha
// principal fica livre para montar a interface (a abertura antiga repintava a tela inteira a cada quadro).
class SplashSceneItem : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(qreal time READ time WRITE setTime NOTIFY changed)             // segundos desde que a abertura apareceu
    Q_PROPERTY(qreal progress READ progress WRITE setProgress NOTIFY changed) // < 0 = indeterminado
    Q_PROPERTY(qreal finale READ finale WRITE setFinale NOTIFY changed)       // 0..1, depois de pronto
    Q_PROPERTY(int style READ style WRITE setStyle NOTIFY changed)            // brand::SplashStyle (Brilho, Folheando...)
    Q_PROPERTY(QString caption READ caption NOTIFY changed)                   // a legenda embaixo da tira
    Q_PROPERTY(qreal stripOpacity READ stripOpacity NOTIFY changed)
    Q_PROPERTY(QRectF stageRect READ stageRect NOTIFY layoutChanged)          // o caderno
    Q_PROPERTY(QRectF captionRect READ captionRect NOTIFY layoutChanged)
    Q_PROPERTY(int spriteCount READ spriteCount NOTIFY changed)               // peças no quadro atual (testes)
public:
    explicit SplashSceneItem(QQuickItem* parent = nullptr);

    qreal time() const { return time_; }
    void setTime(qreal t);
    qreal progress() const { return progress_; }
    void setProgress(qreal p);
    qreal finale() const { return finale_; }
    void setFinale(qreal f);
    int style() const { return style_; }
    void setStyle(int style);
    QString caption() const { return brand::splashCaption(progress_); }
    qreal stripOpacity() const { return brand::splashStripOpacity(time_); }
    QRectF stageRect() const { return layout_.stage; }
    QRectF captionRect() const { return layout_.caption; }
    int spriteCount() const { return spriteCount_; }
    int texturesMade() const { return texturesMade_; } // quantas peças já foram pintadas (testes: só uma vez cada)

signals:
    void changed();
    void layoutChanged();

protected:
    QSGNode* updatePaintNode(QSGNode* old, UpdatePaintNodeData* data) override;
    void geometryChange(const QRectF& newGeometry, const QRectF& oldGeometry) override;

private:
    void relayout();

    qreal time_ = 0;
    qreal progress_ = -1;
    qreal finale_ = 0;
    int style_ = 0;
    brand::SplashLayout layout_;
    int layoutSerial_ = 0;
    std::atomic<int> spriteCount_{0};  // escritos na linha de desenho, lidos na principal
    std::atomic<int> texturesMade_{0};
};

} // namespace flippad
