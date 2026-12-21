#ifndef WALLPAPER_SPLITTER_ONLINEPROVIDER_H
#define WALLPAPER_SPLITTER_ONLINEPROVIDER_H

#include "batchsplitter.h"
#include <QUrl>
#include <QWidget>

struct OnlineWallpaper {
    QString id;
    QSize size;
    QUrl thumbnail;
    QUrl original;
    QUrl source;
};

// Each service owns its filter controls and validates its own response URLs.
class OnlineProvider : public QWidget {
    Q_OBJECT
public:
    using QWidget::QWidget;
    virtual QString name() const = 0;
    virtual QString settingsKey() const = 0;
    virtual QVariantMap filters() const = 0;
    virtual void restoreFilters(const QVariantMap &values) = 0;
    virtual void beginSearch(const QString &query) = 0;
    virtual QUrl pageUrl(int page) const = 0;
    virtual OperationResult readPage(const QByteArray &bytes, QList<OnlineWallpaper> *items, int *lastPage) = 0;
    virtual OperationResult saveOriginal(const QString &directory, const QString &id,
                                         const QByteArray &bytes, QImage *image) const = 0;

    static QImage decode(const QByteArray &bytes, bool thumbnail);
    static OperationResult prepareLayout(const QImage &image, BatchLayout layout, QImage *rendered,
                                         QList<ScreenCrop> *screens);
    static OperationResult saveToLibrary(const QString &root, const QString &path, const QImage &image,
                                         const QString &collection, BatchLayout layout);
signals:
    void filtersChanged();
};

#endif
