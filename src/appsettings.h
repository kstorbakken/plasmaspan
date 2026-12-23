#ifndef PLASMASPAN_APPSETTINGS_H
#define PLASMASPAN_APPSETTINGS_H

#include "outputservice.h"
#include "batchsplitter.h"
#include "monitorlayout.h"

#include <QVariantMap>
#include <optional>

struct UserPreferences {
    bool closeAfterApply{true};
    bool onlineWallpapers{false};
    QString inputDirectory;
    QString exportDirectory;
    QString libraryDirectory;
    QString originalsDirectory;
    QString originalsFolder() const;
    int previewSeconds{15};
    bool showDesktopDuringPreview{false};
    BatchLayout batchLayout{BatchLayout::Centered};
    bool batchToLibrary{false};
    CollisionPolicy batchCollisionPolicy{CollisionPolicy::Revision};
    QString fileNameTemplate{QStringLiteral("{source}-{number}")};
    CollisionPolicy collisionPolicy{CollisionPolicy::Ask};
    OutputFormat outputFormat{OutputFormat::Automatic};
    int jpegQuality{90};
};

struct OnlinePreferences {
    QVariantMap filters;
    QVariantMap presets;
};

class AppSettings {
public:
    static UserPreferences load();
    static void save(const UserPreferences &preferences);
    static void reset();
    static QString onlineService();
    static void saveOnlineService(const QString &service);
    static int onlineColumns();
    static void saveOnlineColumns(int columns);
    static BatchLayout onlineLayout();
    static void saveOnlineLayout(BatchLayout layout);
    static OnlinePreferences loadOnline(const QString &service);
    static void saveOnline(const QString &service, const OnlinePreferences &preferences);
    static MonitorPreferences loadMonitors();
    static void saveMonitors(const MonitorPreferences &preferences);
    static std::optional<MonitorPreferences> loadMonitorRestorePoint();
    static bool saveMonitorRestorePoint(const MonitorPreferences &preferences);
};

#endif
