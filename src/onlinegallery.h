#ifndef WALLPAPER_SPLITTER_ONLINEGALLERY_H
#define WALLPAPER_SPLITTER_ONLINEGALLERY_H

#include <QListWidget>

class OnlineGallery final : public QListWidget {
public:
    explicit OnlineGallery(QWidget *parent);
    void fitPage();
    static constexpr int DimensionsRole = Qt::UserRole + 1;
protected:
    void resizeEvent(QResizeEvent *event) override;
};

#endif
