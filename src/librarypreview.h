#ifndef PLASMASPAN_LIBRARYPREVIEW_H
#define PLASMASPAN_LIBRARYPREVIEW_H

#include "setlibrary.h"
#include <QBitmap>
#include <QIcon>
#include <QPainter>
#include <QRegion>
#include <QTimer>
#include <QWidget>
#include <utility>

class LibraryPreview final : public QWidget {
public:
    static constexpr QSize maximumThumbnail{420, 128};

    static QIcon thumbnail(const WallpaperSet &set) {
        const auto preview = QPixmap::fromImage(SetLibrary::preview(set, maximumThumbnail));
        const QRect content = QRegion(preview.mask()).boundingRect();
        if (content.isEmpty()) return QIcon(preview);
        return QIcon(preview.copy(content.adjusted(0, -4, 0, 4).intersected(preview.rect())));
    }

    explicit LibraryPreview(QWidget *parent) : QWidget(parent) {
        setObjectName("setPreview");
        setMinimumSize(200, 140);
        renderTimer.setSingleShot(true);
        connect(&renderTimer, &QTimer::timeout, this, [this] {
            if (!isVisible() || bounds.isEmpty()) return;
            const auto pixels = (fittedSize() * devicePixelRatioF()).toSize();
            if (pixels == image.size()) return;
            image = SetLibrary::preview(set, pixels);
            update();
        });
    }

    void showSet(const WallpaperSet *selected) {
        set = selected ? *selected : WallpaperSet{};
        QRect area;
        for (const auto &screen : std::as_const(set.screens)) area = area.united(screen.cropRect);
        bounds = area.size();
        updateGeometry();
        image = {};
        renderTimer.start(0);
        update();
    }

    int heightForWidth(int width) const override {
        return bounds.isEmpty() ? minimumHeight() : qRound(double(width) * bounds.height() / bounds.width());
    }

private:
    QSizeF fittedSize() const {
        return QSizeF(bounds).scaled(size(), Qt::KeepAspectRatio).expandedTo(QSizeF(1, 1));
    }

    void showEvent(QShowEvent *) override { renderTimer.start(0); }

    void resizeEvent(QResizeEvent *) override {
        // Scale the cached image during a drag, then decode the crops at the new resolution.
        renderTimer.start(image.isNull() ? 0 : 100);
    }

    void paintEvent(QPaintEvent *) override {
        if (image.isNull()) return;
        QRect target(QPoint(), fittedSize().toSize());
        target.moveCenter(rect().center());
        QPainter painter(this);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        painter.drawImage(target, image);
    }

    QTimer renderTimer;
    WallpaperSet set;
    QSize bounds;
    QImage image;
};

#endif
