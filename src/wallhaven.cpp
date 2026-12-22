#include "wallhaven.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QUrlQuery>

namespace {
bool validId(const QString &id) {
    static const QRegularExpression pattern(QStringLiteral("\\A[a-z0-9]{6}\\z"));
    return pattern.match(id).hasMatch();
}
}

QUrl Wallhaven::searchUrl(const QString &query, const QVariantMap &filters, int page, const QString &seed) {
    QUrl url("https://wallhaven.cc/api/v1/search");
    QUrlQuery params;
    if (!query.isEmpty()) params.addQueryItem("q", QString::fromLatin1(QUrl::toPercentEncoding(query)));
    params.addQueryItem("categories", filters.value("categories", "111").toString());
    params.addQueryItem("purity", filters.value("purity", "100").toString());
    for (const auto *key : {"ratios", "colors"}) {
        const auto value = filters.value(key).toString();
        if (!value.isEmpty()) params.addQueryItem(key, value);
    }
    const auto resolution = filters.value("resolution").toString();
    if (!resolution.isEmpty())
        params.addQueryItem(filters.value("match") == "exact" ? "resolutions" : "atleast", resolution);
    auto sort = filters.value("sorting").toString();
    if (sort.isEmpty()) sort = query.isEmpty() ? "date_added" : "relevance";
    params.addQueryItem("sorting", sort);
    if (sort == "toplist") params.addQueryItem("topRange", filters.value("topRange", "1M").toString());
    if (sort == "random") {
        if (!seed.isEmpty()) params.addQueryItem("seed", seed);
    } else params.addQueryItem("order", filters.value("order", "desc").toString());
    params.addQueryItem("page", QString::number(page));
    url.setQuery(params);
    return url;
}

OperationResult Wallhaven::parsePage(const QByteArray &bytes, QList<OnlineWallpaper> *items, int *lastPage,
                                     const QString &purity, QString *seed) {
    items->clear();
    const auto response = QJsonDocument::fromJson(bytes).object();
    const auto data = response.value("data");
    const auto meta = response.value("meta").toObject();
    *lastPage = meta.value("last_page").toInt(-1);
    if (!data.isArray() || *lastPage < 0 || data.toArray().size() > 24)
        return OperationResult::failure(OperationError::Arguments, QObject::tr("Unexpected Wallhaven search response."));
    if (seed) {
        static const QRegularExpression validSeed(QStringLiteral("\\A[a-zA-Z0-9]{6}\\z"));
        const auto token = meta.value("seed").toString();
        if (validSeed.match(token).hasMatch()) *seed = token;
    }
    for (const auto &entry : data.toArray()) {
        const auto result = entry.toObject();
        const auto thumbs = result.value("thumbs").toObject();
        OnlineWallpaper item{result.value("id").toString(),
            QSize(result.value("dimension_x").toInt(), result.value("dimension_y").toInt()),
            QUrl(thumbs.value("original").toString(thumbs.value("large").toString())),
            QUrl(result.value("path").toString()), {}};
        const auto rating = result.value("purity").toString();
        const bool allowed = (rating == "sfw" && (purity == "100" || purity == "110"))
                          || (rating == "sketchy" && (purity == "010" || purity == "110"));
        if (!allowed || !validId(item.id) || item.size.isEmpty()
            || !OnlineProvider::trustedUrl(item.thumbnail, "th.wallhaven.cc")
            || !OnlineProvider::trustedUrl(item.original, "w.wallhaven.cc"))
            continue;
        item.source = QUrl("https://wallhaven.cc/w/" + item.id);
        items->append(item);
    }
    return OperationResult::ok();
}

OperationResult Wallhaven::saveOriginal(const QString &directory, const QString &id, const QByteArray &bytes,
                                        QImage *image) {
    return OnlineProvider::storeOriginal(directory, validId(id) ? "wallhaven-" + id : QString(), bytes, image);
}
