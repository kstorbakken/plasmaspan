#ifndef PLASMASPAN_CLIPBOARDIMAGE_H
#define PLASMASPAN_CLIPBOARDIMAGE_H

#include "outputservice.h"

namespace ClipboardImage {
OperationResult read(QImage *image);
OperationResult save(const QString &directory, const QImage &image);
}

#endif
