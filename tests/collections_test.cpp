#include "collections.h"
#include "onlinedialog.h"
#include "onlinegallery.h"
#include "wallhaven.h"
#include "galleryproviders.h"
#include "setlibrarydialog.h"
#include "settingsdialog.h"
#include "slideshowdialog.h"
#include "wallpapersetlist.h"
#include "mainwindow.h"

#include <QBuffer>
#include <QCheckBox>
#include <QClipboard>
#include <QScrollBar>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QInputDialog>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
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
    for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < 60; ++x) image.setPixelColor(x, y, Qt::red);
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

const QByteArray panoPage =
    "{\"pictures\":["
    "{\"name\":\"20260625_202519_H2-1\",\"title\":\"Evening Lake\",\"heights\":[1080,1440],\"screens\":2,"
    "\"season\":\"summer\",\"daytime\":\"evening\"},"
    "{\"name\":\"../bad\",\"heights\":[1080,1440],\"screens\":2},"
    "{\"name\":\"20260625_202519_H1-1\",\"heights\":[1080,1440],\"screens\":1}]}";

const QByteArray huePage =
    "{\"count\":1,\"wallpapers\":[{"
    "\"id\":\"aug142026-2\",\"width\":7680,\"height\":2160,\"media\":\"image\",\"format\":\"superwide\","
    "\"work\":{\"title\":\"Blue Lake\",\"url\":\"https://perfecthue.com/wallpapers/blue-lake\"},"
    "\"thumb\":\"https://perfecthue.com/stream/thumbs/aug142026-2.webp\","
    "\"url\":\"https://perfecthue.com/stream/content/aug142026-2.png\"}]}";

const QByteArray commonsPage =
    "{\"continue\":{\"gsroffset\":24,\"continue\":\"gsroffset||\"},"
    "\"query\":{\"pages\":[{\"pageid\":123,\"index\":1,\"title\":\"File:Lake.jpg\",\"imageinfo\":[{"
    "\"url\":\"https://upload.wikimedia.org/wikipedia/commons/a/ab/Lake.jpg\","
    "\"thumburl\":\"https://thumb.wikimedia.org/wikipedia/commons/thumb/a/ab/Lake.jpg/500px-Lake.jpg\","
    "\"descriptionurl\":\"https://commons.wikimedia.org/wiki/File:Lake.jpg\","
    "\"width\":9000,\"height\":2700,\"size\":10000000,\"mime\":\"image/jpeg\"}]}]}}";

class GalleryNetwork : public QNetworkAccessManager {
public:
    QList<QNetworkRequest> requests;
    int hueStatus{200};
    QNetworkReply *createRequest(Operation, const QNetworkRequest &request, QIODevice *) override {
        requests.append(request);
        const auto url = request.url();
        if (url.path() == "/api/v1/wallpapers") return new Reply(request, huePage, hueStatus, this);
        if (url.path() == "/data/all.json") return new Reply(request, panoPage, 200, this);
        if (url.path() == "/w/api.php") return new Reply(request, commonsPage, 200, this);
        if (url.host() == "wallhaven.cc") return new Reply(request, page, 200, this);
        return new Reply(request, wallpaper(), 200, this);
    }
};

class PreviewDesktop : public PlasmaApplicator {
public:
    int restores{};
    QList<QImage> crops;
    QStringList temporaryFiles;
    OperationResult captureWallpaper(QJsonArray *snapshot) override {
        for (const auto &monitor : MonitorLayout::connectedMonitors()) snapshot->append(monitor.name);
        return OperationResult::ok();
    }
    OperationResult apply(const QList<ScreenCrop> &, const QStringList &paths) override {
        temporaryFiles = paths;
        crops.clear();
        for (const auto &path : paths) crops.append(QImage(path));
        return OperationResult::ok();
    }
    OperationResult restoreWallpaper(const QJsonArray &) override {
        ++restores;
        return OperationResult::ok();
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
        QVERIFY(Collections(temp.path()).create("Blue", {b}).success);
        Scheduler scheduler;
        SlideshowDialog slides(nullptr, temp.path(), temp.filePath("slides.json"), &scheduler);
        auto *choose = slides.findChild<QComboBox *>("slideshowSetsCollection");
        auto *lockFilter = slides.findChild<QComboBox *>("slideshowLockScreenSetsCollection");
        QVERIFY(choose && lockFilter);
        auto *playlist = slides.findChild<WallpaperSetList *>("slideshowSets");
        choose->setCurrentText("Red");
        QCOMPARE(lockFilter->currentIndex(), 0);
        QVERIFY(playlist->setIds(true).isEmpty());
        auto *all = slides.findChild<QPushButton *>("slideshowSetsSelectAll");
        all->click();
        QCOMPARE(playlist->setIds(true), QStringList{a});
        choose->setCurrentText("Blue");
        QCOMPARE(playlist->setIds(true), QStringList{a});
        all->click();
        QCOMPARE(playlist->setIds(true).size(), 2);
        slides.findChild<QPushButton *>("slideshowSetsClear")->click();
        QCOMPARE(playlist->setIds(true), QStringList{a});
        choose->setCurrentIndex(0);
        QVERIFY(!playlist->topLevelItem(0)->isHidden() && !playlist->topLevelItem(1)->isHidden());
        QVERIFY(slides.findChild<WallpaperSetList *>("slideshowLockScreenSets")->setIds(true).isEmpty());
        library.findChild<QPushButton *>("removeFromCollection")->click();
        QCOMPARE(list->topLevelItemCount(), 0);
        filter->setCurrentIndex(0);
        QVERIFY(list->setIds().contains(b));
        QCOMPARE(list->topLevelItemCount(), 2);
        QCOMPARE(playlist->setIds(true), QStringList{a});
    }

