#ifndef PLASMASPAN_SETLIBRARY_H
#define PLASMASPAN_SETLIBRARY_H

#include "outputservice.h"
#include <QJsonObject>

struct MonitorInfo;
struct MonitorPreferences;

struct WallpaperSet {
    QString id;
    QString name;
    QString directory;
    QJsonObject manifest;
    QList<ScreenCrop> screens;
    QStringList paths;
    QStringList retiredPaths;
    QString problem;
};

enum class RecropMode { SavedFraming, Stretch, Panorama };

struct SetFraming {
    QRectF cropBounds;
    QSize renderedSize;
    QSize panoramaSize;
    bool sourceMappingKnown{false};

    QImage render(const QImage &source, QImage *resizeSource = nullptr) const;
    SetFraming forLayout(const QSize &size, RecropMode mode = RecropMode::SavedFraming) const;
};

class SetLibrary {
public:
    explicit SetLibrary(const QString &root = {});
    QList<WallpaperSet> sets() const;
    OperationResult load(const QString &id, WallpaperSet *set) const;
    OperationResult rename(const QString &id, const QString &name) const;
    // applicationAttempted distinguishes unusable sets from failures after
    // touching Plasma, so a slideshow can safely skip only the former.
    OperationResult reapply(const QString &id, const QList<QRect> &layout,
                            PlasmaApplicator &applicator, bool *applicationAttempted = nullptr) const;
    OperationResult applyLockScreen(const QString &id, const QList<MonitorInfo> &monitors,
                                    bool *applicationAttempted = nullptr) const;
    static bool hasLiveLockScreen();
    static bool isManagedCropFileName(const QString &name);
    static bool matchesMonitorLayout(const WallpaperSet &set, const QList<MonitorInfo> &monitors,
                                     const MonitorPreferences &preferences);
    static SetFraming framing(const WallpaperSet &set, const QImage &source);
    static OperationResult recrop(const WallpaperSet &set, const QList<MonitorInfo> &monitors,
                                  const MonitorPreferences &preferences, OutputFormat format, int jpegQuality,
                                  RecropMode mode = RecropMode::SavedFraming);
    OperationResult exportSet(const QString &id, const ExportOptions &options) const;
    OperationResult remove(const QString &id, PlasmaApplicator &applicator) const;
    void pruneUnusedCrops(const QStringList &ids, PlasmaApplicator &applicator) const;
    static QImage preview(const WallpaperSet &set, const QSize &size);
private:
    OperationResult loadManifest(const QString &id, WallpaperSet *set) const;
    QString root;
};
#endif
