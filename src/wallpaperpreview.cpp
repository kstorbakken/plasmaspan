#include "wallpaperpreview.h"
#include <QDBusInterface>
#include <QDialog>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>
#include <QFileInfo>
#include <QStandardPaths>

namespace {
// Opening a countdown window would cancel KWin's Show Desktop mode. Wait for
// the timer or for the user to bring windows back, whichever comes first.
class DesktopWait final : public QEventLoop {
    Q_OBJECT
public:
    // An empty result asks the caller to use the countdown dialog instead.
    std::optional<WallpaperPreview::Outcome> run(int seconds) {
        QDBusInterface kwin("org.kde.KWin", "/KWin", "org.kde.KWin");
        if (!kwin.isValid()) return {};
        const auto showing = kwin.property("showingDesktop");
        if (!showing.isValid()) return {};
        if (!kwin.connection().connect(kwin.service(), kwin.path(), kwin.interface(),
                                       "showingDesktopChanged", this, SLOT(desktopChanged(bool)))) return {};
        QTimer timer;
        timer.setSingleShot(true);
        connect(&timer, &QTimer::timeout, this, &QEventLoop::quit);
        const bool alreadyShowing = showing.toBool();
        for (int attempt = 0; attempt < 2; ++attempt) {
            if (!alreadyShowing) {
                // A late "off" signal from a previous transition cannot end a
                // preview that hasn't started. Wait for "on" or the deadline.
                waitingForShow = true;
                timer.start(1000);
                kwin.call(QDBus::NoBlock, "showDesktop", true);
                const bool confirmed = waitForChange();
                if (!kwin.property("showingDesktop").toBool()) {
                    if (confirmed) continue; // Switched back during startup.
                    kwin.call(QDBus::NoBlock, "showDesktop", false);
                    return {};
                }
            }

            waitingForShow = false;
            QElapsedTimer visible;
            visible.start();
            timer.start(seconds * 1000);
            // Ignore stale "off" notifications without extending the timer.
            bool dismissed = false;
            while (waitForChange()) {
                if (!kwin.property("showingDesktop").toBool()) {
                    dismissed = true;
                    break;
                }
            }
            if (!dismissed) {
                if (!alreadyShowing) kwin.call(QDBus::NoBlock, "showDesktop", false);
                return WallpaperPreview::Outcome::Finished;
            }
            // A reversal in the first few frames can leave no visible preview.
            // Retry once with the same crops, then use the normal countdown.
            if (alreadyShowing || visible.elapsed() >= 75)
                return WallpaperPreview::Outcome::DesktopDismissed;
        }
        return {};
    }

private slots:
    void desktopChanged(bool showing) {
        if (showing == waitingForShow) exit(StateChanged);
    }
private:
    static constexpr int StateChanged = 1;
    bool waitingForShow{false};
    bool waitForChange() { return exec(QEventLoop::ExcludeUserInputEvents) == StateChanged; }
};
}

QString WallpaperPreview::lockPath() {
    return QDir(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation))
            .filePath("wallpaper-splitter/preview.lock");
}

WallpaperPreview::WallpaperPreview(PlasmaApplicator &applicator)
    : applicator(applicator), lock(lockPath()) {
    lock.setStaleLockTime(0);
}

WallpaperPreview::~WallpaperPreview() {
    if (active() && !finish().success) directory->setAutoRemove(false);
}

OperationResult WallpaperPreview::start(const QImage &image, const QList<ScreenCrop> &screens) {
    if (active()) return OperationResult::failure(OperationError::Arguments,
                                                  QObject::tr("A preview is already active."));
    QList<CropArtifact> artifacts;
    const auto result = OutputService::createCrops(image, screens, &artifacts);
    return result.success ? showCrops(artifacts) : result;
}

