#include "appsettings.h"

#include <QDir>
#include <QSettings>
#include <QStandardPaths>

namespace {
constexpr auto settingsOrganization = "wallpaper-splitter";
constexpr auto settingsApplication = "settings";

QString picturesDirectory() {
    const QString location = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    return location.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::HomeLocation) : location;
}

QSettings userSettings() {
    return QSettings(QSettings::NativeFormat, QSettings::UserScope,
                     QString::fromLatin1(settingsOrganization),
                     QString::fromLatin1(settingsApplication));
}

void migrateLegacySettings(QSettings &settings) {
    const QString migrationKey = QStringLiteral("meta/legacySettingsChecked");
    if (settings.value(migrationKey, false).toBool()) return;

    QSettings legacy(QSettings::NativeFormat, QSettings::UserScope,
                     QStringLiteral("kstorbakken"), QStringLiteral("Wallpaper Splitter"));
    const QStringList keys{
            QStringLiteral("folders/input"),
            QStringLiteral("folders/export"),
            QStringLiteral("output/fileNameTemplate"),
            QStringLiteral("output/collisionPolicy"),
            QStringLiteral("output/format"),
            QStringLiteral("output/jpegQuality"),
    };
    for (const QString &key : keys) {
        if (!settings.contains(key) && legacy.contains(key)) {
            settings.setValue(key, legacy.value(key));
        }
    }
    settings.setValue(migrationKey, true);
}
}

QString UserPreferences::originalsFolder() const {
    return originalsDirectory.isEmpty() ? QDir(libraryDirectory).filePath("originals") : originalsDirectory;
}

UserPreferences AppSettings::load() {
    QSettings settings = userSettings();
    migrateLegacySettings(settings);
    UserPreferences preferences;
    preferences.closeAfterApply = settings.value(QStringLiteral("behavior/closeAfterApply"), true).toBool();
    preferences.onlineWallpapers = settings.value(QStringLiteral("behavior/onlineWallpapers"), false).toBool();
    preferences.inputDirectory = settings.value(QStringLiteral("folders/input"), picturesDirectory()).toString();
    preferences.exportDirectory = settings.value(QStringLiteral("folders/export"), picturesDirectory()).toString();
    preferences.libraryDirectory = OutputService::defaultManagedRoot();
    preferences.originalsDirectory = settings.value("folders/originals").toString();
    preferences.previewSeconds = qBound(1, settings.value(QStringLiteral("behavior/previewSeconds"), 15).toInt(), 300);
    preferences.showDesktopDuringPreview = settings.value("behavior/showDesktopDuringPreview", false).toBool();
    preferences.batchLayout = static_cast<BatchLayout>(qBound(0,
            settings.value(QStringLiteral("batch/layout"), 0).toInt(), 2));
    preferences.batchToLibrary = settings.value(QStringLiteral("batch/toLibrary"), false).toBool();
    CollisionPolicy batchPolicy;
    if (OutputService::parseCollisionPolicy(settings.value(QStringLiteral("batch/collisionPolicy"),
            QStringLiteral("revision")).toString(), &batchPolicy) && batchPolicy != CollisionPolicy::Ask)
        preferences.batchCollisionPolicy = batchPolicy;
    preferences.fileNameTemplate = settings.value(QStringLiteral("output/fileNameTemplate"),
                                                  QStringLiteral("{source}-{number}")).toString();
    CollisionPolicy policy;
    if (OutputService::parseCollisionPolicy(
                settings.value(QStringLiteral("output/collisionPolicy"), QStringLiteral("ask")).toString(),
                &policy)) {
        preferences.collisionPolicy = policy;
    }
    OutputFormat format;
    if (OutputService::parseOutputFormat(
                settings.value(QStringLiteral("output/format"), QStringLiteral("automatic")).toString(),
                &format)) {
        preferences.outputFormat = format;
    }
    preferences.jpegQuality = qBound(1, settings.value(
            QStringLiteral("output/jpegQuality"), 90).toInt(), 100);
    return preferences;
}

