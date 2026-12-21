#include "galleryproviders.h"

#include <QComboBox>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QRegularExpression>
#include <QUrlQuery>
#include <QScreen>
#include <algorithm>

namespace {
constexpr int pageSize = 24;

bool supportedSize(const QSize &size) {
    return !size.isEmpty() && qint64(size.width()) * size.height() <= 64000000;
}

OperationResult unexpected(const QString &name) {
    return OperationResult::failure(OperationError::Arguments,
        QObject::tr("Unexpected search response from %1.").arg(name));
}
}

QComboBox *FilteredProvider::choice(QHBoxLayout *row, const QString &key, const QString &label) {
    auto *box = new QComboBox(this);
    box->setObjectName(settingsKey() + "_" + key);
    box->setAccessibleName(label);
    box->setToolTip(label);
    row->addWidget(box);
    choices.insert(key, box);
    connect(box, &QComboBox::currentIndexChanged, this, &OnlineProvider::filtersChanged);
    return box;
}

QVariantMap FilteredProvider::filters() const {
    QVariantMap values;
    for (auto it = choices.cbegin(); it != choices.cend(); ++it)
        values.insert(it.key(), it.value()->currentData());
    return values;
}

void FilteredProvider::restoreFilters(const QVariantMap &values) {
    for (auto it = choices.cbegin(); it != choices.cend(); ++it) {
        auto *box = it.value();
        const QSignalBlocker blocker(box);
        box->setCurrentIndex(qMax(0, box->findData(values.value(it.key()))));
    }
}

void FilteredProvider::beginSearch(const QString &query) {
    searchText = query;
    applied = filters();
}

bool CatalogProvider::hasCachedPage() const {
    return !cachedUrl.isEmpty() && cachedUrl == pageUrl(1);
}

void CatalogProvider::clearCatalog() {
    cachedUrl.clear();
    catalog = {};
}

OperationResult CatalogProvider::readPage(const QByteArray &bytes, QList<OnlineWallpaper> *items,
                                          int *lastPage, int page) {
    items->clear();
    if (!hasCachedPage() || !bytes.isEmpty()) {
        const auto list = QJsonDocument::fromJson(bytes).object().value(listKey);
        if (!list.isArray()) return unexpected(name());
        catalog = list.toArray();
        cachedUrl = pageUrl(1);
    }
    const auto matches = matchingItems(catalog);
    *lastPage = qMax(1, int((matches.size() + pageSize - 1) / pageSize));
    if (page > 0 && page <= *lastPage) *items = matches.mid((page - 1) * pageSize, pageSize);
    return OperationResult::ok();
}

PanoWallProvider::PanoWallProvider() : CatalogProvider("pictures") {
    const auto displays = QGuiApplication::screens();
    screenCount = qBound(1, int(displays.size()), 4);
    int tallest = 0;
    for (const auto *display : displays)
        tallest = qMax(tallest, qRound(display->size().height() * display->devicePixelRatio()));
    screenHeight = 2880;
    for (int h : {720, 1080, 1440, 2160, 2880}) {
        if (h >= tallest) {
            screenHeight = h;
            break;
        }
    }

    auto *row = new QHBoxLayout(this);
    row->setContentsMargins(0, 0, 0, 0);
    auto *screens = choice(row, "screens", tr("Horizontal monitor layout"));
    screens->addItem(screenCount == 1 ? tr("Automatic (1 screen)") : tr("Automatic (%1 screens)").arg(screenCount), 0);
    screens->addItem(tr("Single (16:9)"), 1);
    screens->addItem(tr("Dual (32:9)"), 2);
    screens->addItem(tr("Triple (48:9)"), 3);
    screens->addItem(tr("Four (64:9)"), 4);
    auto *height = choice(row, "height", tr("Download resolution"));
    height->addItem(tr("Automatic (%1p)").arg(screenHeight), 0);
    for (int h : {720, 1080, 1440, 2160, 2880}) height->addItem(QString::number(h) + "p", h);
    auto *season = choice(row, "season", tr("Season"));
    season->addItem(tr("Any season"), "");
    season->addItem(tr("Spring"), "spring");
    season->addItem(tr("Summer"), "summer");
    season->addItem(tr("Autumn"), "autumn");
    season->addItem(tr("Winter"), "winter");
    auto *time = choice(row, "daytime", tr("Time of day"));
    time->addItem(tr("Any time"), "");
    time->addItem(tr("Morning"), "morning");
    time->addItem(tr("Day"), "day");
    time->addItem(tr("Evening"), "evening");
    time->addItem(tr("Night"), "night");
    row->addStretch();
    auto *sort = choice(row, "sort", tr("Sort by"));
    sort->addItem(tr("Newest first"), "newest");
    sort->addItem(tr("Oldest first"), "oldest");
}

