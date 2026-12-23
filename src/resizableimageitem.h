#ifndef PLASMASPAN_RESIZABLEIMAGEITEM_H
#define PLASMASPAN_RESIZABLEIMAGEITEM_H

#include <QGraphicsPixmapItem>
#include <QImage>

class ScreensItem;
class QGraphicsRectItem;
struct SetFraming;

class ResizableImageItem : public QGraphicsPixmapItem {
public:
    enum class Corner { TopLeft, TopRight, BottomLeft, BottomRight };

    explicit ResizableImageItem(const QImage &image);

    const QImage &image() const;
    void setScreenGroup(ScreensItem *screens);
    void beginResize(Corner corner);
    void resizeTo(const QPointF &scenePosition, bool keepAspectRatio = false);
    void stretchToLayout();
    void restoreOriginal();
    void fillToLayout();
    QSize panoramaSize() const { return panoramaRenderSize; }
    bool restoreRendering(const SetFraming &framing);

private:
    QImage sourceImage;
    QImage scaledImage;
    QImage resizeSource;
    QSize panoramaRenderSize;
    ScreensItem *screenGroup{};
    Corner activeCorner{Corner::BottomRight};
    QPointF fixedSceneCorner;
    QGraphicsRectItem *frame{};

    QSize minimumSize() const;
    QPointF cornerPosition(Corner corner) const;
    void setSize(const QSize &size);
    void updateHandles();
};

#endif // PLASMASPAN_RESIZABLEIMAGEITEM_H
