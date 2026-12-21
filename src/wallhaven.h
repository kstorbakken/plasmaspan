#ifndef WALLPAPER_SPLITTER_WALLHAVEN_H
#define WALLPAPER_SPLITTER_WALLHAVEN_H

#include "onlineprovider.h"

class QCheckBox;
class QComboBox;

namespace Wallhaven {
QUrl searchUrl(const QString &query, const QVariantMap &filters, int page, const QString &seed = {});
OperationResult parsePage(const QByteArray &bytes, QList<OnlineWallpaper> *items, int *lastPage,
                          const QString &purity = "100", QString *seed = nullptr);
OperationResult saveOriginal(const QString &directory, const QString &id, const QByteArray &bytes,
                             QImage *image);
}

class WallhavenProvider final : public OnlineProvider {
public:
    explicit WallhavenProvider(QWidget *parent = nullptr);
    QString name() const override { return QStringLiteral("Wallhaven"); }
    QString settingsKey() const override { return QStringLiteral("wallhaven"); }
    QVariantMap filters() const override;
    void restoreFilters(const QVariantMap &values) override;
    void beginSearch(const QString &query) override;
    QUrl pageUrl(int page) const override;
    OperationResult readPage(const QByteArray &bytes, QList<OnlineWallpaper> *items, int *lastPage, int page = 1) override;
    OperationResult saveOriginal(const QString &directory, const QString &id,
                                 const QByteArray &bytes, QImage *image) const override {
        return Wallhaven::saveOriginal(directory, id, bytes, image);
    }

private:
    QList<QCheckBox *> categories;
    QMap<QString, QComboBox *> choices;
    QString searchText;
    QVariantMap applied;
    QString randomSeed;
    void updateControls();
};

#endif
