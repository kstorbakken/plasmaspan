#ifndef WALLPAPER_SPLITTER_WALLPAPERPREVIEW_H
#define WALLPAPER_SPLITTER_WALLPAPERPREVIEW_H

#include "outputservice.h"
#include <QTemporaryDir>
#include <QLockFile>
#include <optional>

class QWidget;

// Owns temporary crops until Plasma has confirmed restoration.
class WallpaperPreview {
public:
    explicit WallpaperPreview(PlasmaApplicator &applicator);
    ~WallpaperPreview();
    OperationResult start(const QImage &image, const QList<ScreenCrop> &screens);
    OperationResult showCrops(const QList<CropArtifact> &artifacts);
    OperationResult finish();
    bool active() const { return !snapshot.isEmpty(); }
    static QString lockPath();
    enum class Outcome { Failed, Finished, DesktopDismissed };
    Outcome showOnDesktop(QWidget *parent, const QImage &image, const QList<ScreenCrop> &screens,
                          int seconds, bool hideAllWindows);
private:
    PlasmaApplicator &applicator;
    std::optional<QTemporaryDir> directory;
    QString displayedDirectory;
    QLockFile lock;
    QJsonArray snapshot;
};
#endif
