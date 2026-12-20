#include "collections.h"
#include "onlinedialog.h"
#include "setlibrarydialog.h"
#include "settingsdialog.h"
#include "slideshowdialog.h"
#include "wallpapersetlist.h"
#include "wallpapersplitter.h"

#include <QBuffer>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPushButton>
#include <QTemporaryDir>
#include <QUrlQuery>
#include <QtTest>

namespace {
const QByteArray page =
    "{\"data\":[{\"id\":\"ab1234\",\"purity\":\"sfw\",\"dimension_x\":3840,\"dimension_y\":1080,"
    "\"thumbs\":{\"large\":\"https://th.wallhaven.cc/lg/ab/ab1234.jpg\"},"
    "\"path\":\"https://w.wallhaven.cc/full/ab/wallhaven-ab1234.png\"}],\"meta\":{\"last_page\":2}}";

QByteArray wallpaper() {
    QBuffer buffer;
    buffer.open(QIODevice::WriteOnly);
    QImage image(320, 90, QImage::Format_RGB32);
    image.fill(Qt::darkBlue);
    image.save(&buffer, "PNG");
    return buffer.data();
}

class Reply : public QNetworkReply {
public:
    Reply(const QNetworkRequest &request, const QByteArray &bytes, int status, QObject *parent)
        : QNetworkReply(parent), data(bytes) {
        setRequest(request);
        setUrl(request.url());
        setAttribute(QNetworkRequest::HttpStatusCodeAttribute, status);
        open(QIODevice::ReadOnly);
        QTimer::singleShot(0, this, [this] {
            if (isFinished()) return;
            emit readyRead();
            if (!isFinished()) {
                setFinished(true);
                emit finished();
            }
        });
    }
    void abort() override { setFinished(true); emit finished(); }
    qint64 bytesAvailable() const override { return data.size() + QNetworkReply::bytesAvailable(); }
    qint64 readData(char *out, qint64 size) override {
        if (data.isEmpty()) return -1;
        const auto count = qMin<qint64>(size, data.size());
        memcpy(out, data.constData(), count);
        data.remove(0, count);
        return count;
    }
private:
    QByteArray data;
};

class Network : public QNetworkAccessManager {
public:
    QList<QUrl> urls;
    int status{200};
    QNetworkReply *createRequest(Operation, const QNetworkRequest &request, QIODevice *) override {
        urls.append(request.url());
        return new Reply(request, request.url().host() == "wallhaven.cc" ? page : wallpaper(), status, this);
    }
};

class Scheduler : public SlideshowScheduler {
public:
    OperationResult enable(int) override { return OperationResult::ok(); }
    OperationResult disable() override { return OperationResult::ok(); }
    OperationResult status() override { return OperationResult::ok(); }
};

QString addSet(const QString &root, Qt::GlobalColor color) {
    QImage image(50, 50, QImage::Format_RGB32);
    image.fill(color);
    const auto result = OutputService::saveManaged(image, image.size(),
        {{"monitor", 1, image.rect(), image.rect()}}, "local.png", {}, root);
    return result.success ? QFileInfo(result.manifestPath).dir().dirName() : QString();
}
}

class CollectionsTest : public QObject {
    Q_OBJECT
    QTemporaryDir config;
private slots:
    void initTestCase() {
        QVERIFY(config.isValid());
        QVERIFY(qputenv("XDG_CONFIG_HOME", QFile::encodeName(config.path())));
    }
    void init() { AppSettings::reset(); }
    void cleanup() { AppSettings::reset(); }

