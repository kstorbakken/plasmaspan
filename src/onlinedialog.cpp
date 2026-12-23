#include "onlinedialog.h"
#include "collections.h"
#include "onlinegallery.h"
#include "clipboardimage.h"
#include "appsettings.h"
#include "wallhaven.h"
#include "galleryproviders.h"
#include "wallpaperpreview.h"

#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QKeyEvent>
#include <QMimeData>
#include <QDesktopServices>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QShortcut>
#include <QStackedWidget>
#include <QTimer>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPushButton>
#include <QVBoxLayout>

OnlineDialog::OnlineDialog(QWidget *parent, QNetworkAccessManager *manager, PlasmaApplicator *applicator)
    : QDialog(parent), network(manager ? manager : new QNetworkAccessManager(this)),
      previewApplicator(applicator) {
    const auto preferences = AppSettings::load();
    root = preferences.libraryDirectory;
    originalsFolder = preferences.originalsFolder();
    setWindowTitle(tr("Browse online wallpapers"));
    resize(940, 720);
    auto *layout = new QVBoxLayout(this);
    auto *controls = new QHBoxLayout;
    service = new QComboBox(this);
    service->setObjectName("onlineService");
    service->setAccessibleName(tr("Service"));
    controls->addWidget(new QLabel(tr("Service"), this));
    controls->addWidget(service);
    providers = new QStackedWidget(this);
    addProvider(new WallhavenProvider);
    addProvider(new PanoWallProvider);
    addProvider(new PerfectHueProvider);
    addProvider(new CommonsProvider);
    service->setCurrentIndex(qMax(0, service->findData(AppSettings::onlineService())));
    query = new QLineEdit(this);
    query->setObjectName("onlineQuery");
    query->setPlaceholderText(tr("Search wallpapers"));
    query->setClearButtonEnabled(true);
    query->installEventFilter(this);
    query->setMaxLength(200);
    search = new QPushButton(tr("Search"), this);
    search->setObjectName("onlineSearch");
    search->setDefault(true);
    controls->addWidget(query, 1);
    controls->addWidget(search);
    presets = new QPushButton(tr("Presets"), this);
    presets->setObjectName("filterPresets");
    auto *menu = new QMenu(presets);
    presets->setMenu(menu);
    connect(menu, &QMenu::aboutToShow, this, [this, menu] { populatePresets(menu); });
    controls->addWidget(presets);
    reset = new QPushButton(tr("Reset filters"), this);
    reset->setObjectName("resetFilters");
    connect(reset, &QPushButton::clicked, this, [this] {
        provider->restoreFilters({});
        applyFilters();
    });
    controls->addWidget(reset);
    layout->addLayout(controls);
    layout->addWidget(providers);
    gallery = new OnlineGallery(this);
    layout->addWidget(gallery, 1);
    auto *navigation = new QHBoxLayout;
    status = new QLabel(this);
    status->setObjectName("onlineStatus");
    status->setTextFormat(Qt::PlainText);
    status->setWordWrap(true);
    navigation->addWidget(status, 1);
    auto *columns = new QComboBox(this);
    columns->setObjectName("onlineColumns");
    columns->addItem(tr("Auto"), 0);
    for (int i = 1; i <= 6; ++i) columns->addItem(QString::number(i), i);
    columns->setCurrentIndex(qMax(0, columns->findData(AppSettings::onlineColumns())));
    columns->setToolTip(tr("Choose fewer columns for larger images. Auto fits the results to the window."));
    auto *columnsLabel = new QLabel(tr("Columns"), this);
    columnsLabel->setBuddy(columns);
    navigation->addWidget(columnsLabel);
    navigation->addWidget(columns);
    navigation->addSpacing(12);
    gallery->setColumns(columns->currentData().toInt());
    connect(columns, &QComboBox::currentIndexChanged, this, [this, columns] {
        const int count = columns->currentData().toInt();
        gallery->setColumns(count);
        AppSettings::saveOnlineColumns(count);
    });
    new QShortcut(QKeySequence::Paste, this, this, &OnlineDialog::pasteImage);
    previous = new QPushButton(tr("Previous"), this);
    pageLabel = new QLabel(this);
    next = new QPushButton(tr("Next"), this);
    navigation->addWidget(previous);
    navigation->addWidget(pageLabel);
    navigation->addWidget(next);
    layout->addLayout(navigation);
    auto *framing = new QHBoxLayout;
    saveLayout = new QComboBox(this);
    saveLayout->setObjectName("onlineSaveLayout");
    saveLayout->setAccessibleName(tr("Library layout"));
    saveLayout->addItem(tr("Fill panorama"), int(BatchLayout::Panorama));
    saveLayout->addItem(tr("Centered largest fit"), int(BatchLayout::Centered));
    saveLayout->addItem(tr("Stretch across screens"), int(BatchLayout::Stretch));
    saveLayout->setCurrentIndex(saveLayout->findData(int(AppSettings::onlineLayout())));
    auto *hint = new QLabel(this);
    hint->setWordWrap(true);
    const auto updateHint = [this, hint] {
        switch (static_cast<BatchLayout>(saveLayout->currentData().toInt())) {
        case BatchLayout::Panorama:
            hint->setText(tr("Fill all screens proportionally, cropping excess edges."));
            break;
        case BatchLayout::Centered:
            hint->setText(tr("Take the largest centered crop at the image’s original resolution."));
            break;
        case BatchLayout::Stretch:
            hint->setText(tr("Fit the whole image across all screens. This can change its proportions."));
            break;
        }
    };
    updateHint();
    connect(saveLayout, &QComboBox::currentIndexChanged, this, [this, updateHint] {
        AppSettings::saveOnlineLayout(static_cast<BatchLayout>(saveLayout->currentData().toInt()));
        updateHint();
    });
    framing->addWidget(new QLabel(tr("Library layout"), this));
    framing->addWidget(saveLayout);
    framing->addWidget(hint, 1);
    layout->addLayout(framing);
    auto *actions = new QHBoxLayout;
    source = new QPushButton(tr("View source ↗"), this);
    preview = new QPushButton(tr("Preview"), this);
    preview->setObjectName("onlinePreview");
    preview->setToolTip(tr("Temporarily try the selected library layout on your desktop."));
    edit = new QPushButton(tr("Open in Editor"), this);
    edit->setObjectName("onlineEdit");
    collection = new QComboBox(this);
    collection->setObjectName("onlineCollection");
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
    save->setObjectName("onlineSave");
    auto *close = new QPushButton(tr("Close"), this);
    actions->addWidget(source);
    actions->addWidget(preview);
    actions->addWidget(edit);
    actions->addStretch();
    collection->setMaximumWidth(360);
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
    refresh = new QTimer(this);
    refresh->setSingleShot(true);
    refresh->setInterval(350);
    connect(refresh, &QTimer::timeout, this, &OnlineDialog::startSearch);
    connect(service, &QComboBox::currentIndexChanged, this, &OnlineDialog::selectProvider);
    connect(search, &QPushButton::clicked, this, [this] {
        searchText = query->text().trimmed();
        startSearch();
    });
    connect(previous, &QPushButton::clicked, this, [this] { browse(page - 1); });
    connect(next, &QPushButton::clicked, this, [this] { browse(page + 1); });
    connect(gallery, &QListWidget::currentItemChanged, this, [this] {
        previewBytes.clear();
        updateActions();
    });
    connect(source, &QPushButton::clicked, this, [this] {
        QDesktopServices::openUrl(items.at(gallery->currentItem()->data(Qt::UserRole).toInt()).source);
    });
    connect(preview, &QPushButton::clicked, this, [this] { importSelected(Action::Preview); });
    connect(save, &QPushButton::clicked, this, [this] { importSelected(Action::Save); });
    connect(edit, &QPushButton::clicked, this, [this] { importSelected(Action::Edit); });
    selectProvider(service->currentIndex());
}

