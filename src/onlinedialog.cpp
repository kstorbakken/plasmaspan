#include "onlinedialog.h"
#include "collections.h"

#include <QComboBox>
#include <QDesktopServices>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPushButton>
#include <QVBoxLayout>

OnlineDialog::OnlineDialog(QWidget *parent, QNetworkAccessManager *manager)
    : QDialog(parent), root(OutputService::defaultManagedRoot()),
      network(manager ? manager : new QNetworkAccessManager(this)) {
    setWindowTitle(tr("Browse online wallpapers — Wallhaven"));
    resize(920, 660);
    auto *layout = new QVBoxLayout(this);
    auto *controls = new QHBoxLayout;
    query = new QLineEdit(this);
    query->setObjectName("wallhavenQuery");
    query->setPlaceholderText(tr("Search Wallhaven or leave blank for the latest wallpapers"));
    query->setMaxLength(200);
    ratio = new QComboBox(this);
    ratio->setObjectName("wallhavenRatio");
    ratio->addItem(tr("Any ratio"));
    ratio->addItem(tr("Ultrawide (21:9)"), "21x9");
    ratio->addItem(tr("Dual (32:9)"), "32x9");
    ratio->addItem(tr("Triple (48:9)"), "48x9");
    ratio->addItem(tr("Wide (16:9)"), "16x9");
    search = new QPushButton(tr("Search"), this);
    search->setObjectName("wallhavenSearch");
    search->setDefault(true);
    controls->addWidget(query, 1);
    controls->addWidget(ratio);
    controls->addWidget(search);
    auto *reddit = new QPushButton(tr("r/MultiWall ↗"), this);
    reddit->setToolTip(tr("Open Reddit in your browser. Download an image there and open it locally."));
    connect(reddit, &QPushButton::clicked, this, [] {
        QDesktopServices::openUrl(QUrl("https://www.reddit.com/r/multiwall/"));
    });
    controls->addWidget(reddit);
    layout->addLayout(controls);
    gallery = new QListWidget(this);
    gallery->setObjectName("wallhavenGallery");
    gallery->setViewMode(QListView::IconMode);
    gallery->setMovement(QListView::Static);
    gallery->setResizeMode(QListView::Adjust);
    gallery->setIconSize({200, 116});
    gallery->setGridSize({215, 134 + gallery->fontMetrics().height()});
    gallery->setUniformItemSizes(true);
    layout->addWidget(gallery, 1);
    auto *navigation = new QHBoxLayout;
    status = new QLabel(this);
    status->setObjectName("wallhavenStatus");
    status->setTextFormat(Qt::PlainText);
    status->setWordWrap(true);
    navigation->addWidget(status, 1);
    previous = new QPushButton(tr("Previous"), this);
    pageLabel = new QLabel(this);
    next = new QPushButton(tr("Next"), this);
    navigation->addWidget(previous);
    navigation->addWidget(pageLabel);
    navigation->addWidget(next);
    layout->addLayout(navigation);
    auto *help = new QLabel(tr("Results use Wallhaven’s safe-for-work filter. Save to Library uses Fill panorama. "
        "Both download actions keep the original in your library’s originals folder."), this);
    help->setWordWrap(true);
    layout->addWidget(help);
    auto *actions = new QHBoxLayout;
    source = new QPushButton(tr("View source ↗"), this);
    edit = new QPushButton(tr("Open in Editor"), this);
    edit->setObjectName("wallhavenEdit");
    collection = new QComboBox(this);
    collection->setObjectName("wallhavenCollection");
    collection->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    collection->setMinimumContentsLength(14);
    collection->addItem(tr("No collection"));
    Collections::Groups groups;
    const auto loaded = Collections(root).load(&groups);
    if (!loaded.success) {
        auto *notice = new QLabel(loaded.message, this);
        notice->setTextFormat(Qt::PlainText);
        notice->setWordWrap(true);
        layout->addWidget(notice);
    }
    for (const auto &name : groups.keys()) collection->addItem(name, name);
    newCollection = new QPushButton(tr("New…"), this);
    newCollection->setToolTip(tr("Create a collection"));
    save = new QPushButton(tr("Save to Library"), this);
    save->setObjectName("wallhavenSave");
    auto *close = new QPushButton(tr("Close"), this);
    actions->addWidget(source);
    actions->addWidget(edit);
    actions->addSpacing(16);
    actions->addWidget(collection, 1);
    actions->addWidget(newCollection);
    actions->addWidget(save);
    actions->addWidget(close);
    layout->addLayout(actions);
    connect(close, &QPushButton::clicked, this, &QDialog::reject);
    connect(newCollection, &QPushButton::clicked, this, [this] {
        bool ok = false;
        const auto name = QInputDialog::getText(this, tr("New collection"), tr("Collection name:"),
            QLineEdit::Normal, {}, &ok).trimmed();
        if (!ok) return;
        const auto result = Collections(root).create(name);
        if (!result.success) {
            QMessageBox::warning(this, tr("Could not create collection"), result.message);
            return;
        }
        collection->addItem(name, name);
        collection->setCurrentIndex(collection->count() - 1);
    });
    connect(search, &QPushButton::clicked, this, [this] {
        searchText = query->text().trimmed();
        searchRatio = ratio->currentData().toString();
        browse(1);
    });
    connect(previous, &QPushButton::clicked, this, [this] { browse(page - 1); });
    connect(next, &QPushButton::clicked, this, [this] { browse(page + 1); });
    connect(gallery, &QListWidget::currentRowChanged, this, [this] { updateActions(); });
    connect(source, &QPushButton::clicked, this, [this] {
        QDesktopServices::openUrl(QUrl("https://wallhaven.cc/w/" + items.at(gallery->currentRow()).id));
    });
    connect(save, &QPushButton::clicked, this, [this] { download(false); });
    connect(edit, &QPushButton::clicked, this, [this] { download(true); });
    browse(1);
}

