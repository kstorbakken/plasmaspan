#include "wallpaperpreview.h"
#include "setlibrarydialog.h"
#include "monitorlayout.h"

#include <QDBusConnection>
#include <QJsonDocument>
#include <QMessageBox>
#include <QPushButton>
#include <QTemporaryDir>
#include <QtTest>

class FakePlasmaShell : public QObject {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.PlasmaShell")
public:
    QJsonArray references;
public slots:
    QString evaluateScript(const QString &) {
        return "PLASMASPAN_REFERENCES " + QString::fromUtf8(QJsonDocument(references).toJson(QJsonDocument::Compact));
    }
};

class FakeKWin : public QObject {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.KWin")
    Q_PROPERTY(bool showingDesktop MEMBER showing)
public:
    bool showing{false};
    bool ignoreRequests{false};
    bool notifyOffFirst{false};
    int interruptions{};
    QList<bool> calls;

public slots:
    Q_NOREPLY void showDesktop(bool show) {
        calls.append(show);
        if (ignoreRequests) return;
        if (show && notifyOffFirst) {
            emit showingDesktopChanged(false);
            QTimer::singleShot(30, this, [this] {
                showing = true;
                emit showingDesktopChanged(true);
            });
            return;
        }
        showing = show;
        emit showingDesktopChanged(show);
        if (show && interruptions > 0) {
            --interruptions;
            showing = false;
            emit showingDesktopChanged(false);
        }
    }

signals:
    void showingDesktopChanged(bool showing);
};

class FakeWallpaper : public PlasmaApplicator {
public:
    int restores{};
    OperationResult captureWallpaper(QJsonArray *snapshot) override {
        snapshot->append("previous");
        return OperationResult::ok();
    }
    OperationResult apply(const QList<ScreenCrop> &, const QStringList &) override {
        return OperationResult::ok();
    }
    OperationResult restoreWallpaper(const QJsonArray &) override {
        ++restores;
        return OperationResult::ok();
    }
};

class DesktopPreviewTest : public QObject {
    Q_OBJECT
    QTemporaryDir config;
    FakeKWin kwin;
    FakePlasmaShell shell;
    FakeWallpaper wallpaper;
    QWidget editor;

    WallpaperPreview::Outcome preview(int seconds) {
        QImage image(16, 16, QImage::Format_RGB32);
        image.fill(Qt::blue);
        return WallpaperPreview(wallpaper).showOnDesktop(&editor, image,
            {{"screen", 1, image.rect(), image.rect()}}, seconds, true);
    }

private slots:
    void initTestCase() {
        if (!qEnvironmentVariableIsSet("WALLPAPER_TEST_PRIVATE_BUS"))
            QSKIP("Run via CTest in an isolated D-Bus session.");
        QVERIFY(config.isValid());
        QVERIFY(qputenv("XDG_CONFIG_HOME", QFile::encodeName(config.path())));
        QVERIFY(qputenv("XDG_DATA_HOME", QFile::encodeName(config.filePath("data"))));
        auto bus = QDBusConnection::sessionBus();
        QVERIFY(bus.registerService("org.kde.KWin"));
        QVERIFY(bus.registerObject("/KWin", &kwin, QDBusConnection::ExportAllContents));
        QVERIFY(bus.registerService("org.kde.plasmashell"));
        QVERIFY(bus.registerObject("/PlasmaShell", &shell, QDBusConnection::ExportAllSlots));
        editor.showMaximized();
    }

    void init() {
        kwin.calls.clear();
        kwin.showing = false;
        kwin.ignoreRequests = false;
        kwin.notifyOffFirst = false;
        kwin.interruptions = 0;
        wallpaper.restores = 0;
    }

    void libraryCleansUpAfterReplacement_data() {
        QTest::addColumn<bool>("inUse");
        QTest::newRow("replace") << false;
        QTest::newRow("in-use-until-applied") << true;
    }

