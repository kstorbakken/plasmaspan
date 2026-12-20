#include "wallhaven.h"
#include "appsettings.h"
#include "collections.h"
#include <QBuffer>
#include <QDir>
#include <QImageReader>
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

QUrl Wallhaven::searchUrl(const QString &query, const QString &ratio, int page) {
    QUrl url("https://wallhaven.cc/api/v1/search");
    QUrlQuery params;
    if (!query.isEmpty()) params.addQueryItem("q", QString::fromLatin1(QUrl::toPercentEncoding(query)));
    if (!ratio.isEmpty()) params.addQueryItem("ratios", ratio);
    params.addQueryItem("purity", "100");
    params.addQueryItem("sorting", query.isEmpty() ? "date_added" : "relevance");
    params.addQueryItem("page", QString::number(page));
    url.setQuery(params);
    return url;
}

OperationResult Wallhaven::parsePage(const QByteArray &bytes, QList<OnlineWallpaper> *items, int *lastPage) {
    items->clear();
    const auto response = QJsonDocument::fromJson(bytes).object();
    const auto data = response.value("data");
    const auto meta = response.value("meta").toObject();
    *lastPage = meta.value("last_page").toInt(-1);
    if (!data.isArray() || *lastPage < 0 || data.toArray().size() > 24)
        return OperationResult::failure(OperationError::Arguments, QObject::tr("Unexpected Wallhaven search response."));
    for (const auto &entry : data.toArray()) {
        const auto result = entry.toObject();
        const auto thumbs = result.value("thumbs").toObject();
        OnlineWallpaper item{result.value("id").toString(),
            QSize(result.value("dimension_x").toInt(), result.value("dimension_y").toInt()),
            QUrl(thumbs.value("original").toString(thumbs.value("large").toString())),
            QUrl(result.value("path").toString())};
        if (result.value("purity").toString() != "sfw" || !validId(item.id) || item.size.isEmpty()
            || !trustedUrl(item.thumbnail, "th.wallhaven.cc") || !trustedUrl(item.original, "w.wallhaven.cc"))
            continue;
        items->append(item);
    }
    return OperationResult::ok();
}

QImage Wallhaven::decode(const QByteArray &bytes, bool thumbnail) {
    QBuffer buffer;
    buffer.setData(bytes);
    buffer.open(QIODevice::ReadOnly);
    const bool png = bytes.startsWith("\x89PNG\r\n\x1a\n");
    if (bytes.size() > (thumbnail ? 2 : 64) * 1024 * 1024
        || (!png && !bytes.startsWith("\xff\xd8"))) return {};
    QImageReader reader(&buffer, png ? "png" : "jpeg");
    reader.setAutoDetectImageFormat(false);
    const auto size = reader.size();
    if (size.isEmpty() || qint64(size.width()) * size.height() > (thumbnail ? 2000000 : 64000000)) return {};
    return reader.read();
}

OperationResult Wallhaven::saveOriginal(const QString &root, const QString &id, const QByteArray &bytes,
                                        QImage *image) {
    *image = validId(id) ? decode(bytes, false) : QImage();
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

OperationResult Wallhaven::saveToLibrary(const QString &root, const QString &path, const QImage &image,
                                         const QString &collection) {
    QImage rendered;
    QList<ScreenCrop> screens;
    const auto prepared = BatchSplitter::prepare(image, MonitorLayout::connectedMonitors(),
        AppSettings::loadMonitors(), BatchLayout::Panorama, &rendered, &screens);
    if (!prepared.success) return prepared;
    const auto preferences = AppSettings::load();
    const auto saved = OutputService::saveManaged(rendered, image.size(), screens, QFileInfo(path).fileName(),
        path, root, preferences.outputFormat, preferences.jpegQuality, rendered.size());
    if (!saved.success || collection.isEmpty()) return saved;
    const auto added = Collections(root).addSets(collection, {QFileInfo(saved.manifestPath).dir().dirName()});
    if (!added.success) return OperationResult::failure(added.error,
        QObject::tr("Saved to the Library, but could not add to the collection. %1").arg(added.message));
    return saved;
}
