#pragma once

#include "onlineprovider.h"
#include <QJsonArray>

class QComboBox;
class QHBoxLayout;
class QLineEdit;

// Shared controls for services whose filters are all single-choice.
class FilteredProvider : public OnlineProvider {
public:
    QVariantMap filters() const override;
    void restoreFilters(const QVariantMap &values) override;
    void beginSearch(const QString &query) override;

protected:
    QComboBox *choice(QHBoxLayout *row, const QString &key, const QString &label);
    QString searchText;
    QVariantMap applied;

private:
    QMap<QString, QComboBox *> choices;
};

// Both services return a complete catalog. Keep one response per provider
// in this dialog so paging and keyword searches don't refetch the list.
class CatalogProvider : public FilteredProvider {
public:
    bool hasCachedPage() const override;
    OperationResult readPage(const QByteArray &bytes, QList<OnlineWallpaper> *items,
                             int *lastPage, int page = 1) override;

protected:
    explicit CatalogProvider(const QString &listKey) : listKey(listKey) {}
    virtual QList<OnlineWallpaper> matchingItems(const QJsonArray &entries) const = 0;
    void clearCatalog();

private:
    QString listKey;
    QUrl cachedUrl;
    QJsonArray catalog;
};

class PanoWallProvider final : public CatalogProvider {
public:
    PanoWallProvider();
    QString name() const override { return QStringLiteral("PanoWall"); }
    QString settingsKey() const override { return QStringLiteral("panowall"); }
    QUrl pageUrl(int) const override;

private:
    QList<OnlineWallpaper> matchingItems(const QJsonArray &entries) const override;
    int screenCount;
    int screenHeight;
};

class PerfectHueProvider final : public CatalogProvider {
public:
    PerfectHueProvider();
    QString name() const override { return QStringLiteral("Perfect Hue"); }
    QString settingsKey() const override { return QStringLiteral("perfecthue"); }
    QUrl pageUrl(int) const override;
    QNetworkRequest pageRequest(int page) const override;
    QString searchIssue() const override;

private:
    QList<OnlineWallpaper> matchingItems(const QJsonArray &entries) const override;
    QLineEdit *key;
};

class CommonsProvider final : public FilteredProvider {
public:
    CommonsProvider();
    QString name() const override { return QStringLiteral("Wikimedia Commons"); }
    QString settingsKey() const override { return QStringLiteral("commons"); }
    bool knowsPageCount() const override { return false; }
    void beginSearch(const QString &query) override;
    QUrl pageUrl(int page) const override;
    OperationResult readPage(const QByteArray &bytes, QList<OnlineWallpaper> *items,
                             int *lastPage, int page = 1) override;
private:
    QMap<int, int> offsets;
};
