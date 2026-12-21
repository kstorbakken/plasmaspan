#include "onlineprovider.h"
#include "appsettings.h"
#include "collections.h"
#include <QBuffer>
#include <QDir>
#include <QFileInfo>
#include <QImageReader>

QImage OnlineProvider::decode(const QByteArray &bytes, bool thumbnail) {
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