void OnlineDialog::addProvider(OnlineProvider *entry) {
    service->addItem(entry->name(), entry->settingsKey());
    providers->addWidget(entry);
    entry->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    connect(entry, &OnlineProvider::credentialsChanged, this, [this, entry] {
        if (entry != provider) return;
        refresh->stop();
        clearResults(1);
        status->setText(provider->searchIssue().isEmpty() ? tr("Press Search to load wallpapers.")
                                                          : provider->searchIssue());
        updateActions();
    });
    connect(entry, &OnlineProvider::filtersChanged, this, [this, entry] {
        if (entry == provider) applyFilters();
    });
}

void OnlineDialog::selectProvider(int index) {
    if (provider) provider->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    providers->setCurrentIndex(index);
    provider = static_cast<OnlineProvider *>(providers->currentWidget());
    provider->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    AppSettings::saveOnlineService(provider->settingsKey());
    const auto preferences = AppSettings::loadOnline(provider->settingsKey());
    provider->restoreFilters(preferences.filters);
    savedFilters = preferences.presets;
    query->clear();
    searchText.clear();
    startSearch();
    if (provider->searchIssue().isEmpty()) query->setFocus();
    else provider->setFocus();
}

void OnlineDialog::applyFilters() {
    AppSettings::saveOnline(provider->settingsKey(), {provider->filters(), savedFilters});
    // Hide stale results immediately, especially when switching back to SFW.
    clearResults(1);
    status->setText(tr("Updating results…"));
    updateActions();
    refresh->start();
}