    void filteredPlaybackOrder() {
        QTemporaryDir temp;
        const auto a = addSet(temp.path(), Qt::red);
        const auto b = addSet(temp.path(), Qt::green);
        const auto c = addSet(temp.path(), Qt::blue);
        QVERIFY(Collections(temp.path()).create("Ends", {a, c}).success);
        Scheduler scheduler;
        const auto file = temp.filePath("slides.json");
        SlideshowSettings settings;
        settings.setIds = {a, b, c};
        Slideshow slideshow(file, temp.path());
        QVERIFY(slideshow.configure(settings, scheduler).success);
        SlideshowDialog slides(nullptr, temp.path(), file, &scheduler);
        auto *playlist = slides.findChild<WallpaperSetList *>("slideshowSets");
        slides.findChild<QComboBox *>("slideshowSetsCollection")->setCurrentText("Ends");
        QVERIFY(slides.findChild<QPushButton *>("slideshowNext")->isEnabled());
        playlist->showPlaybackOrder(settings.setIds);
        QVERIFY(playlist->topLevelItem(1)->isHidden());
        playlist->setCurrentItem(playlist->topLevelItem(0));
        playlist->moveCurrent(1);
        QCOMPARE(playlist->setIds(), (QStringList{b, c, a}));
        QVERIFY(playlist->topLevelItem(0)->isHidden());
        slides.findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Save)->click();
        QVERIFY(slideshow.load(&settings).success);
        QCOMPARE(settings.setIds, (QStringList{b, c, a}));
    }

    void previewWindowPreference() {
        QVERIFY(!AppSettings::load().showDesktopDuringPreview);
        SettingsDialog settings(AppSettings::load());
        settings.findChild<QCheckBox *>("showDesktopDuringPreview")->click();
        AppSettings::save(settings.preferences());
        SettingsDialog reopened(AppSettings::load());
        QVERIFY(reopened.preferences().showDesktopDuringPreview);
        reopened.findChild<QDialogButtonBox *>()->button(QDialogButtonBox::RestoreDefaults)->click();
        QVERIFY(!reopened.preferences().showDesktopDuringPreview);
    }

    void optionalBrowser() {
        QVERIFY(!AppSettings::load().onlineWallpapers);
        MainWindow initial;
        QVERIFY(!initial.findChild<QAction *>("browseOnline")->isVisible());
        SettingsDialog settings(AppSettings::load());
        settings.findChild<QCheckBox *>("onlineWallpapers")->setChecked(true);
        AppSettings::save(settings.preferences());
        MainWindow enabled;
        QVERIFY(enabled.findChild<QAction *>("browseOnline")->isVisible());
        settings.findChild<QDialogButtonBox *>()->button(QDialogButtonBox::RestoreDefaults)->click();
        QVERIFY(!settings.preferences().onlineWallpapers);
    }

    void originalsFolderSettings() {
        QTemporaryDir temp;
        auto preferences = AppSettings::load();
        preferences.libraryDirectory = temp.filePath("library");
        QCOMPARE(preferences.originalsFolder(), temp.filePath("library/originals"));
        SettingsDialog settings(preferences);
        auto *folder = settings.findChild<QLineEdit *>("originalsDirectory");
        QVERIFY(folder && folder->text().isEmpty());
        QCOMPARE(folder->placeholderText(), preferences.originalsFolder());
        settings.findChild<QLineEdit *>("libraryDirectory")->setText(temp.filePath("other"));
        QCOMPARE(folder->placeholderText(), temp.filePath("other/originals"));
        const auto custom = temp.filePath("Pictures/Original images");
        folder->setText(custom);
        settings.findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
        QCOMPARE(settings.result(), int(QDialog::Accepted));
        QVERIFY(QDir(custom).exists());
        AppSettings::save(settings.preferences());
        QCOMPARE(AppSettings::load().originalsFolder(), custom);
        QCOMPARE(AppSettings::load().libraryDirectory, temp.filePath("other"));
        SettingsDialog reopened(AppSettings::load());
        QCOMPARE(reopened.findChild<QLineEdit *>("originalsDirectory")->text(), custom);
        reopened.findChild<QLineEdit *>("originalsDirectory")->clear();
        QCOMPARE(reopened.preferences().originalsFolder(), temp.filePath("other/originals"));
        reopened.findChild<QLineEdit *>("originalsDirectory")->setText(custom);
        reopened.findChild<QDialogButtonBox *>()->button(QDialogButtonBox::RestoreDefaults)->click();
        QVERIFY(reopened.preferences().originalsDirectory.isEmpty());
        QVERIFY(!OutputService::ensureOriginalsFolder("relative").success);
        QFile file(temp.filePath("file"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.close();
        QVERIFY(!OutputService::ensureOriginalsFolder(file.fileName()).success);
    }

    void validateSearchAndDownload() {
        const auto url = Wallhaven::searchUrl("night +sky & water", {{"ratios", "32x9"}}, 2);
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
        const auto originals = temp.filePath("originals");
        QImage image;
        QVERIFY(!Wallhaven::saveOriginal(originals, "ab1234", "not image data", &image).success);
        QVERIFY(!Wallhaven::saveOriginal(originals, "../bad", wallpaper(), &image).success);
        QVERIFY(!QDir(originals).exists());
        const auto saved = Wallhaven::saveOriginal(originals, "ab1234", wallpaper(), &image);
        QVERIFY2(saved.success, qPrintable(saved.message));
        QCOMPARE(image.size(), QSize(320, 90));
        QCOMPARE(QFileInfo(saved.paths.first()).fileName(), "wallhaven-ab1234.png");
        QCOMPARE(Wallhaven::saveOriginal(originals, "ab1234", wallpaper(), &image).paths, saved.paths);
        QFile modified(saved.paths.first());
        QVERIFY(modified.open(QIODevice::WriteOnly | QIODevice::Truncate));
        modified.write("changed");
        modified.close();
        QVERIFY(!Wallhaven::saveOriginal(originals, "ab1234", wallpaper(), &image).success);
        QVERIFY(modified.open(QIODevice::ReadOnly));
        QCOMPARE(modified.readAll(), "changed");
    }

    void wallhavenFilters() {
        WallhavenProvider provider;
        provider.restoreFilters({{"categories", "000"}, {"purity", "111"}, {"ratios", "invalid"}});
        const auto defaults = provider.filters();
        QCOMPARE(defaults.value("categories").toString(), "111");
        QCOMPARE(defaults.value("purity").toString(), "100");
        QCOMPARE(defaults.value("topRange").toString(), "1M");
        QVERIFY(defaults.value("ratios").toString().isEmpty());

        provider.restoreFilters({{"categories", "101"}, {"purity", "110"}, {"ratios", "32x9"},
                                 {"resolution", "3840x1080"}, {"match", "exact"}, {"colors", "0066cc"},
                                 {"sorting", "toplist"}, {"order", "asc"}, {"topRange", "1w"}});
        provider.beginSearch("lake");
        const QUrlQuery params(provider.pageUrl(2));
        QCOMPARE(params.queryItemValue("categories"), "101");
        QCOMPARE(params.queryItemValue("purity"), "110");
        QCOMPARE(params.queryItemValue("order"), "asc");
        QCOMPARE(params.queryItemValue("topRange"), "1w");
        QCOMPARE(params.queryItemValue("sorting"), "toplist");
        QCOMPARE(params.queryItemValue("resolutions"), "3840x1080");
        QVERIFY(!params.hasQueryItem("atleast"));
        QCOMPARE(params.queryItemValue("colors"), "0066cc");
        QCOMPARE(params.queryItemValue("ratios"), "32x9");
        QCOMPARE(params.queryItemValue("page"), "2");
        const auto sketchy = QByteArray(page).replace("sfw", "sketchy");
        QList<OnlineWallpaper> items;
        int pages;
        QVERIFY(provider.readPage(sketchy, &items, &pages).success);
        QCOMPARE(items.size(), 1);
        QCOMPARE(items.first().source.toString(), "https://wallhaven.cc/w/ab1234");
        QVERIFY(provider.readPage(QByteArray(page).replace("sfw", "nsfw"), &items, &pages).success);
        QVERIFY(items.isEmpty());
        QVERIFY(Wallhaven::parsePage(sketchy, &items, &pages).success);
        QVERIFY(items.isEmpty());

        provider.restoreFilters({{"sorting", "random"}, {"purity", "010"}, {"resolution", "1920x1080"}});
        provider.beginSearch({});
        QVERIFY(provider.readPage(page, &items, &pages).success);
        QVERIFY(items.isEmpty());
        const auto seeded = QByteArray(sketchy).replace(R"("last_page":2)", R"("last_page":2,"seed":"a7Bp9Z")");
        QVERIFY(provider.readPage(seeded, &items, &pages).success);
        QCOMPARE(items.size(), 1);
        const QUrlQuery random(provider.pageUrl(2));
        QCOMPARE(random.queryItemValue("atleast"), "1920x1080");
        QVERIFY(!random.hasQueryItem("resolutions"));
        QVERIFY(!random.hasQueryItem("topRange"));
        QVERIFY(!random.hasQueryItem("order"));
        QCOMPARE(random.queryItemValue("seed"), "a7Bp9Z");
        provider.beginSearch({});
        QVERIFY(!QUrlQuery(provider.pageUrl(1)).hasQueryItem("seed"));
    }

    void stickyFiltersAndPresets() {
        Network network;
        {
            OnlineDialog browser(nullptr, &network);
            auto *service = browser.findChild<QComboBox *>("onlineService");
            QCOMPARE(service->currentData().toString(), "wallhaven");
            auto *gallery = browser.findChild<QListWidget *>("onlineGallery");
            QTRY_COMPARE(gallery->count(), 1);
            browser.findChild<QLineEdit *>("onlineQuery")->setText("lake");
            browser.findChild<QPushButton *>("onlineSearch")->click();
            browser.findChild<QCheckBox *>("wallhavenCategory1")->click();
            browser.findChild<QCheckBox *>("wallhavenCategory2")->click();
            browser.findChild<QCheckBox *>("wallhavenCategory0")->click();
            QVERIFY(browser.findChild<QCheckBox *>("wallhavenCategory0")->isChecked());
            browser.findChild<QComboBox *>("wallhavenRatio")->setCurrentIndex(2);
            browser.findChild<QComboBox *>("wallhaven_purity")->setCurrentIndex(1);
            QCOMPARE(gallery->count(), 0);
            const auto before = network.urls.size();
            QTRY_COMPARE(gallery->count(), 1);
            const QUrlQuery search(network.urls.at(before));
            QCOMPARE(search.queryItemValue("q"), "lake");
            QCOMPARE(search.queryItemValue("categories"), "100");
            QCOMPARE(search.queryItemValue("purity"), "110");
            QCOMPARE(search.queryItemValue("ratios"), "32x9");
            auto *menu = browser.findChild<QPushButton *>("filterPresets")->menu();
            menu->aboutToShow();
            QTimer::singleShot(0, [] {
                auto *input = qobject_cast<QInputDialog *>(QApplication::activeModalWidget());
                QVERIFY(input);
                input->setTextValue("Dual / blue");
                input->accept();
            });
            menu->actions().first()->trigger();
            QVERIFY(AppSettings::loadOnline("wallhaven").presets.contains("Dual / blue"));
        }
        QVERIFY(AppSettings::loadOnline("anotherService").presets.isEmpty());
        OnlineDialog reopened(nullptr, &network);
        const QUrlQuery restored(network.urls.last());
        QCOMPARE(restored.queryItemValue("purity"), "110");
        QCOMPARE(restored.queryItemValue("categories"), "100");
        QCOMPARE(restored.queryItemValue("ratios"), "32x9");
        QVERIFY(!restored.hasQueryItem("q"));
        reopened.findChild<QPushButton *>("resetFilters")->click();
        auto *gallery = reopened.findChild<QListWidget *>("onlineGallery");
        QTRY_COMPARE(gallery->count(), 1);
        const auto reset = AppSettings::loadOnline("wallhaven");
        QCOMPARE(reset.filters.value("purity").toString(), "100");
        QCOMPARE(reset.filters.value("categories").toString(), "111");
        QVERIFY(reset.filters.value("ratios").toString().isEmpty());
        QCOMPARE(reset.presets.size(), 1);
        auto *menu = reopened.findChild<QPushButton *>("filterPresets")->menu();
        menu->aboutToShow();
        const auto preset = menu->actions().at(2);
        QCOMPARE(preset->text(), "Dual / blue");
        QVERIFY(!preset->isChecked());
        preset->trigger();
        QCOMPARE(AppSettings::loadOnline("wallhaven").filters, reset.presets.first().toMap());
        menu->aboutToShow();
        QVERIFY(menu->actions().at(2)->isChecked());
        QTimer::singleShot(0, [] {
            auto *question = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            QVERIFY(question);
            question->button(QMessageBox::Yes)->click();
        });
        menu->actions().last()->menu()->actions().first()->trigger();
        QVERIFY(AppSettings::loadOnline("wallhaven").presets.isEmpty());
    }

    void panoWallCatalog() {
        PanoWallProvider provider;
        const QVariantMap selected{{"screens", 2}, {"height", 1440}, {"season", "summer"}, {"daytime", "evening"}};
        provider.restoreFilters(selected);
        provider.beginSearch("lake");
        QCOMPARE(provider.pageUrl(1), QUrl("https://panowall.net/data/all.json"));
        QList<OnlineWallpaper> items;
        int pages;
        QVERIFY(!provider.readPage("{}", &items, &pages).success);
        QVERIFY(provider.readPage(panoPage, &items, &pages).success);
        QCOMPARE(items.size(), 1);
        QCOMPARE(items.first().size, QSize(5120, 1440));
        QCOMPARE(items.first().source.path(), "/en/images/20260625_202519_H2-1.html");
        QCOMPARE(items.first().original.path(), "/images/20260625_202519_H2-1_1440p.jpg");
        QCOMPARE(items.first().thumbnail.path(), "/images/20260625_202519_H2-1_thumb.jpg");
        QVERIFY(provider.hasCachedPage());
        provider.restoreFilters({{"screens", 2}, {"height", 1440}, {"season", "winter"}});
        provider.beginSearch({});
        QVERIFY(provider.readPage({}, &items, &pages).success);
        QVERIFY(items.isEmpty());
        provider.restoreFilters(selected);
        provider.beginSearch("lake");
        QJsonArray many;
        auto photo = QJsonDocument::fromJson(panoPage).object().value("pictures").toArray().first().toObject();
        for (int i = 100; i < 125; ++i) {
            photo.insert("name", QString::number(i));
            many.append(photo);
        }
        QVERIFY(provider.readPage(QJsonDocument(QJsonObject{{"pictures", many}}).toJson(), &items, &pages).success);
        QCOMPARE(pages, 2);
        QCOMPARE(items.size(), 24);
        QCOMPARE(items.first().id, "124_1440p");
        QVERIFY(provider.readPage({}, &items, &pages, 2).success);
        QCOMPARE(items.size(), 1);
        QCOMPARE(items.first().id, "100_1440p");
    }

    void perfectHueKeyAndCatalog() {
        AppSettings::saveOnlineService("perfecthue");
        GalleryNetwork network;
        OnlineDialog browser(nullptr, &network);
        browser.show();
        auto *status = browser.findChild<QLabel *>("onlineStatus");
        auto *key = browser.findChild<QLineEdit *>("perfecthueKey");
        auto *search = browser.findChild<QPushButton *>("onlineSearch");
        auto *gallery = browser.findChild<QListWidget *>("onlineGallery");
        QCOMPARE(key->echoMode(), QLineEdit::Password);
        QVERIFY(network.requests.isEmpty());
        QVERIFY(status->text().contains("API key"));
        key->setText("bad key");
        search->click();
        QVERIFY(network.requests.isEmpty());
        key->setText("test-secret");
        QVERIFY(network.requests.isEmpty());
        network.hueStatus = 401;
        QTest::keyClick(key, Qt::Key_Return);
        QTRY_VERIFY(status->text().contains("rejected"));
        network.hueStatus = 200;
        browser.findChild<QComboBox *>("perfecthue_format")->setCurrentIndex(1);
        browser.findChild<QComboBox *>("perfecthue_sort")->setCurrentIndex(2);
        QTRY_COMPARE(gallery->count(), 1);
        const auto request = network.requests.at(1);
        QCOMPARE(request.url().host(), "perfecthue.com");
        QCOMPARE(QUrlQuery(request.url()).queryItemValue("format"), "superwide");
        QCOMPARE(QUrlQuery(request.url()).queryItemValue("sort"), "hue");
        QCOMPARE(request.rawHeader("Authorization"), "Bearer test-secret");
        QVERIFY(!request.url().toString().contains("test-secret"));
        const auto filters = AppSettings::loadOnline("perfecthue").filters;
        QCOMPARE(filters, (QVariantMap{{"format", "superwide"}, {"sort", "hue"}}));
        auto *query = browser.findChild<QLineEdit *>("onlineQuery");
        query->setText("mountain");
        search->click();
        QCOMPARE(gallery->count(), 0);
        query->setText("lake");
        search->click();
        QCOMPARE(gallery->count(), 1);
        QCOMPARE(network.requests.size(), 4); // two catalog attempts, two thumbnails
        key->clear();
        QCOMPARE(gallery->count(), 0);
        key->setText("another-key");
        search->click();
        QCOMPARE(network.requests.last().rawHeader("Authorization"), "Bearer another-key");
        auto *service = browser.findChild<QComboBox *>("onlineService");
        service->setCurrentIndex(service->findData("commons")); // cancel in-flight Hue results
        QTRY_COMPARE(gallery->count(), 1);
        QCOMPARE(gallery->item(0)->data(OnlineGallery::DimensionsRole).toSize(), QSize(9000, 2700));
        for (const auto &req : std::as_const(network.requests))
            if (req.url().path() != "/api/v1/wallpapers") QVERIFY(!req.hasRawHeader("Authorization"));
        QCOMPARE(AppSettings::onlineService(), "commons");
        OnlineDialog reopened(nullptr, &network);
        QCOMPARE(reopened.findChild<QComboBox *>("onlineService")->currentData().toString(), "commons");
        QVERIFY(reopened.findChild<QLineEdit *>("perfecthueKey")->text().isEmpty());
        QCOMPARE(network.requests.last().url().host(), "commons.wikimedia.org");
    }

    void commonsSearchAndValidation() {
        CommonsProvider provider;
        provider.restoreFilters({{"size", "5120x1440"}, {"mime", "image/jpeg"}, {"sort", "create_timestamp_desc"}});
        provider.beginSearch("a+b & lake");
        const QUrlQuery query(provider.pageUrl(1));
        const auto terms = query.queryItemValue("gsrsearch", QUrl::FullyDecoded);
        QVERIFY(terms.contains("a+b & lake"));
        QVERIFY(terms.contains("Quality images of panoramas"));
        QVERIFY(terms.contains("filew:>5120 fileh:>1440 filemime:image/jpeg"));
        QCOMPARE(query.queryItemValue("gsrsort"), "create_timestamp_desc");
        QList<OnlineWallpaper> items;
        int pages;
        QVERIFY(provider.readPage(commonsPage, &items, &pages).success);
        QCOMPARE(items.size(), 1);
        QCOMPARE(items.first().title, "Lake.jpg");
        QCOMPARE(items.first().source.host(), "commons.wikimedia.org");
        QCOMPARE(pages, 2);
        QCOMPARE(QUrlQuery(provider.pageUrl(2)).queryItemValue("gsroffset"), "24");
        QVERIFY(provider.readPage(R"({"batchcomplete":true})", &items, &pages, 2).success);
        QCOMPARE(pages, 2);
        QVERIFY(items.isEmpty());
        QVERIFY(!provider.readPage("{}", &items, &pages).success);
        const auto error = provider.readPage(R"({"error":{"info":"Try later"}})", &items, &pages);
        QVERIFY(!error.success && error.message.contains("Try later"));
        for (const auto &invalid : {QByteArray(commonsPage).replace("9000", "90000"),
                                    QByteArray(commonsPage).replace("image/jpeg", "image/svg+xml"),
                                    QByteArray(commonsPage).replace("upload.wikimedia.org", "upload.wikimedia.org.invalid"),
                                    QByteArray(commonsPage).replace("thumb.wikimedia.org", "example.com"),
                                    QByteArray(commonsPage).replace("https://commons", "http://commons")}) {
            QVERIFY(provider.readPage(invalid, &items, &pages).success);
            QVERIFY(items.isEmpty());
        }
        PerfectHueProvider hue;
        hue.beginSearch({});
        for (const auto &invalid : {QByteArray(huePage).replace("aug142026-2", "../unsafe"),
                                    QByteArray(huePage).replace("perfecthue.com/stream", "example.com/stream"),
                                    QByteArray(huePage).replace("https://", "file://"),
                                    QByteArray(huePage).replace("\"image\"", "\"video\"")}) {
            QVERIFY(hue.readPage(invalid, &items, &pages).success);
            QVERIFY(items.isEmpty());
        }
    }

    void providerImports_data() {
        QTest::addColumn<QString>("service");
        QTest::addColumn<QString>("filename");
        QTest::newRow("PanoWall") << QString("panowall") << QString("panowall-20260625_202519_H2-1_1440p.png");
        QTest::newRow("Perfect Hue") << QString("perfecthue") << QString("perfecthue-aug142026-2.png");
        QTest::newRow("Wikimedia Commons") << QString("commons") << QString("commons-123.png");
    }

    void providerImports() {
        QFETCH(QString, service);
        QFETCH(QString, filename);
        QTemporaryDir temp;
        auto prefs = AppSettings::load();
        prefs.libraryDirectory = temp.filePath("library");
        prefs.originalsDirectory = temp.filePath("downloads");
        prefs.previewSeconds = 1;
        AppSettings::save(prefs);
        QVERIFY(Collections(prefs.libraryDirectory).create("Lakes").success);
        AppSettings::saveOnline("panowall", {{{"screens", 2}, {"height", 1440}}, {}});
        GalleryNetwork network;
        PreviewDesktop desktop;
        OnlineDialog browser(nullptr, &network, &desktop);
        browser.show();
        auto *selector = browser.findChild<QComboBox *>("onlineService");
        QCOMPARE(selector->count(), 4);
        selector->setCurrentIndex(selector->findData(service));
        if (service == "perfecthue") {
            browser.findChild<QLineEdit *>("perfecthueKey")->setText("sample");
            browser.findChild<QPushButton *>("onlineSearch")->click();
        }
        auto *gallery = browser.findChild<QListWidget *>("onlineGallery");
        QTRY_COMPARE(gallery->count(), 1);
        QTRY_VERIFY(!gallery->item(0)->data(Qt::DecorationRole).value<QPixmap>().isNull());
        gallery->setCurrentRow(0);
        browser.findChild<QComboBox *>("onlineCollection")->setCurrentIndex(1);
        browser.findChild<QPushButton *>("onlinePreview")->click();
        QTRY_COMPARE(desktop.restores, 1);
        QVERIFY(!QDir(prefs.originalsDirectory).exists());
        QVERIFY(!network.requests.last().hasRawHeader("Authorization"));
        const int requests = network.requests.size();
        browser.findChild<QPushButton *>("onlineSave")->click();
        const auto sets = SetLibrary(prefs.libraryDirectory).sets();
        QCOMPARE(sets.size(), 1);
        Collections::Groups groups;
        QVERIFY(Collections(prefs.libraryDirectory).load(&groups).success);
        QCOMPARE(groups.value("Lakes"), QStringList{sets.first().id});
        browser.findChild<QPushButton *>("onlineEdit")->click();
        QCOMPARE(browser.downloadedPath(), QDir(prefs.originalsDirectory).filePath(filename));
        QCOMPARE(QImage(browser.downloadedPath()), browser.downloadedImage());
        QCOMPARE(network.requests.size(), requests);
    }

    void responsiveGallery() {
        OnlineGallery gallery(nullptr);
        gallery.resize(900, 480);
        gallery.show();
        for (int i = 0; i < 24; ++i) {
            auto *tile = new QListWidgetItem("2520 × 1080", &gallery);
            tile->setData(OnlineGallery::DimensionsRole, QSize(2520, 1080));
        }
        gallery.fitPage();
        gallery.setCurrentRow(3);
        QTRY_VERIFY(gallery.gridSize().width() >= 200);
        const auto compact = gallery.gridSize();
        gallery.resize(1898, 774);
        QTRY_VERIFY(gallery.gridSize().width() > compact.width());
        QVERIFY(gallery.gridSize().width() >= 300);
        QTRY_VERIFY(!gallery.verticalScrollBar()->isVisible());
        const auto last = gallery.visualItemRect(gallery.item(23));
        QVERIFY(last.bottom() > gallery.viewport()->height() * 0.75);
        QVERIFY(gallery.viewport()->rect().contains(last));
        QCOMPARE(gallery.currentRow(), 3);
        const auto automatic = gallery.gridSize();
        gallery.setCurrentRow(19);
        gallery.setColumns(2);
        QTRY_VERIFY(gallery.verticalScrollBar()->isVisible());
        QVERIFY(gallery.gridSize().width() > automatic.width());
        QVERIFY(gallery.gridSize().height() > automatic.height());
        QTRY_VERIFY(gallery.viewport()->rect().contains(gallery.visualItemRect(gallery.currentItem())));
        QCOMPARE(gallery.visualItemRect(gallery.item(0)).top(), gallery.visualItemRect(gallery.item(1)).top());
        QVERIFY(gallery.visualItemRect(gallery.item(2)).top() > gallery.visualItemRect(gallery.item(1)).top());
        gallery.setColumns(1);
        QTRY_VERIFY(gallery.gridSize().width() > 1800);
        QCOMPARE(gallery.currentRow(), 19);
        gallery.setColumns(0);
        QTRY_COMPARE(gallery.gridSize(), automatic);
        QTRY_VERIFY(!gallery.verticalScrollBar()->isVisible());
        gallery.setCurrentRow(3);
        gallery.resize(900, 480);
        QTRY_COMPARE(gallery.gridSize(), compact);
        QCOMPARE(gallery.currentRow(), 3);
    }

    void onlineColumnsPersistWithoutReloading() {
        Network network;
        OnlineDialog browser(nullptr, &network);
        auto *columns = browser.findChild<QComboBox *>("onlineColumns");
        auto *gallery = browser.findChild<QListWidget *>("onlineGallery");
        QVERIFY(columns && gallery);
        QCOMPARE(columns->currentData().toInt(), 0);
        QTRY_COMPARE(gallery->count(), 1);
        gallery->setCurrentRow(0);
        const auto requests = network.urls;
        columns->setCurrentIndex(columns->findData(2));
        QCOMPARE(gallery->currentRow(), 0);
        QCOMPARE(network.urls, requests);
        OnlineDialog reopened(nullptr, &network);
        QCOMPARE(reopened.findChild<QComboBox *>("onlineColumns")->currentData().toInt(), 2);
    }

    void pasteInEditor_data() {
        QTest::addColumn<bool>("customFolder");
        QTest::newRow("default") << false;
        QTest::newRow("custom") << true;
    }

    void pasteInEditor() {
        QFETCH(bool, customFolder);
        QTemporaryDir temp;
        auto prefs = AppSettings::load();
        prefs.libraryDirectory = temp.path();
        if (customFolder) prefs.originalsDirectory = temp.filePath("pasted images");
        AppSettings::save(prefs);
        MainWindow editor;
        editor.show();
        QTRY_VERIFY(editor.isActiveWindow());
        const auto image = QImage::fromData(wallpaper());
        QApplication::clipboard()->setImage(image);
        QVERIFY(!prefs.onlineWallpapers);
        QTest::keyClick(&editor, Qt::Key_V, Qt::ControlModifier);
        QTRY_VERIFY(editor.findChild<QPushButton *>("applyButton")->isEnabled());
        QVERIFY(!QDir(temp.filePath("originals")).exists());
        QTimer::singleShot(0, [] {
            auto *notice = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            QVERIFY(notice);
            notice->accept();
        });
        QVERIFY(QMetaObject::invokeMethod(&editor, "saveToLibrary"));
        const auto sets = SetLibrary(temp.path()).sets();
        QCOMPARE(sets.size(), 1);
        const auto source = sets.first().manifest.value("sourcePath").toString();
        QCOMPARE(QFileInfo(source).absolutePath(), prefs.originalsFolder());
        QVERIFY(QFileInfo(source).fileName().startsWith("clipboard-"));
        QCOMPARE(QImage(source), image);
        QCOMPARE(AppSettings::load().inputDirectory, prefs.inputDirectory);
    }

    void pasteInGallery() {
        QTemporaryDir temp;
        auto prefs = AppSettings::load();
        prefs.libraryDirectory = temp.path();
        prefs.originalsDirectory = temp.filePath("my-pastes");
        AppSettings::save(prefs);
        QVERIFY(Collections(temp.path()).create("Clipboard").success);
        Network network;
        PreviewDesktop desktop;
        OnlineDialog browser(nullptr, &network, &desktop);
        browser.show();
        auto *query = browser.findChild<QLineEdit *>("onlineQuery");
        auto *gallery = browser.findChild<QListWidget *>("onlineGallery");
        QVERIFY(!browser.findChild<QPushButton *>("onlinePaste"));
        QTRY_VERIFY(query->hasFocus());
        QTRY_COMPARE(gallery->count(), 1);
        QTRY_COMPARE(network.urls.size(), 2);
        QApplication::clipboard()->setText("mountains");
        QTest::keyClick(query, Qt::Key_V, Qt::ControlModifier);
        QCOMPARE(query->text(), "mountains");
        gallery->setFocus();
        QTest::keyClick(gallery, Qt::Key_V, Qt::ControlModifier);
        QCOMPARE(gallery->count(), 1);
        QVERIFY(browser.findChild<QLabel *>("onlineStatus")->text().contains("Copy Image"));

        const auto image = QImage::fromData(wallpaper());
        QApplication::clipboard()->setImage(image);
        query->setFocus();
        QTest::keyClick(query, Qt::Key_V, Qt::ControlModifier);
        QCOMPARE(gallery->count(), 2);
        QCOMPARE(gallery->currentRow(), 0);
        QCOMPARE(gallery->item(0)->data(Qt::UserRole).toInt(), -1);
        QCOMPARE(query->text(), "mountains");
        QTest::keyClick(gallery, Qt::Key_V, Qt::ControlModifier);
        QCOMPARE(gallery->count(), 2);
        QVERIFY(!QDir(temp.filePath("originals")).exists());
        browser.findChild<QComboBox *>("onlineCollection")->setCurrentIndex(1);
        auto *layout = browser.findChild<QComboBox *>("onlineSaveLayout");
        QCOMPARE(layout->currentData().toInt(), int(BatchLayout::Panorama));
        layout->setCurrentIndex(layout->findData(int(BatchLayout::Centered)));
        QTimer::singleShot(0, &browser, [&browser] {
            if (auto *end = browser.findChild<QPushButton *>("endPreviewButton")) end->click();
        });
        browser.findChild<QPushButton *>("onlinePreview")->click();
        QCOMPARE(desktop.restores, 1);
        QVERIFY(!QDir(prefs.originalsDirectory).exists());
        QVERIFY(SetLibrary(temp.path()).sets().isEmpty());
        browser.findChild<QPushButton *>("onlineSave")->click();
        const auto entries = SetLibrary(temp.path()).sets();
        QCOMPARE(entries.size(), 1);
        Collections::Groups groups;
        QVERIFY(Collections(temp.path()).load(&groups).success);
        QCOMPARE(groups.value("Clipboard"), QStringList{entries.first().id});
        const auto path = entries.first().manifest.value("sourcePath").toString();
        QCOMPARE(QFileInfo(path).absolutePath(), prefs.originalsDirectory);
        QCOMPARE(QImage(path), image);
        const auto framing = SetLibrary::framing(entries.first(), image);
        QVERIFY(framing.sourceMappingKnown && framing.panoramaSize.isEmpty());
        QCOMPARE(framing.renderedSize, image.size());
        browser.findChild<QPushButton *>("onlineEdit")->click();
        QCOMPARE(browser.downloadedImage(), image);
        QCOMPARE(browser.downloadedPath(), path);
        QCOMPARE(network.urls.size(), 2);
        QApplication::clipboard()->clear();
    }

    void timedDesktopPreview() {
        QTemporaryDir temp;
        auto prefs = AppSettings::load();
        prefs.libraryDirectory = temp.filePath("sets");
        prefs.originalsDirectory = temp.filePath("originals");
        prefs.previewSeconds = 1;
        AppSettings::save(prefs);
        Network network;
        PreviewDesktop desktop;
        MainWindow editor;
        editor.show();
        OnlineDialog browser(&editor, &network, &desktop);
        browser.setModal(true);
        browser.showMaximized();
        auto *gallery = browser.findChild<QListWidget *>("onlineGallery");
        auto *preview = browser.findChild<QPushButton *>("onlinePreview");
        auto *mode = browser.findChild<QComboBox *>("onlineSaveLayout");
        QVERIFY(preview && !preview->isEnabled());
        QTRY_COMPARE(gallery->count(), 1);
        gallery->setCurrentRow(0);
        QVERIFY(preview->isEnabled());
        const auto image = QImage::fromData(wallpaper());
        int attempts = 0;
        for (const auto layout : {BatchLayout::Panorama, BatchLayout::Stretch, BatchLayout::Centered}) {
            mode->setCurrentIndex(mode->findData(int(layout)));
            bool sawCountdown = false;
            QTimer watch;
            connect(&watch, &QTimer::timeout, &browser, [&] {
                if (auto *end = browser.findChild<QPushButton *>("endPreviewButton"); end && end->isVisible()) {
                    sawCountdown = true;
                    if (layout != BatchLayout::Panorama) end->click();
                }
            });
            watch.start(20);
            preview->click();
            ++attempts;
            QTRY_COMPARE(desktop.restores, attempts);
            QVERIFY(sawCountdown);
            QVERIFY(preview->isEnabled());
            QVERIFY(browser.findChild<QLabel *>("onlineStatus")->text().contains("restored"));
            QVERIFY(browser.isMaximized());
            QVERIFY(!editor.isMinimized());
            QCOMPARE(gallery->currentRow(), 0);
            QImage rendered;
            QList<ScreenCrop> screens;
            QVERIFY(BatchSplitter::prepare(image, MonitorLayout::connectedMonitors(), AppSettings::loadMonitors(),
                                          layout, &rendered, &screens).success);
            QCOMPARE(desktop.crops.size(), screens.size());
            for (int i = 0; i < screens.size(); ++i) {
                QCOMPARE(desktop.crops.at(i).convertToFormat(QImage::Format_RGB32),
                         rendered.copy(screens.at(i).cropRect).convertToFormat(QImage::Format_RGB32));
                QVERIFY(!QFileInfo::exists(desktop.temporaryFiles.at(i)));
            }
            QVERIFY(!QDir(prefs.originalsDirectory).exists());
            QVERIFY(SetLibrary(prefs.libraryDirectory).sets().isEmpty());
            QCOMPARE(network.urls.size(), 3);
        }
        browser.findChild<QPushButton *>("onlineSave")->click();
        QCOMPARE(SetLibrary(prefs.libraryDirectory).sets().size(), 1);
        QCOMPARE(network.urls.size(), 3);
    }

    void previewDownloadFailureCanBeRetried() {
        QTemporaryDir temp;
        auto prefs = AppSettings::load();
        prefs.libraryDirectory = temp.path();
        prefs.previewSeconds = 1;
        AppSettings::save(prefs);
        Network network;
        PreviewDesktop desktop;
        OnlineDialog browser(nullptr, &network, &desktop);
        browser.show();
        auto *gallery = browser.findChild<QListWidget *>("onlineGallery");
        auto *preview = browser.findChild<QPushButton *>("onlinePreview");
        auto *status = browser.findChild<QLabel *>("onlineStatus");
        QTRY_COMPARE(gallery->count(), 1);
        gallery->setCurrentRow(0);
        network.status = 503;
        preview->click();
        QTRY_VERIFY(status->text().contains("503"));
        QVERIFY(preview->isEnabled());
        QCOMPARE(desktop.restores, 0);
        network.status = 200;
        preview->click();
        QTRY_COMPARE(desktop.restores, 1);
        QVERIFY(status->text().contains("restored"));
        QCOMPARE(network.urls.size(), 4);
    }

    void browseAndImport_data() {
        QTest::addColumn<int>("layout");
        QTest::addColumn<bool>("customFolder");
        QTest::newRow("fill-default") << int(BatchLayout::Panorama) << false;
        QTest::newRow("stretch-custom") << int(BatchLayout::Stretch) << true;
        QTest::newRow("center-custom") << int(BatchLayout::Centered) << true;
    }

    void browseAndImport() {
        QFETCH(int, layout);
        QFETCH(bool, customFolder);
        QTemporaryDir temp;
        auto prefs = AppSettings::load();
        prefs.libraryDirectory = temp.path();
        prefs.onlineWallpapers = true;
        QTemporaryDir originals;
        if (customFolder) prefs.originalsDirectory = originals.filePath("wallpapers");
        AppSettings::save(prefs);
        QVERIFY(Collections(temp.path()).create("Sky").success);
        Network network;
        OnlineDialog browser(nullptr, &network);
        browser.show();
        auto *gallery = browser.findChild<QListWidget *>("onlineGallery");
        auto *search = browser.findChild<QPushButton *>("onlineSearch");
        search->click(); // cancel an outstanding search
        QTRY_COMPARE(gallery->count(), 1);
        QTRY_VERIFY(!gallery->item(0)->data(Qt::DecorationRole).value<QPixmap>().isNull());
        QVERIFY(gallery->visualItemRect(gallery->item(0)).height() > 56);
        QCOMPARE(network.urls.last().host(), "th.wallhaven.cc");
        QVERIFY(SetLibrary(temp.path()).sets().isEmpty());
        gallery->setCurrentRow(0);
        auto *mode = browser.findChild<QComboBox *>("onlineSaveLayout");
        QCOMPARE(mode->currentData().toInt(), int(BatchLayout::Panorama));
        mode->setCurrentIndex(mode->findData(layout));
        browser.findChild<QComboBox *>("onlineCollection")->setCurrentIndex(1);
        browser.findChild<QPushButton *>("onlineSave")->click();
        QVERIFY(!mode->isEnabled());
        QTRY_COMPARE(SetLibrary(temp.path()).sets().size(), 1);
        QVERIFY(mode->isEnabled());
        const auto set = SetLibrary(temp.path()).sets().first();
        QVERIFY(set.problem.isEmpty());
        const auto path = set.manifest.value("sourcePath").toString();
        QCOMPARE(QFileInfo(path).absolutePath(), prefs.originalsFolder());
        QVERIFY(QFileInfo::exists(path));
        if (customFolder) QVERIFY(!QDir(temp.filePath("originals")).exists());
        const auto framing = SetLibrary::framing(set, QImage(path));
        QVERIFY(framing.sourceMappingKnown);
        QCOMPARE(!framing.panoramaSize.isEmpty(), layout == int(BatchLayout::Panorama));
        QRectF bounds;
        for (const auto &screen : MonitorLayout::connectedMonitors()) bounds |= QRectF(screen.desktopGeometry);
        QCOMPARE(framing.renderedSize, layout == int(BatchLayout::Centered) ? QSize(320, 90) : bounds.size().toSize());
        Collections::Groups groups;
        QVERIFY(Collections(temp.path()).load(&groups).success);
        QCOMPARE(groups.value("Sky"), QStringList{set.id});
        browser.findChild<QPushButton *>("onlineEdit")->click();
        QTRY_COMPARE(browser.downloadedPath(), path);
        QCOMPARE(browser.result(), int(QDialog::Accepted));
        QCOMPARE(browser.downloadedImage().size(), QSize(320, 90));
        QCOMPARE(SetLibrary(temp.path()).sets().size(), 1);
        network.status = 429;
        AppSettings::save(prefs); // Main window preferences must not overwrite the gallery layout.
        QCOMPARE(AppSettings::load().batchLayout, BatchLayout::Centered);
        OnlineDialog limited(nullptr, &network);
        QCOMPARE(limited.findChild<QComboBox *>("onlineSaveLayout")->currentData().toInt(), layout);
        QTRY_VERIFY(limited.findChild<QLabel *>("onlineStatus")->text().contains("limit"));
    }
};

QTEST_MAIN(CollectionsTest)
#include "collections_test.moc"
