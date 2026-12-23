#ifndef PLASMASPAN_ONLINEGALLERY_H
#define PLASMASPAN_ONLINEGALLERY_H

#include <QListWidget>

class OnlineGallery final : public QListWidget {
public:
    explicit OnlineGallery(QWidget *parent);
    void setColumns(int columns);
    void fitPage();
    static constexpr int DimensionsRole = Qt::UserRole + 1;
protected:
    void resizeEvent(QResizeEvent *event) override;
private:
    int requestedColumns{0};
};

#endif
