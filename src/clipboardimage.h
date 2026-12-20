#ifndef WALLPAPER_SPLITTER_CLIPBOARDIMAGE_H
#define WALLPAPER_SPLITTER_CLIPBOARDIMAGE_H

#include "outputservice.h"

namespace ClipboardImage {
OperationResult read(QImage *image);
OperationResult save(const QString &root, const QImage &image);
}

#endif
