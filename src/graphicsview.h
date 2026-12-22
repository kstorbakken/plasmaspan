//
// Created by l0drex on 30.09.21.
//

#ifndef PLASMASPAN_GRAPHICSVIEW_H
#define PLASMASPAN_GRAPHICSVIEW_H


#include <QGraphicsView>
#include "mainwindow.h"

static const qreal ZOOM_AMOUNT = .1;

class QToolButton;

class GraphicsView : public QGraphicsView {
public:
    explicit GraphicsView(MainWindow *parent = nullptr);
    QToolButton *stretchButton() const { return stretchImageButton; }
    QToolButton *panoramaButton() const { return fillPanoramaButton; }

private:
    MainWindow* parent;
    QPoint lastCursorPosition;
    bool panning{false};
    QToolButton *stretchImageButton{};
    QToolButton *fillPanoramaButton{};

protected:
    bool viewportEvent(QEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;

    void dragMoveEvent(QDragMoveEvent *event) override;
};


#endif //PLASMASPAN_GRAPHICSVIEW_H