    void membership() {
        QTemporaryDir temp;
        const auto a = addSet(temp.path(), Qt::red);
        const auto b = addSet(temp.path(), Qt::blue);
        QVERIFY(!a.isEmpty() && !b.isEmpty());
        Collections store(temp.path());
        QVERIFY(store.create(" Winter ", {a, b}).success);
        QVERIFY(!store.create("winter").success);
        QVERIFY(!store.create(" ").success);
        QVERIFY(!store.create("bad", {"../set"}).success);
        QVERIFY(store.create("Favorites").success);
        QVERIFY(store.addSets("Favorites", {a, a}).success);
        QVERIFY(store.rename("Winter", "Snow").success);
        QVERIFY(!store.rename("Snow", "Favorites").success);
        QVERIFY(store.removeSets("Snow", {a}).success);
        QVERIFY(SetLibrary(temp.path()).rename(a, "New name").success);
        Collections::Groups groups;
        QVERIFY(Collections(temp.path()).load(&groups).success);
        QCOMPARE(groups.value("Snow"), QStringList{b});
        QCOMPARE(groups.value("Favorites"), QStringList{a});
        QVERIFY(store.forgetDeletedSets({b}).success);
        QVERIFY(store.load(&groups).success);
        QVERIFY(groups.value("Snow").isEmpty());
        QVERIFY(store.remove("Favorites").success);
        QCOMPARE(SetLibrary(temp.path()).sets().size(), 2);
        QVERIFY(Collections(temp.filePath("other")).load(&groups).success);
        QVERIFY(groups.isEmpty());
        QFile malformed(temp.filePath("collections.json"));
        QVERIFY(malformed.open(QIODevice::WriteOnly));
        malformed.write("broken");
        malformed.close();
        QVERIFY(!store.create("Summer").success);
        QVERIFY(malformed.open(QIODevice::ReadOnly));
        QCOMPARE(malformed.readAll(), "broken");
    }

    void filterAndSlideshow() {
        QTemporaryDir temp;
        const auto a = addSet(temp.path(), Qt::red);
        const auto b = addSet(temp.path(), Qt::blue);
        QVERIFY(Collections(temp.path()).create("Red", {a}).success);
        SetLibraryDialog library(nullptr, temp.path());
        auto *filter = library.findChild<QComboBox *>("collectionFilter");
        auto *list = library.findChild<WallpaperSetList *>("setList");
        QCOMPARE(list->topLevelItemCount(), 2);
        library.findChild<QCheckBox *>("selectAllSets")->click();
        filter->setCurrentIndex(filter->findData("Red"));
        QCOMPARE(list->setIds(), QStringList{a});
        QCOMPARE(list->setIds(true), QStringList{a});
        Scheduler scheduler;
        SlideshowDialog slides(nullptr, temp.path(), temp.filePath("slides.json"), &scheduler);
        auto *choose = slides.findChild<QPushButton *>("slideshowSetsCollection");
        QVERIFY(choose && choose->menu());
        choose->menu()->actions().first()->trigger();
        auto *playlist = slides.findChild<WallpaperSetList *>("slideshowSets");
        QCOMPARE(playlist->setIds(true), QStringList{a});
        QVERIFY(slides.findChild<WallpaperSetList *>("slideshowLockScreenSets")->setIds(true).isEmpty());
        library.findChild<QPushButton *>("removeFromCollection")->click();
        QCOMPARE(list->topLevelItemCount(), 0);
        filter->setCurrentIndex(0);
        QVERIFY(list->setIds().contains(b));
        QCOMPARE(list->topLevelItemCount(), 2);
        QCOMPARE(playlist->setIds(true), QStringList{a});
    }

    void optionalBrowser() {
        QVERIFY(!AppSettings::load().onlineWallpapers);
        WallpaperSplitter initial;
        QVERIFY(!initial.findChild<QAction *>("browseOnline")->isVisible());
        SettingsDialog settings(AppSettings::load());
        settings.findChild<QCheckBox *>("onlineWallpapers")->setChecked(true);
        AppSettings::save(settings.preferences());
        WallpaperSplitter enabled;
        QVERIFY(enabled.findChild<QAction *>("browseOnline")->isVisible());
        settings.findChild<QDialogButtonBox *>()->button(QDialogButtonBox::RestoreDefaults)->click();
        QVERIFY(!settings.preferences().onlineWallpapers);
    }

