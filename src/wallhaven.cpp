#include "wallhaven.h"
#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QTemporaryFile>
#include <QUrlQuery>

namespace {
bool validId(const QString &id) {
    static const QRegularExpression pattern(QStringLiteral("\\A[a-z0-9]{6}\\z"));
    return pattern.match(id).hasMatch();
}

bool trustedUrl(const QUrl &url, const QString &host) {
    return url.isValid() && url.scheme() == "https" && url.host() == host
        && url.userInfo().isEmpty() && url.port(443) == 443;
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
            || !trustedUrl(item.thumbnail, "th.wallhaven.cc") || !trustedUrl(item.original, "w.wallhaven.cc"))
            continue;
        item.source = QUrl("https://wallhaven.cc/w/" + item.id);
        items->append(item);
    }
    return OperationResult::ok();
}

OperationResult Wallhaven::saveOriginal(const QString &root, const QString &id, const QByteArray &bytes,
                                        QImage *image) {
    *image = validId(id) ? OnlineProvider::decode(bytes, false) : QImage();
    if (image->isNull())
        return OperationResult::failure(OperationError::ImageLayout,
            QObject::tr("Invalid or oversized image. Choose a JPEG or PNG up to 64 megapixels."));
    const QDir folder(QDir(root).filePath("originals"));
    if (QFileInfo(folder.path()).isSymLink() || !QDir().mkpath(folder.path()))
        return OperationResult::failure(OperationError::FileSystem, QObject::tr("Cannot create the originals folder."));
    const auto path = folder.filePath(QStringLiteral("wallhaven-%1.%2")
        .arg(id, bytes.startsWith("\x89PNG") ? "png" : "jpg"));
    QFile existing(path);
    if (QFileInfo(existing).isFile() && !QFileInfo(existing).isSymLink() && existing.size() == bytes.size()
        && existing.open(QIODevice::ReadOnly) && existing.readAll() == bytes)
        return OperationResult::ok({path});
    // Publish the complete download without overwriting any existing source file.
    QTemporaryFile file(folder.filePath(".download-XXXXXX"));
    if (!file.open() || file.write(bytes) != bytes.size() || !file.flush() || !file.rename(path))
        return OperationResult::failure(OperationError::FileSystem,
            QObject::tr("Cannot save the original to %1: %2").arg(path, file.errorString()));
    file.setAutoRemove(false);
    return OperationResult::ok({path});
}
