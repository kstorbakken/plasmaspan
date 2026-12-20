#ifndef WALLPAPER_SPLITTER_CLIPBOARDIMAGE_H
#define WALLPAPER_SPLITTER_CLIPBOARDIMAGE_H

#include "outputservice.h"

namespace ClipboardImage {
OperationResult read(QImage *image);
OperationResult save(const QString &directory, const QImage &image);
}

#endif