QUrl PanoWallProvider::pageUrl(int) const {
    return QUrl("https://panowall.net/data/all.json");
}

QList<OnlineWallpaper> PanoWallProvider::matchingItems(const QJsonArray &entries) const {
    const int screens = applied.value("screens").toInt() ? applied.value("screens").toInt() : screenCount;
    const int height = applied.value("height").toInt() ? applied.value("height").toInt() : screenHeight;
    const auto season = applied.value("season").toString();
    const auto time = applied.value("daytime").toString();
    static const QRegularExpression validName(R"(\A[A-Za-z0-9_-]{1,100}\z)");
    QList<OnlineWallpaper> results;
    for (const auto &entry : entries) {
        const auto photo = entry.toObject();
        const auto id = photo.value("name").toString();
        const auto title = photo.value("title").toString();
        if (photo.value("screens").toInt() != screens || !validName.match(id).hasMatch()
            || !photo.value("heights").toArray().contains(height)
            || (!season.isEmpty() && photo.value("season").toString() != season)
            || (!time.isEmpty() && photo.value("daytime").toString() != time)
            || !title.contains(searchText, Qt::CaseInsensitive)) continue;
        const auto stem = id + "_" + QString::number(height) + "p";
        const QSize size(qRound(height * screens * 16.0 / 9), height);
        if (!supportedSize(size)) continue;
        results.append({stem, size, QUrl("https://panowall.net/images/" + id + "_thumb.jpg"),
            QUrl("https://panowall.net/images/" + stem + ".jpg"),
            QUrl("https://panowall.net/en/images/" + id + ".html"), title});
    }
    // PanoWall's file names begin with the date and time of capture.
    std::sort(results.begin(), results.end(), [](const auto &a, const auto &b) { return a.id < b.id; });
    if (applied.value("sort") == "newest") std::reverse(results.begin(), results.end());
    return results;
}

PerfectHueProvider::PerfectHueProvider() : CatalogProvider("wallpapers") {
    auto *row = new QHBoxLayout(this);
    row->setContentsMargins(0, 0, 0, 0);
    auto *format = choice(row, "format", tr("Wallpaper format"));
    format->addItem(tr("Ultrawide and wider"), "ultrawide");
    format->addItem(tr("Superwide (3:1 and wider)"), "superwide");
    format->addItem(tr("Desktop"), "desktop");
    format->addItem(tr("Phone"), "phone");
    format->addItem(tr("All formats"), "");
    auto *sort = choice(row, "sort", tr("Sort by"));
    sort->addItem(tr("Newest first"), "newest");
    sort->addItem(tr("Oldest first"), "oldest");
    sort->addItem(tr("Hue"), "hue");
    sort->addItem(tr("Most liked"), "likes");
    sort->addItem(tr("Most downloaded"), "downloads");
    row->addSpacing(10);
    auto *label = new QLabel(tr("API key"), this);
    row->addWidget(label);
    key = new QLineEdit(this);
    label->setBuddy(key);
    key->setObjectName("perfecthueKey");
    key->setEchoMode(QLineEdit::Password);
    setFocusProxy(key);
    key->setMaxLength(512);
    key->setPlaceholderText(tr("Paste key and press Enter"));
    key->setToolTip(tr("The key is cleared when you close this browser."));
    key->setClearButtonEnabled(true);
    row->addWidget(key, 1);
    auto *link = new QLabel(tr("<a href=\"https://perfecthue.com/api/\">Get a free key ↗</a>"), this);
    link->setOpenExternalLinks(true);
    row->addWidget(link);
    connect(key, &QLineEdit::textChanged, this, [this] {
        clearCatalog();
        emit credentialsChanged();
    });
}

