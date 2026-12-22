#ifndef WALLPAPER_SPLITTER_ONLINEPROVIDER_H
#define WALLPAPER_SPLITTER_ONLINEPROVIDER_H

#include "batchsplitter.h"
#include <QNetworkRequest>
#include <QUrl>
#include <QWidget>

struct OnlineWallpaper {
    QString id;
    QSize size;
    QUrl thumbnail;
    QUrl original;
    QUrl source;
    QString title;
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
    virtual QNetworkRequest pageRequest(int page) const { return QNetworkRequest(pageUrl(page)); }
    virtual QString searchIssue() const { return {}; }
    virtual bool hasCachedPage() const { return false; }
    virtual bool knowsPageCount() const { return true; }
    virtual OperationResult readPage(const QByteArray &bytes, QList<OnlineWallpaper> *items,
                                     int *lastPage, int page = 1) = 0;
    virtual OperationResult saveOriginal(const QString &directory, const QString &id,
                                         const QByteArray &bytes, QImage *image) const;

    static bool trustedUrl(const QUrl &url, const QString &host);
    static OperationResult storeOriginal(const QString &directory, const QString &stem,
                                         const QByteArray &bytes, QImage *image);

    static QImage decode(const QByteArray &bytes, bool thumbnail);
    static OperationResult prepareLayout(const QImage &image, BatchLayout layout, QImage *rendered,
                                         QList<ScreenCrop> *screens);
    static OperationResult saveToLibrary(const QString &root, const QString &path, const QImage &image,
                                         const QString &collection, BatchLayout layout);
signals:
    void filtersChanged();
    void credentialsChanged();
};

#endif