    void libraryCleansUpAfterReplacement() {
        QFETCH(bool, inUse);
        QFile applets(config.filePath("plasma-org.kde.plasma.desktop-appletsrc"));
        QVERIFY(applets.open(QIODevice::WriteOnly));
        applets.close();
        QTemporaryDir root;
        QImage image(32, 16, QImage::Format_RGB32);
        image.fill(Qt::red);
        const QString source = root.filePath("source.png");
        QVERIFY(image.save(source));
        const auto saved = OutputService::saveManaged(image, image.size(),
            {{"old", 1, image.rect(), image.rect()}}, "source.png", source, root.path());
        QVERIFY(saved.success);
        if (inUse) shell.references.append(saved.paths.first());
        SetLibraryDialog dialog(nullptr, root.path());
        dialog.show();
        auto *recrop = dialog.findChild<QPushButton *>("recropOutdatedSets");
        QVERIFY(recrop && recrop->isVisible());
        QTimer::singleShot(0, &dialog, [] {
            auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            QVERIFY(box);
            box->button(QMessageBox::Yes)->click();
        });
        recrop->click();
        QCOMPARE(QFileInfo::exists(saved.paths.first()), inUse);
        SetLibrary library(root.path());
        const auto set = library.sets().first();
        QVERIFY(set.problem.isEmpty());
        QCOMPARE(set.manifest.contains("retiredCrops"), inUse);
        if (inUse) {
            shell.references = {};
            QVERIFY(library.applyLockScreen(set.id, MonitorLayout::connectedMonitors()).success);
            QVERIFY(!QFileInfo::exists(saved.paths.first()));
            QVERIFY(!library.sets().first().manifest.contains("retiredCrops"));
        }
        QVERIFY(QFileInfo::exists(source));
    }

    void timerRestoresWindows() {
        QCOMPARE(preview(1), WallpaperPreview::Outcome::Finished);
        QTRY_COMPARE(kwin.calls, (QList<bool>{true, false}));
        QVERIFY(!kwin.showing);
        QCOMPARE(wallpaper.restores, 1);
        QVERIFY(editor.isMaximized());
    }

    void respectsExistingShowDesktop() {
        kwin.showing = true;
        preview(1);
        QVERIFY(kwin.calls.isEmpty());
        QVERIFY(kwin.showing);
        QCOMPARE(wallpaper.restores, 1);
    }

    void offNotificationBeforeConfirmation() {
        kwin.notifyOffFirst = true;
        QElapsedTimer elapsed;
        elapsed.start();
        QCOMPARE(preview(1), WallpaperPreview::Outcome::Finished);
        QVERIFY(elapsed.elapsed() >= 900);
        QTRY_COMPARE(kwin.calls, (QList<bool>{true, false}));
        QVERIFY(!kwin.showing);
        QCOMPARE(wallpaper.restores, 1);
    }

    void interruptedStartupRetriesWithoutRestoringWallpaper() {
        kwin.interruptions = 1;
        QElapsedTimer elapsed;
        elapsed.start();
        QCOMPARE(preview(1), WallpaperPreview::Outcome::Finished);
        QVERIFY(elapsed.elapsed() >= 900);
        QTRY_COMPARE(kwin.calls, (QList<bool>{true, true, false}));
        QVERIFY(!kwin.showing);
        QCOMPARE(wallpaper.restores, 1);
    }

    void staleOffNotificationDuringPreview() {
        QTimer::singleShot(200, this, [this] {
            QVERIFY(kwin.showing);
            emit kwin.showingDesktopChanged(false);
        });
        QCOMPARE(preview(1), WallpaperPreview::Outcome::Finished);
        QTRY_COMPARE(kwin.calls, (QList<bool>{true, false}));
        QCOMPARE(wallpaper.restores, 1);
    }

    void userBringsWindowsBack() {
        QElapsedTimer elapsed;
        elapsed.start();
        QTimer::singleShot(100, this, [this] {
            QVERIFY(kwin.showing);
            QVERIFY(!editor.findChild<QPushButton *>("endPreviewButton"));
            kwin.showing = false;
            emit kwin.showingDesktopChanged(false);
        });
        QCOMPARE(preview(5), WallpaperPreview::Outcome::DesktopDismissed);
        QVERIFY(elapsed.elapsed() < 4000);
        QCOMPARE(kwin.calls, QList<bool>{true});
        QCOMPARE(wallpaper.restores, 1);
    }

    void fallsBackToCountdown_data() {
        QTest::addColumn<bool>("ignore");
        QTest::newRow("no confirmation") << true;
        QTest::newRow("interrupted twice") << false;
    }

    void fallsBackToCountdown() {
        QFETCH(bool, ignore);
        kwin.ignoreRequests = ignore;
        if (!ignore) kwin.interruptions = 2;
        bool sawCountdown = false;
        QTimer watch;
        connect(&watch, &QTimer::timeout, this, [&] {
            auto *end = editor.findChild<QPushButton *>("endPreviewButton");
            if (end && end->isVisible()) {
                sawCountdown = true;
                end->click();
            }
        });
        watch.start(20);
        QCOMPARE(preview(2), WallpaperPreview::Outcome::Finished);
        QVERIFY(sawCountdown);
        if (!ignore) QCOMPARE(kwin.calls, (QList<bool>{true, true}));
        QCOMPARE(wallpaper.restores, 1);
        QVERIFY(editor.isMaximized());
    }
};

QTEST_MAIN(DesktopPreviewTest)
#include "desktoppreview_test.moc"