OnlineDialog::~OnlineDialog() {
    cancelRequests();
}

void OnlineDialog::cancelRequests() {
    for (auto *reply : std::as_const(pending)) {
        reply->disconnect(this);
        reply->abort();
        reply->deleteLater();
    }
    pending.clear();
}

void OnlineDialog::request(const QUrl &url, int limit, std::function<void(QByteArray, QString)> done) {
    QNetworkRequest request(url);
    request.setRawHeader("User-Agent", "WallpaperSplitter (+https://github.com/kstorbakken/wallpaper_splitter)");
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setTransferTimeout(30000);
    auto *reply = network->get(request);
    pending.insert(reply);
    reply->setReadBufferSize(limit + 1);
    connect(reply, &QNetworkReply::readyRead, this, [reply, limit] {
        if (reply->bytesAvailable() > limit) {
            reply->setProperty("oversized", true);
            reply->abort();
        }
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, limit, done] {
        pending.remove(reply);
        reply->deleteLater();
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (reply->property("oversized").toBool() || reply->bytesAvailable() > limit)
            done({}, tr("The download exceeds the size limit (%1 MiB).").arg(limit / 1024 / 1024));
        else if (code == 429) done({}, tr("Wallhaven’s request limit was reached. Try again in a minute."));
        else if (reply->error() != QNetworkReply::NoError) done({}, reply->errorString());
        else if (code != 200) done({}, tr("Unexpected HTTP response (%1).").arg(code));
        else done(reply->readAll(), {});
    });
}

void OnlineDialog::updateActions() {
    const bool selected = !downloading && gallery->currentRow() >= 0 && gallery->currentRow() < items.size();
    source->setEnabled(selected);
    save->setEnabled(selected);
    edit->setEnabled(selected);
    gallery->setEnabled(!downloading);
    query->setEnabled(!downloading);
    ratio->setEnabled(!downloading);
    search->setEnabled(!downloading);
    collection->setEnabled(!downloading);
    newCollection->setEnabled(!downloading);
    previous->setEnabled(!downloading && page > 1);
    next->setEnabled(!downloading && page < lastPage);
}

void OnlineDialog::browse(int number) {
    cancelRequests();
    gallery->clear();
    items.clear();
    page = number;
    lastPage = number;
    pageLabel->clear();
    status->setText(tr("Searching Wallhaven…"));
    updateActions();
    request(Wallhaven::searchUrl(searchText, searchRatio, page), 1024 * 1024,
        [this](const QByteArray &bytes, const QString &error) {
            if (!error.isEmpty()) {
                status->setText(error);
                return;
            }
            const auto result = Wallhaven::parsePage(bytes, &items, &lastPage);
            if (!result.success) {
                status->setText(result.message);
                return;
            }
            pageLabel->setText(tr("%1 of %2").arg(page).arg(qMax(page, lastPage)));
            status->setText(items.isEmpty() ? tr("No results. Try a different search or ratio.")
                                            : tr("Select a wallpaper to download or view its source."));
            for (const auto &item : std::as_const(items)) {
                const auto caption = tr("%1 × %2").arg(item.size.width()).arg(item.size.height());
                auto *tile = new QListWidgetItem(caption, gallery);
                // Reserve room for the image while its asynchronous request is in flight.
                tile->setSizeHint(gallery->gridSize() - QSize(6, 6));
                tile->setToolTip(tr("Wallhaven %1 — %2").arg(item.id, caption));
                request(item.thumbnail, 2 * 1024 * 1024, [tile](const QByteArray &data, const QString &error) {
                    const auto image = Wallhaven::decode(data, true);
                    if (image.isNull()) {
                        tile->setText(tr("Preview unavailable"));
                        tile->setToolTip(tile->toolTip() + '\n' + error);
                    } else tile->setIcon(QIcon(QPixmap::fromImage(image)));
                });
            }
            updateActions();
        });
}

void OnlineDialog::download(bool openEditor) {
    const auto item = items.at(gallery->currentRow());
    downloading = true;
    updateActions();
    status->setText(tr("Downloading Wallhaven %1…").arg(item.id));
    request(item.original, 64 * 1024 * 1024, [this, item, openEditor](const QByteArray &bytes, const QString &error) {
        downloading = false;
        updateActions();
        if (!error.isEmpty()) {
            status->setText(error);
            return;
        }
        QImage image;
        const auto original = Wallhaven::saveOriginal(root, item.id, bytes, &image);
        if (!original.success) {
            status->setText(original.message);
            return;
        }
        if (openEditor) {
            downloaded = image;
            path = original.paths.first();
            accept();
            return;
        }
        const auto name = collection->currentData().toString();
        const auto saved = Wallhaven::saveToLibrary(root, original.paths.first(), image, name);
        if (!saved.success) status->setText(saved.message);
        else status->setText(name.isEmpty() ? tr("Saved Wallhaven %1 to the Library.").arg(item.id)
            : tr("Saved Wallhaven %1 to “%2”.").arg(item.id, name));
    });
}