    void validateSearchAndDownload() {
        const auto url = Wallhaven::searchUrl("night +sky & water", "32x9", 2);
        const QUrlQuery params(url);
        QCOMPARE(params.queryItemValue("q", QUrl::FullyDecoded), "night +sky & water");
        QCOMPARE(params.queryItemValue("purity"), "100");
        QCOMPARE(params.queryItemValue("ratios"), "32x9");
        QCOMPARE(params.queryItemValue("page"), "2");
        int pages;
        QList<OnlineWallpaper> results;
        QVERIFY(Wallhaven::parsePage(page, &results, &pages).success);
        QCOMPARE(results.size(), 1);
        QCOMPARE(pages, 2);
        QCOMPARE(results.first().thumbnail.host(), "th.wallhaven.cc");
        const auto uncropped = QByteArray(page).replace("\"large\":",
            "\"original\":\"https://th.wallhaven.cc/orig/ab/ab1234.jpg\",\"large\":");
        QVERIFY(Wallhaven::parsePage(uncropped, &results, &pages).success);
        QCOMPARE(results.first().thumbnail.path(), "/orig/ab/ab1234.jpg");
        for (const auto &invalid : {QByteArray(page).replace("sfw", "nsfw"),
                                   QByteArray(page).replace("https:", "file:"),
                                   QByteArray(page).replace("w.wallhaven.cc", "w.wallhaven.cc.example.com"),
                                   QByteArray(page).replace("ab1234", "../bad")}) {
            QVERIFY(Wallhaven::parsePage(invalid, &results, &pages).success);
            QVERIFY(results.isEmpty());
        }
        QVERIFY(!Wallhaven::parsePage("not json", &results, &pages).success);
        QTemporaryDir temp;
        QImage image;
        QVERIFY(!Wallhaven::saveOriginal(temp.path(), "ab1234", "not image data", &image).success);
        QVERIFY(!Wallhaven::saveOriginal(temp.path(), "../bad", wallpaper(), &image).success);
        QVERIFY(!QDir(temp.filePath("originals")).exists());
        const auto saved = Wallhaven::saveOriginal(temp.path(), "ab1234", wallpaper(), &image);
        QVERIFY2(saved.success, qPrintable(saved.message));
        QCOMPARE(image.size(), QSize(320, 90));
        QCOMPARE(QFileInfo(saved.paths.first()).fileName(), "wallhaven-ab1234.png");
        QCOMPARE(Wallhaven::saveOriginal(temp.path(), "ab1234", wallpaper(), &image).paths, saved.paths);
        QFile modified(saved.paths.first());
        QVERIFY(modified.open(QIODevice::WriteOnly | QIODevice::Truncate));
        modified.write("changed");
        modified.close();
        QVERIFY(!Wallhaven::saveOriginal(temp.path(), "ab1234", wallpaper(), &image).success);
        QVERIFY(modified.open(QIODevice::ReadOnly));
        QCOMPARE(modified.readAll(), "changed");
    }

    void browseAndImport() {
        QTemporaryDir temp;
        auto prefs = AppSettings::load();
        prefs.libraryDirectory = temp.path();
        prefs.onlineWallpapers = true;
        AppSettings::save(prefs);
        QVERIFY(Collections(temp.path()).create("Sky").success);
        Network network;
        OnlineDialog browser(nullptr, &network);
        browser.show();
        auto *gallery = browser.findChild<QListWidget *>("wallhavenGallery");
        auto *search = browser.findChild<QPushButton *>("wallhavenSearch");
        search->click(); // cancel an outstanding search
        QTRY_COMPARE(gallery->count(), 1);
        QTRY_VERIFY(!gallery->item(0)->icon().isNull());
        QVERIFY(gallery->visualItemRect(gallery->item(0)).height() >= gallery->iconSize().height());
        QCOMPARE(network.urls.last().host(), "th.wallhaven.cc");
        QVERIFY(SetLibrary(temp.path()).sets().isEmpty());
        gallery->setCurrentRow(0);
        browser.findChild<QComboBox *>("wallhavenCollection")->setCurrentIndex(1);
        browser.findChild<QPushButton *>("wallhavenSave")->click();
        QTRY_COMPARE(SetLibrary(temp.path()).sets().size(), 1);
        const auto set = SetLibrary(temp.path()).sets().first();
        QVERIFY(set.problem.isEmpty());
        const auto path = set.manifest.value("sourcePath").toString();
        QVERIFY(QFileInfo::exists(path));
        Collections::Groups groups;
        QVERIFY(Collections(temp.path()).load(&groups).success);
        QCOMPARE(groups.value("Sky"), QStringList{set.id});
        browser.findChild<QPushButton *>("wallhavenEdit")->click();
        QTRY_COMPARE(browser.downloadedPath(), path);
        QCOMPARE(browser.result(), int(QDialog::Accepted));
        QCOMPARE(browser.downloadedImage().size(), QSize(320, 90));
        QCOMPARE(SetLibrary(temp.path()).sets().size(), 1);
        network.status = 429;
        OnlineDialog limited(nullptr, &network);
        QTRY_VERIFY(limited.findChild<QLabel *>("wallhavenStatus")->text().contains("limit"));
    }
};

QTEST_MAIN(CollectionsTest)
#include "collections_test.moc"
