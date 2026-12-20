#ifndef WALLPAPER_SPLITTER_WALLHAVEN_H
#define WALLPAPER_SPLITTER_WALLHAVEN_H

#include "outputservice.h"
#include <QUrl>

struct OnlineWallpaper {
    QString id;
    QSize size;
    QUrl thumbnail;
    QUrl original;
};

namespace Wallhaven {
QUrl searchUrl(const QString &query, const QString &ratio, int page);
OperationResult parsePage(const QByteArray &bytes, QList<OnlineWallpaper> *items, int *lastPage);
QImage decode(const QByteArray &bytes, bool thumbnail);
OperationResult saveOriginal(const QString &root, const QString &id, const QByteArray &bytes,
                             QImage *image);
OperationResult saveToLibrary(const QString &root, const QString &path, const QImage &image,
                              const QString &collection);
}
#endif