QString PerfectHueProvider::searchIssue() const {
    static const QRegularExpression validKey(R"(\A[!-~]+\z)");
    if (!validKey.match(key->text().trimmed()).hasMatch())
        return tr("Enter a Perfect Hue API key and press Search. The key is cleared when you close this browser.");
    return {};
}

QUrl PerfectHueProvider::pageUrl(int) const {
    QUrl url("https://perfecthue.com/api/v1/wallpapers");
    QUrlQuery params;
    const auto format = applied.value("format").toString();
    if (!format.isEmpty()) params.addQueryItem("format", format);
    params.addQueryItem("sort", applied.value("sort").toString());
    url.setQuery(params);
    return url;
}

QNetworkRequest PerfectHueProvider::pageRequest(int page) const {
    QNetworkRequest request(pageUrl(page));
    if (searchIssue().isEmpty())
        request.setRawHeader("Authorization", "Bearer " + key->text().trimmed().toLatin1());
    return request;
}

QList<OnlineWallpaper> PerfectHueProvider::matchingItems(const QJsonArray &entries) const {
    const QUrl base("https://perfecthue.com/");
    static const QRegularExpression validId(R"(\A[A-Za-z0-9_-]{1,120}\z)");
    QList<OnlineWallpaper> results;
    for (const auto &entry : entries) {
        const auto file = entry.toObject();
        const auto work = file.value("work").toObject();
        const auto id = file.value("id").toString();
        const auto title = work.value("title").toString();
        const QSize size(file.value("width").toInt(), file.value("height").toInt());
        if (!validId.match(id).hasMatch() || !supportedSize(size)
            || file.value("media").toString("image") != "image"
            || (!title.contains(searchText, Qt::CaseInsensitive) && !id.contains(searchText, Qt::CaseInsensitive)))
            continue;
        const auto original = base.resolved(QUrl(file.value("url").toString()));
        const auto thumb = base.resolved(QUrl(file.value("thumb").toString(file.value("thumb_mid").toString())));
        if (!trustedUrl(original, base.host()) || !trustedUrl(thumb, base.host())
            || original.path().size() <= 1 || thumb.path().size() <= 1) continue;
        auto source = base.resolved(QUrl(work.value("url").toString()));
        if (!trustedUrl(source, base.host()) || !source.path().startsWith("/wallpapers/"))
            source = base.resolved(QUrl("/wallpapers/"));
        results.append({id, size, thumb, original, source, title});
    }
    return results;
}

CommonsProvider::CommonsProvider() {
    auto *row = new QHBoxLayout(this);
    row->setContentsMargins(0, 0, 0, 0);
    auto *scope = choice(row, "scope", tr("Search within"));
    scope->addItem(tr("Quality panoramas"), "quality");
    scope->addItem(tr("Panoramas category"), "panoramas");
    scope->addItem(tr("All images"), "all");
    row->addWidget(new QLabel(tr("At least"), this));
    auto *size = choice(row, "size", tr("Minimum resolution"));
    for (QString value : {"3840x1080", "1920x1080", "2560x1440", "3440x1440", "3840x2160",
                          "5120x1440", "5760x1080", "7680x2160", "11520x2160"})
        size->addItem(QString(value).replace("x", " × "), value);
    size->addItem(tr("Any resolution"), "");
    auto *type = choice(row, "mime", tr("File type"));
    type->addItem(tr("JPEG or PNG"), "");
    type->addItem(tr("JPEG"), "image/jpeg");
    type->addItem(tr("PNG"), "image/png");
    row->addStretch();
    auto *sort = choice(row, "sort", tr("Sort by"));
    sort->addItem(tr("Relevance"), "relevance");
    sort->addItem(tr("Newest first"), "create_timestamp_desc");
    sort->addItem(tr("Oldest first"), "create_timestamp_asc");
}