void OnlineDialog::populatePresets(QMenu *menu) {
    menu->clear();
    menu->addAction(tr("Save filters as…"), this, &OnlineDialog::savePreset);
    if (savedFilters.isEmpty()) return;
    menu->addSeparator();
    const auto current = provider->filters();
    for (auto it = savedFilters.cbegin(); it != savedFilters.cend(); ++it) {
        auto *action = menu->addAction(QString(it.key()).replace("&", "&&"), this, [this, values = it.value().toMap()] {
            provider->restoreFilters(values);
            applyFilters();
        });
        action->setCheckable(true);
        action->setChecked(current == it.value().toMap());
    }
    menu->addSeparator();
    auto *remove = menu->addMenu(tr("Delete preset"));
    for (const auto &name : savedFilters.keys()) {
        remove->addAction(QString(name).replace("&", "&&"), this, [this, name] {
            if (QMessageBox::question(this, tr("Delete preset"), tr("Delete “%1”?").arg(name),
                                      QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) return;
            savedFilters.remove(name);
            AppSettings::saveOnline(provider->settingsKey(), {provider->filters(), savedFilters});
        });
    }
}

void OnlineDialog::savePreset() {
    const auto name = QInputDialog::getText(this, tr("Save filters"), tr("Preset name:")).trimmed();
    if (name.isEmpty()) return;
    if (savedFilters.contains(name) && QMessageBox::question(this, tr("Replace preset"),
            tr("Replace “%1” with the current filters?").arg(name),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) return;
    savedFilters.insert(name, provider->filters());
    AppSettings::saveOnline(provider->settingsKey(), {provider->filters(), savedFilters});
}

void OnlineDialog::startSearch() {
    refresh->stop();
    provider->beginSearch(searchText);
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

void OnlineDialog::request(QNetworkRequest request, int limit, std::function<void(QByteArray, QString)> done) {
    request.setRawHeader("User-Agent", "PlasmaSpan (+https://github.com/kstorbakken/plasmaspan)");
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
        else if ((code == 401 || code == 403) && reply->request().hasRawHeader("Authorization"))
            done({}, tr("%1 rejected the API key. Check the key and press Search again.").arg(provider->name()));
        else if (code == 429) done({}, tr("%1’s request limit was reached. Try again later.").arg(provider->name()));
        else if (reply->error() != QNetworkReply::NoError) done({}, reply->errorString());
        else if (code != 200) done({}, tr("Unexpected HTTP response (%1).").arg(code));
        else done(reply->readAll(), {});
    });
}

void OnlineDialog::updateActions() {
    const bool selected = !downloading && gallery->currentItem();
    source->setEnabled(selected && gallery->currentItem()->data(Qt::UserRole).toInt() >= 0);
    preview->setEnabled(selected);
    save->setEnabled(selected);
    edit->setEnabled(selected);
    gallery->setEnabled(!downloading);
    query->setEnabled(!downloading);
    service->setEnabled(!downloading);
    providers->setEnabled(!downloading);
    presets->setEnabled(!downloading);
    reset->setEnabled(!downloading);
    search->setEnabled(!downloading);
    saveLayout->setEnabled(!downloading);
    collection->setEnabled(!downloading);
    newCollection->setEnabled(!downloading);
    previous->setEnabled(!downloading && page > 1);
    next->setEnabled(!downloading && page < lastPage);
}

void OnlineDialog::clearResults(int number) {
    cancelRequests();
    gallery->clear();
    items.clear();
    previewBytes.clear();
    pasted = {};
    pastedPath.clear();
    page = lastPage = number;
    pageLabel->clear();
}

void OnlineDialog::browse(int number) {
    clearResults(number);
    const auto issue = provider->searchIssue();
    if (!issue.isEmpty()) {
        status->setText(issue);
        updateActions();
        return;
    }
    status->setText(tr("Searching %1…").arg(provider->name()));
    updateActions();
    if (provider->hasCachedPage()) {
        showResults({});
        return;
    }
    request(provider->pageRequest(page), 4 * 1024 * 1024,
        [this](const QByteArray &bytes, const QString &error) {
            if (!error.isEmpty()) status->setText(error);
            else showResults(bytes);
        });
}

void OnlineDialog::showResults(const QByteArray &bytes) {
    const auto result = provider->readPage(bytes, &items, &lastPage, page);
    if (!result.success) {
        status->setText(result.message);
        return;
    }
    pageLabel->setText(provider->knowsPageCount() ? tr("%1 of %2").arg(page).arg(qMax(page, lastPage))
                                                 : tr("Page %1").arg(page));
    if (pasted.isNull())
        status->setText(items.isEmpty() ? tr("No results. Try different keywords or filters.")
                                        : tr("Select a wallpaper to preview, edit, or save."));
    for (int i = 0; i < items.size(); ++i) {
        const auto &item = items.at(i);
        const auto caption = tr("%1 × %2").arg(item.size.width()).arg(item.size.height());
        auto *tile = new QListWidgetItem(caption, gallery);
        tile->setData(Qt::UserRole, i);
        tile->setData(OnlineGallery::DimensionsRole, item.size);
        const auto title = item.title.isEmpty() ? item.id : item.title;
        tile->setToolTip(tr("%1 · %2 — %3").arg(provider->name(), title, caption).toHtmlEscaped());
        request(QNetworkRequest(item.thumbnail), 2 * 1024 * 1024, [tile](const QByteArray &data, const QString &error) {
            const auto image = OnlineProvider::decode(data, true);
            if (image.isNull()) {
                tile->setText(tr("Preview unavailable"));
                tile->setToolTip(tile->toolTip() + '\n' + error);
            } else tile->setData(Qt::DecorationRole, QPixmap::fromImage(image));
        });
    }
    gallery->fitPage();
    updateActions();
}

bool OnlineDialog::eventFilter(QObject *object, QEvent *event) {
    // Route browser images to the gallery even if the clipboard also offers
    // text or HTML. Leave plain text paste to the search field.
    if (object == query && event->type() == QEvent::KeyPress
        && static_cast<QKeyEvent *>(event)->matches(QKeySequence::Paste)) {
        const auto *mime = QApplication::clipboard()->mimeData();
        if (mime && mime->hasImage()) {
            pasteImage();
            return true;
        }
    }
    return QDialog::eventFilter(object, event);
}

void OnlineDialog::pasteImage() {
    if (downloading) return;
    QImage image;
    const auto result = ClipboardImage::read(&image);
    if (!result.success) {
        status->setText(result.message);
        return;
    }
    // An outstanding search may still append its results after this tile.
    if (refresh->isActive()) startSearch();
    const bool replace = !pasted.isNull();
    pasted = image;
    pastedPath.clear();
    auto *tile = replace ? gallery->item(0) : new QListWidgetItem;
    tile->setText(tr("Clipboard · %1 × %2").arg(image.width()).arg(image.height()));
    tile->setData(Qt::UserRole, -1);
    tile->setData(OnlineGallery::DimensionsRole, image.size());
    tile->setData(Qt::DecorationRole, QPixmap::fromImage(image.scaled(800, 600, Qt::KeepAspectRatio, Qt::SmoothTransformation)));
    if (!replace) gallery->insertItem(0, tile);
    gallery->fitPage();
    gallery->setCurrentItem(tile);
    gallery->scrollToTop();
    gallery->setFocus();
    status->setText(tr("Pasted image ready to preview, edit, or save."));
    updateActions();
}

void OnlineDialog::importSelected(Action action) {
    const int index = gallery->currentItem()->data(Qt::UserRole).toInt();
    if (index < 0) {
        if (action == Action::Preview) {
            previewImage(pasted);
            return;
        }
        if (action == Action::Save && pastedPath.isEmpty()) {
            const auto result = ClipboardImage::save(originalsFolder, pasted);
            if (!result.success) {
                status->setText(result.message);
                return;
            }
            pastedPath = result.paths.first();
        }
        finishImport(action == Action::Edit, pastedPath, pasted, tr("clipboard image"));
        return;
    }
    const auto item = items.at(index);
    if (!previewBytes.isEmpty()) {
        useDownload(action, item, previewBytes);
        return;
    }
    downloading = true;
    updateActions();
    status->setText(tr("Downloading from %1…").arg(provider->name()));
    request(QNetworkRequest(item.original), 64 * 1024 * 1024,
        [this, item, action](const QByteArray &bytes, const QString &error) {
            if (!error.isEmpty()) status->setText(error);
            else useDownload(action, item, bytes);
            downloading = false;
            updateActions();
        });
}

void OnlineDialog::useDownload(Action action, const OnlineWallpaper &item, const QByteArray &bytes) {
    if (action == Action::Preview) {
        const auto image = OnlineProvider::decode(bytes, false);
        if (image.isNull()) {
            status->setText(tr("Could not preview this image. Choose a JPEG or PNG up to 64 megapixels."));
            return;
        }
        // Reuse this download for another layout or a subsequent save of this selection.
        previewBytes = bytes;
        previewImage(image);
        return;
    }
    QImage image;
    const auto original = provider->saveOriginal(originalsFolder, item.id, bytes, &image);
    if (!original.success) {
        status->setText(original.message);
        return;
    }
    const auto name = item.title.isEmpty() ? tr("%1 %2").arg(provider->name(), item.id) : item.title;
    finishImport(action == Action::Edit, original.paths.first(), image, fontMetrics().elidedText(name, Qt::ElideRight, 260));
}

void OnlineDialog::previewImage(const QImage &image) {
    status->setText(tr("Preparing desktop preview…"));
    status->repaint();
    QImage rendered;
    QList<ScreenCrop> screens;
    const auto layout = static_cast<BatchLayout>(saveLayout->currentData().toInt());
    const auto prepared = OnlineProvider::prepareLayout(image, layout, &rendered, &screens);
    if (!prepared.success) {
        status->setText(prepared.message);
        return;
    }
    DBusPlasmaApplicator plasma;
    WallpaperPreview desktop(previewApplicator ? *previewApplicator : plasma);
    const auto preferences = AppSettings::load();
    const auto result = desktop.showOnDesktop(this, rendered, screens, preferences.previewSeconds,
                                              preferences.showDesktopDuringPreview);
    switch (result) {
    case WallpaperPreview::Outcome::Failed:
        status->setText(tr("Could not start the desktop preview."));
        break;
    case WallpaperPreview::Outcome::DesktopDismissed:
        status->setText(tr("Preview ended early because Plasma left Show Desktop mode."));
        break;
    case WallpaperPreview::Outcome::Finished:
        status->setText(tr("Preview ended. Your previous wallpaper has been restored."));
        break;
    }
}

void OnlineDialog::finishImport(bool openEditor, const QString &original, const QImage &image, const QString &name) {
    if (openEditor) {
        downloaded = image;
        path = original;
        accept();
        return;
    }
    const auto group = collection->currentData().toString();
    const auto saved = OnlineProvider::saveToLibrary(root, original, image, group,
        static_cast<BatchLayout>(saveLayout->currentData().toInt()));
    if (!saved.success) status->setText(saved.message);
    else status->setText(group.isEmpty() ? tr("Saved %1 to the Library.").arg(name)
                                         : tr("Saved %1 to “%2”.").arg(name, group));
}