OperationResult WallpaperPreview::showCrops(const QList<CropArtifact> &artifacts) {
    if (active() && snapshot.size() != artifacts.size()) {
        return OperationResult::failure(OperationError::Plasma,
                                        QObject::tr("The number of monitors changed during the preview."));
    }
    if (!active()) directory.emplace();
    if (!directory->isValid()) {
        return OperationResult::failure(OperationError::FileSystem,
                                        QObject::tr("Could not create temporary preview files."));
    }
    // New filenames make Plasma reload the wallpaper on each update.
    QTemporaryDir next(QDir(directory->path()).filePath(QStringLiteral("preview-XXXXXX")));
    if (!next.isValid()) {
        return OperationResult::failure(OperationError::FileSystem,
                                        QObject::tr("Could not create temporary preview files."));
    }
    const ExportOptions options{next.path(), QStringLiteral("preview-{number}"),
                                CollisionPolicy::Fail, OutputFormat::Png};
    const auto exported = OutputService::exportCrops(artifacts, QStringLiteral("preview"), options);
    if (!exported.success) return exported;

    if (!active()) {
        QDir().mkpath(QFileInfo(lockPath()).absolutePath());
        if (!lock.tryLock()) return OperationResult::failure(OperationError::Collision,
                                                            QObject::tr("Another wallpaper operation is in progress."));
        const auto captured = applicator.captureWallpaper(&snapshot);
        if (!captured.success || snapshot.size() != artifacts.size()) {
            snapshot = {};
            lock.unlock();
            return captured.success ? OperationResult::failure(OperationError::Plasma,
                       QObject::tr("Plasma could not save the previous wallpaper for every monitor.")) : captured;
        }
    }
    QList<ScreenCrop> screens;
    for (const auto &artifact : artifacts) screens.append(artifact.screen);
    const auto applied = applicator.apply(screens, exported.paths);
    // Keep both sets of files if Plasma partially applied an update and restoration fails.
    next.setAutoRemove(false);
    if (!applied.success) {
        const auto restored = finish();
        if (!restored.success) return OperationResult::failure(OperationError::Plasma,
                applied.message + '\n' + restored.message);
        return applied;
    }
    if (!displayedDirectory.isEmpty()) QDir(displayedDirectory).removeRecursively();
    displayedDirectory = next.path();
    return applied;
}

OperationResult WallpaperPreview::finish() {
    if (!active()) return OperationResult::ok();
    const auto result = applicator.restoreWallpaper(snapshot);
    if (result.success) {
        snapshot = {};
        directory.reset();
        displayedDirectory.clear();
        lock.unlock();
    }
    return result;
}

WallpaperPreview::Outcome WallpaperPreview::showOnDesktop(QWidget *parent, const QImage &image,
        const QList<ScreenCrop> &screens, int seconds, bool hideAllWindows) {
    const auto started = start(image, screens);
    if (!started.success) {
        QMessageBox::critical(parent, QObject::tr("Wallpaper preview failed"), started.message);
        if (!active()) return Outcome::Failed;
    }
    std::optional<Outcome> desktopResult;
    if (started.success && hideAllWindows) desktopResult = DesktopWait().run(seconds);
    if (desktopResult) {
        const auto restored = finish();
        if (restored.success) return *desktopResult;
        QMessageBox::critical(parent, QObject::tr("Could not restore wallpaper"), restored.message);
    }
    // Every way of closing the dialog passes through restoration. A failure
    // leaves the dialog and temporary files available for another attempt.
    QDialog dialog(parent);
    dialog.setWindowTitle(QObject::tr("Wallpaper preview"));
    dialog.setWindowFlag(Qt::WindowStaysOnTopHint);
    auto *layout = new QVBoxLayout(&dialog);
    layout->setSizeConstraint(QLayout::SetFixedSize);
    auto *label = new QLabel(&dialog);
    label->setWordWrap(true);
    label->setMinimumWidth(label->fontMetrics().averageCharWidth() * 48);
    layout->addWidget(label);
    auto *end = new QPushButton(QObject::tr("End Preview"), &dialog);
    end->setObjectName(QStringLiteral("endPreviewButton"));
    layout->addWidget(end);
    int remaining = seconds;
    const auto updateLabel = [&] {
        label->setText(remaining == 1 ? QObject::tr("Your previous wallpaper will return in 1 second.")
                                      : QObject::tr("Your previous wallpaper will return in %1 seconds.").arg(remaining));
    };
    updateLabel();
    QTimer timer;
    timer.setInterval(1000);
    QObject::connect(end, &QPushButton::clicked, &dialog, &QDialog::accept);
    QObject::connect(&timer, &QTimer::timeout, &dialog, [&] {
        if (--remaining <= 0) dialog.accept();
        else updateLabel();
    });
    if (desktopResult)
        label->setText(QObject::tr("The previous wallpaper could not be restored. Click End Preview to retry."));
    else
        timer.start();
    // The online browser is a modal child of the editor. Minimize the whole
    // window group so the editor doesn't obscure the wallpaper behind it.
    QWidget *owner = parent->parentWidget() ? parent->parentWidget()->window() : nullptr;
    const auto state = parent->windowState();
    const auto ownerState = owner ? owner->windowState() : Qt::WindowStates{};
    parent->showMinimized();
    if (owner) owner->showMinimized();
    for (;;) {
        dialog.exec();
        timer.stop();
        const auto restored = finish();
        if (restored.success) break;
        QMessageBox::critical(&dialog, QObject::tr("Could not restore wallpaper"), restored.message);
        label->setText(QObject::tr("The previous wallpaper could not be restored. Click End Preview to retry."));
    }
    if (owner) owner->setWindowState(ownerState);
    parent->setWindowState(state);
    parent->raise();
    parent->activateWindow();
    return started.success ? desktopResult.value_or(Outcome::Finished) : Outcome::Failed;
}

#include "wallpaperpreview.moc"