void CommonsProvider::beginSearch(const QString &query) {
    FilteredProvider::beginSearch(query);
    offsets.clear();
}

QUrl CommonsProvider::pageUrl(int page) const {
    QStringList terms;
    if (!searchText.isEmpty()) terms << searchText;
    const auto scope = applied.value("scope").toString();
    if (scope == "quality") terms << "incategory:\"Quality images of panoramas\"";
    else if (scope == "panoramas") terms << "incategory:\"Panoramas\"";
    else if (searchText.isEmpty()) terms << "landscape";
    const auto size = applied.value("size").toString().split('x');
    if (size.size() == 2) terms << "filew:>" + size.first() << "fileh:>" + size.last();
    const auto mime = applied.value("mime").toString();
    if (!mime.isEmpty()) terms << "filemime:" + mime;
    terms << "fileres:<8000" << "filesize:<65536";
    QUrl url("https://commons.wikimedia.org/w/api.php");
    QUrlQuery params;
    params.addQueryItem("action", "query");
    params.addQueryItem("format", "json");
    params.addQueryItem("formatversion", "2");
    params.addQueryItem("generator", "search");
    params.addQueryItem("gsrnamespace", "6");
    params.addQueryItem("gsrlimit", QString::number(pageSize));
    params.addQueryItem("gsrsearch", QString::fromLatin1(QUrl::toPercentEncoding(terms.join(' '))));
    params.addQueryItem("gsrsort", applied.value("sort").toString());
    if (page > 1) params.addQueryItem("gsroffset", QString::number(offsets.value(page)));
    params.addQueryItem("prop", "imageinfo");
    params.addQueryItem("iiprop", "url|size|mime");
    params.addQueryItem("iiurlwidth", "500");
    url.setQuery(params);
    return url;
}

OperationResult CommonsProvider::readPage(const QByteArray &bytes, QList<OnlineWallpaper> *items,
                                          int *lastPage, int page) {
    items->clear();
    const auto response = QJsonDocument::fromJson(bytes).object();
    const auto error = response.value("error").toObject();
    if (!error.isEmpty())
        return OperationResult::failure(OperationError::Arguments,
            tr("Wikimedia Commons: %1").arg(error.value("info").toString(tr("Search failed.")).left(240)));
    const auto pages = response.value("query").toObject().value("pages");
    if ((!pages.isArray() && !(pages.isUndefined() && response.value("batchcomplete").toBool()))
        || pages.toArray().size() > pageSize) return unexpected(name());
    const int next = response.value("continue").toObject().value("gsroffset").toInt();
    *lastPage = page;
    if (next > offsets.value(page)) {
        *lastPage = page + 1;
        offsets.insert(page + 1, next);
    }

    // Generator results are in page ID order. Restore the search ranking.
    QMap<int, OnlineWallpaper> ranked;
    for (const auto &entry : pages.toArray()) {
        const auto file = entry.toObject();
        const int id = file.value("pageid").toInt();
        const auto versions = file.value("imageinfo").toArray();
        if (versions.isEmpty()) continue;
        const auto info = versions.first().toObject();
        const QSize size(info.value("width").toInt(), info.value("height").toInt());
        const auto mime = info.value("mime").toString();
        const QUrl original(info.value("url").toString());
        const QUrl thumb(info.value("thumburl").toString());
        const QUrl source(info.value("descriptionurl").toString());
        if (id <= 0 || !supportedSize(size)
            || info.value("size").toDouble() > 64 * 1024 * 1024
            || (mime != "image/jpeg" && mime != "image/png")
            || !trustedUrl(original, "upload.wikimedia.org")
            || (!trustedUrl(thumb, "thumb.wikimedia.org") && !trustedUrl(thumb, "upload.wikimedia.org"))
            || !trustedUrl(source, "commons.wikimedia.org")) continue;
        ranked.insert(file.value("index").toInt(id),
            {QString::number(id), size, thumb, original, source, file.value("title").toString().mid(5)});
    }
    *items = ranked.values();
    return OperationResult::ok();
}