void AppSettings::save(const UserPreferences &preferences) {
    QSettings settings = userSettings();
    migrateLegacySettings(settings);
    settings.setValue(QStringLiteral("behavior/closeAfterApply"), preferences.closeAfterApply);
    settings.setValue(QStringLiteral("behavior/onlineWallpapers"), preferences.onlineWallpapers);
    settings.setValue(QStringLiteral("folders/input"), preferences.inputDirectory);
    settings.setValue(QStringLiteral("folders/export"), preferences.exportDirectory);
    settings.setValue(QStringLiteral("folders/library"), preferences.libraryDirectory);
    settings.setValue("folders/originals", preferences.originalsDirectory);
    settings.setValue(QStringLiteral("behavior/previewSeconds"), preferences.previewSeconds);
    settings.setValue("behavior/showDesktopDuringPreview", preferences.showDesktopDuringPreview);
    settings.setValue(QStringLiteral("batch/layout"), int(preferences.batchLayout));
    settings.setValue(QStringLiteral("batch/toLibrary"), preferences.batchToLibrary);
    settings.setValue(QStringLiteral("batch/collisionPolicy"), OutputService::collisionPolicyName(preferences.batchCollisionPolicy));
    settings.setValue(QStringLiteral("output/fileNameTemplate"), preferences.fileNameTemplate);
    settings.setValue(QStringLiteral("output/collisionPolicy"),
                      OutputService::collisionPolicyName(preferences.collisionPolicy));
    settings.setValue(QStringLiteral("output/format"),
                      OutputService::outputFormatName(preferences.outputFormat));
    settings.setValue(QStringLiteral("output/jpegQuality"), preferences.jpegQuality);
}

void AppSettings::reset() {
    QSettings settings = userSettings();
    migrateLegacySettings(settings);
    settings.remove(QStringLiteral("folders"));
    settings.remove(QStringLiteral("output"));
    settings.remove(QStringLiteral("behavior"));
    settings.remove(QStringLiteral("batch"));
    settings.remove(QStringLiteral("online"));
}

QString AppSettings::onlineService() {
    return userSettings().value("online/service", "wallhaven").toString();
}

void AppSettings::saveOnlineService(const QString &service) {
    userSettings().setValue("online/service", service);
}

BatchLayout AppSettings::onlineLayout() {
    bool valid = false;
    const auto value = userSettings().value("online/saveLayout").toInt(&valid);
    if (valid && (value == int(BatchLayout::Centered) || value == int(BatchLayout::Stretch)))
        return static_cast<BatchLayout>(value);
    return BatchLayout::Panorama;
}

void AppSettings::saveOnlineLayout(BatchLayout layout) {
    userSettings().setValue("online/saveLayout", int(layout));
}

OnlinePreferences AppSettings::loadOnline(const QString &service) {
    QSettings settings = userSettings();
    settings.beginGroup("online/" + service);
    return {settings.value("filters").toMap(), settings.value("presets").toMap()};
}

void AppSettings::saveOnline(const QString &service, const OnlinePreferences &preferences) {
    QSettings settings = userSettings();
    settings.beginGroup("online/" + service);
    settings.setValue("filters", preferences.filters);
    settings.setValue("presets", preferences.presets);
}

namespace {
MonitorPreferences readMonitorPreferences(QSettings &settings) {
    MonitorPreferences preferences;
    preferences.enabled = settings.value("physicalSizing", false).toBool();
    for (const auto &id : settings.childGroups()) {
        settings.beginGroup(id);
        const QSizeF size = settings.value("millimeters").toSizeF();
        const QPointF position = settings.value("position").toPointF();
        if (MonitorLayout::validSize(size))
            preferences.measurements.insert(id, {size, position, settings.value("portrait", false).toBool()});
        settings.endGroup();
    }
    return preferences;
}

void writeMonitorPreferences(QSettings &settings, const MonitorPreferences &preferences) {
    settings.setValue("physicalSizing", preferences.enabled);
    for (auto it = preferences.measurements.cbegin(); it != preferences.measurements.cend(); ++it) {
        settings.beginGroup(it.key());
        settings.setValue("millimeters", it->millimeters);
        settings.setValue("position", it->position);
        settings.setValue("portrait", it->portrait);
        settings.endGroup();
    }
}
}

MonitorPreferences AppSettings::loadMonitors() {
    QSettings settings = userSettings();
    settings.beginGroup("monitors");
    return readMonitorPreferences(settings);
}

void AppSettings::saveMonitors(const MonitorPreferences &preferences) {
    QSettings settings = userSettings();
    settings.beginGroup("monitors");
    writeMonitorPreferences(settings, preferences);
}

std::optional<MonitorPreferences> AppSettings::loadMonitorRestorePoint() {
    QSettings settings = userSettings();
    settings.beginGroup("monitorRestorePoint");
    if (!settings.contains("physicalSizing")) return std::nullopt;
    return readMonitorPreferences(settings);
}

bool AppSettings::saveMonitorRestorePoint(const MonitorPreferences &preferences) {
    QSettings settings = userSettings();
    settings.beginGroup("monitorRestorePoint");
    settings.remove(QString());
    writeMonitorPreferences(settings, preferences);
    settings.sync();
    return settings.status() == QSettings::NoError;
}
