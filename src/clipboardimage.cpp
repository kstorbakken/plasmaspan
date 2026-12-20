#include "clipboardimage.h"

#include <QClipboard>
#include <QDir>
#include <QGuiApplication>
#include <QTemporaryFile>

OperationResult ClipboardImage::read(QImage *image) {
    *image = QGuiApplication::clipboard()->image();
    if (image->isNull())
        return OperationResult::failure(OperationError::ImageLayout,
            QObject::tr("No image on the clipboard. In your browser, choose Copy Image instead of Copy Image Link."));
    if (qint64(image->width()) * image->height() > 64000000)
        return OperationResult::failure(OperationError::ImageLayout,
            QObject::tr("Choose an image up to 64 megapixels."));
    image->setDevicePixelRatio(1);
    return OperationResult::ok();
}

OperationResult ClipboardImage::save(const QString &directory, const QImage &image) {
    const auto ready = OutputService::ensureOriginalsFolder(directory);
    if (!ready.success) return ready;
    const QDir folder(directory);
    QTemporaryFile file(folder.filePath("clipboard-XXXXXX.png"));
    if (!file.open() || !image.save(&file, "PNG") || !file.flush())
        return OperationResult::failure(OperationError::FileSystem,
            QObject::tr("Could not save the clipboard image in %1.").arg(folder.path()));
    file.setAutoRemove(false);
    return OperationResult::ok({file.fileName()});
}
