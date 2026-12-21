#include "onlineprovider.h"
#include "appsettings.h"
#include "collections.h"
#include <QBuffer>
#include <QDir>
#include <QFileInfo>
#include <QImageReader>
#include <QRegularExpression>
#include <QTemporaryFile>

QImage OnlineProvider::decode(const QByteArray &bytes, bool thumbnail) {
    QBuffer buffer;
    buffer.setData(bytes);
    buffer.open(QIODevice::ReadOnly);
    const bool png = bytes.startsWith("\x89PNG\r\n\x1a\n");
    const bool webp = thumbnail && bytes.startsWith("RIFF") && bytes.mid(8, 4) == "WEBP";
    if (bytes.size() > (thumbnail ? 2 : 64) * 1024 * 1024
        || (!png && !webp && !bytes.startsWith("\xff\xd8"))) return {};
    QImageReader reader(&buffer, png ? "png" : webp ? "webp" : "jpeg");
    reader.setAutoDetectImageFormat(false);
    const auto size = reader.size();
    if (size.isEmpty() || qint64(size.width()) * size.height() > (thumbnail ? 2000000 : 64000000)) return {};
    return reader.read();
}

bool OnlineProvider::trustedUrl(const QUrl &url, const QString &host) {
    return url.isValid() && url.scheme() == "https" && url.host() == host
        && url.userInfo().isEmpty() && url.port(443) == 443;
}

OperationResult OnlineProvider::saveOriginal(const QString &directory, const QString &id,
                                              const QByteArray &bytes, QImage *image) const {
    return storeOriginal(directory, settingsKey() + "-" + id, bytes, image);
}

OperationResult OnlineProvider::storeOriginal(const QString &directory, const QString &stem,
                                              const QByteArray &bytes, QImage *image) {
    static const QRegularExpression validStem(QStringLiteral(R"(\A[A-Za-z0-9_-]{1,160}\z)"));
    *image = validStem.match(stem).hasMatch() ? decode(bytes, false) : QImage();
    if (image->isNull())
        return OperationResult::failure(OperationError::ImageLayout,
            QObject::tr("Invalid or oversized image. Choose a JPEG or PNG up to 64 megapixels."));
    const auto ready = OutputService::ensureOriginalsFolder(directory);
    if (!ready.success) return ready;
    const QDir folder(directory);
    const auto path = folder.filePath(QStringLiteral("%1.%2")
        .arg(stem, bytes.startsWith("\x89PNG") ? "png" : "jpg"));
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

OperationResult OnlineProvider::prepareLayout(const QImage &image, BatchLayout layout, QImage *rendered,
                                               QList<ScreenCrop> *screens) {
    return BatchSplitter::prepare(image, MonitorLayout::connectedMonitors(),
        AppSettings::loadMonitors(), layout, rendered, screens);
}

OperationResult OnlineProvider::saveToLibrary(const QString &root, const QString &path, const QImage &image,
                                              const QString &collection, BatchLayout layout) {
    QImage rendered;
    QList<ScreenCrop> screens;
    const auto prepared = prepareLayout(image, layout, &rendered, &screens);
    if (!prepared.success) return prepared;
    const auto preferences = AppSettings::load();
    const auto saved = OutputService::saveManaged(rendered, image.size(), screens, QFileInfo(path).fileName(),
        path, root, preferences.outputFormat, preferences.jpegQuality,
        layout == BatchLayout::Panorama ? rendered.size() : QSize());
    if (!saved.success || collection.isEmpty()) return saved;
    const auto added = Collections(root).addSets(collection, {QFileInfo(saved.manifestPath).dir().dirName()});
    if (!added.success) return OperationResult::failure(added.error,
        QObject::tr("Saved to the Library, but could not add to the collection. %1").arg(added.message));
    return saved;
}
