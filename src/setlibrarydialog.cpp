#include "setlibrarydialog.h"

#include "monitorlayout.h"
#include "appsettings.h"
#include "slideshowdialog.h"
#include "wallpapersetlist.h"
#include <QBitmap>
#include <QCheckBox>
#include <QComboBox>
#include <QMenu>
#include <QDateTime>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QImageReader>
#include <QLabel>
#include <QMessageBox>
#include <QPainter>
#include <QPlainTextEdit>
#include <QProgressDialog>
#include <QPushButton>
#include <QRegion>
#include <QStyle>
#include <QStyledItemDelegate>
#include <QStyleOptionViewItem>
#include <QScreen>
#include <QSignalBlocker>
#include <QSplitter>
#include <QSet>
#include <QTextLayout>
#include <QThread>
#include <QTimer>
#include <QVBoxLayout>
#include <algorithm>
#include <memory>
#include <utility>

class LibraryPreview final : public QWidget {
public:
    explicit LibraryPreview(QWidget *parent) : QWidget(parent) {
        setObjectName("setPreview");
        setMinimumSize(200, 140);
        renderTimer.setSingleShot(true);
        connect(&renderTimer, &QTimer::timeout, this, [this] {
            if (bounds.isEmpty()) return;
            const auto pixels = (fittedSize() * devicePixelRatioF()).toSize();
            if (pixels == image.size()) return;
            image = SetLibrary::preview(set, pixels);
            update();
        });
    }

    void showSet(const WallpaperSet *selected) {
        set = selected ? *selected : WallpaperSet{};
        QRect area;
        for (const auto &screen : std::as_const(set.screens)) area = area.united(screen.cropRect);
        bounds = area.size();
        image = {};
        renderTimer.start(0);
        update();
    }

private:
    QSizeF fittedSize() const {
        return QSizeF(bounds).scaled(size(), Qt::KeepAspectRatio).expandedTo(QSizeF(1, 1));
    }

    void resizeEvent(QResizeEvent *) override {
        // Scale the cached image during a drag, then decode the crops at the new resolution.
        renderTimer.start(image.isNull() ? 0 : 100);
    }

    void paintEvent(QPaintEvent *) override {
        if (image.isNull()) return;
        QRect target(QPoint(), fittedSize().toSize());
        target.moveCenter(rect().center());
        QPainter painter(this);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        painter.drawImage(target, image);
    }

    QTimer renderTimer;
    WallpaperSet set;
    QSize bounds;
    QImage image;
};

namespace {
const QSize maximumThumbnail(420, 128);

class LibraryNameDelegate final : public QStyledItemDelegate {
public:
    explicit LibraryNameDelegate(WallpaperSetList *list) : QStyledItemDelegate(list), list(list) {}

private:
    void initStyleOption(QStyleOptionViewItem *option, const QModelIndex &index) const override {
        QStyledItemDelegate::initStyleOption(option, index);
        option->decorationPosition = QStyleOptionViewItem::Top;
        option->decorationAlignment = Qt::AlignLeading | Qt::AlignTop;
        option->displayAlignment = Qt::AlignLeading | Qt::AlignTop;
        option->textElideMode = Qt::ElideNone;

        // Qt also asks for a size hint with no cell rect, so use the column width for wrapping.
        auto cell = *option;
        cell.rect.setWidth(list->columnWidth(WallpaperSetList::Name));
        const auto *style = list->style();
        const auto textRect = style->subElementRect(QStyle::SE_ItemViewItemText, &cell, list);
        const int margin = style->pixelMetric(QStyle::PM_FocusFrameHMargin, &cell, list) + 1;
        const int width = std::max(1, textRect.width() - 2 * margin);
        if (option->fontMetrics.horizontalAdvance(option->text) <= width) return;

        QTextLayout layout(option->text, option->font, list);
        QTextOption wrapping;
        wrapping.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
        layout.setTextOption(wrapping);
        layout.beginLayout();
        QStringList lines;
        for (auto line = layout.createLine(); line.isValid(); line = layout.createLine()) {
            line.setLineWidth(width);
            lines.append(option->text.mid(line.textStart(), line.textLength()));
        }
        layout.endLayout();
        option->text = lines.join(QChar::LineSeparator);
    }

    const WallpaperSetList *list;
};

QIcon libraryThumbnail(const WallpaperSet &set, const QSize &size) {
    const auto preview = QPixmap::fromImage(SetLibrary::preview(set, size));
    const QRect content = QRegion(preview.mask()).boundingRect();
    if (content.isEmpty()) return QIcon(preview);
    return QIcon(preview.copy(content.adjusted(0, -4, 0, 4).intersected(preview.rect())));
}
}

SetLibraryDialog::SetLibraryDialog(QWidget *parent, const QString &root)
    : QDialog(parent), library(root), collections(root) {
    setWindowTitle(tr("Wallpaper Set Library"));
    resize(850, 580);
    auto *layout = new QVBoxLayout(this);
    status = new QLabel(this);
    status->setWordWrap(true);
    status->setTextFormat(Qt::PlainText);
    auto *collectionControls = new QHBoxLayout;
    collectionFilter = new QComboBox(this);
    collectionFilter->setObjectName("collectionFilter");
    collectionFilter->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    collectionFilter->setMinimumContentsLength(15);
    collectionFilter->setMaximumWidth(420);
    collectionControls->addWidget(collectionFilter, 1);
    auto *manage = new QPushButton(tr("Manage collections"), this);
    auto *menu = new QMenu(manage);
    manage->setMenu(menu);
    menu->addAction(tr("New collection…"), this, [this] { editCollection(false); });
    renameCollection = menu->addAction(tr("Rename collection…"), this, [this] { editCollection(true); });
    deleteCollection = menu->addAction(tr("Delete collection…"), this, [this] {
        const auto name = collectionFilter->currentData().toString();
        QMessageBox confirm(QMessageBox::Question, tr("Delete collection"),
            tr("Delete “%1”? All wallpaper sets and saved playlists will be kept.").arg(name),
            QMessageBox::Yes | QMessageBox::Cancel, this);
        confirm.setDefaultButton(QMessageBox::Cancel);
        confirm.setTextFormat(Qt::PlainText);
        if (confirm.exec() != QMessageBox::Yes) return;
        report(collections.remove(name));
        refresh();
    });
    collectionControls->addWidget(manage);
    addToCollection = new QPushButton(tr("Add to collection"), this);
    addToCollection->setObjectName("addToCollection");
    auto *addMenu = new QMenu(addToCollection);
    addToCollection->setMenu(addMenu);
    connect(addMenu, &QMenu::aboutToShow, this, [this, addMenu] {
        addMenu->clear();
        addMenu->addAction(tr("New collection…"), this, [this] { editCollection(false, actionIds()); });
        if (!groups.isEmpty()) addMenu->addSeparator();
        for (const auto &name : groups.keys()) {
            addMenu->addAction(QString(name).replace("&", "&&"), this, [this, name] {
                const auto result = collections.addSets(name, actionIds());
                report(result);
                refresh();
                if (result.success) status->setText(tr("Added selection to “%1”.").arg(name));
            });
        }
    });
    collectionControls->addWidget(addToCollection);
    removeFromCollection = new QPushButton(tr("Remove from collection"), this);
    removeFromCollection->setObjectName("removeFromCollection");
    connect(removeFromCollection, &QPushButton::clicked, this, [this] {
        report(collections.removeSets(collectionFilter->currentData().toString(), actionIds()));
        refresh();
    });
    collectionControls->addWidget(removeFromCollection);
    collectionControls->addStretch();
    auto *slideshowButton = new QPushButton(tr("Slideshow…"), this);
    slideshowButton->setObjectName("configureSlideshow");
    collectionControls->addWidget(slideshowButton);
    connect(slideshowButton, &QPushButton::clicked, this, [this, root] {
        SlideshowDialog dialog(this, root);
        dialog.exec();
        refresh();
    });
    layout->addLayout(collectionControls);
    connect(collectionFilter, &QComboBox::currentIndexChanged, this, [this] { refresh(); });
    auto *selectionControls = new QHBoxLayout;
    selectAllCheckBox = new QCheckBox(tr("Select all"), this);
    selectAllCheckBox->setObjectName("selectAllSets");
    selectAllCheckBox->setTristate(true);
    selectionControls->addWidget(selectAllCheckBox);
    recropOutdatedButton = new QPushButton(this);
    recropOutdatedButton->setObjectName("recropOutdatedSets");
    recropOutdatedButton->setAutoDefault(false);
    recropOutdatedButton->setToolTip(tr("Update all outdated sets in this list for the current monitors."));
    selectionControls->addWidget(recropOutdatedButton);
    connect(recropOutdatedButton, &QPushButton::clicked, this, [this] { recropSets(RecropMode::SavedFraming); });
    batchActionsButton = new QPushButton(tr("Batch Actions"), this);
    batchActionsButton->setObjectName("batchActions");
    batchActionsButton->setAutoDefault(false);
    auto *batchMenu = new QMenu(batchActionsButton);
    batchActionsButton->setMenu(batchMenu);
    recropCheckedAction = batchMenu->addAction(QString(), this, [this] { recropSets(RecropMode::SavedFraming); });
    batchMenu->addSeparator();
    batchMenu->addAction(tr("Stretch Across Screens…"), this, [this] { recropSets(RecropMode::Stretch); });
    batchMenu->addAction(tr("Fill Panorama…"), this, [this] { recropSets(RecropMode::Panorama); });
    selectionControls->addWidget(batchActionsButton);
    status->setAlignment(Qt::AlignTrailing | Qt::AlignVCenter);
    selectionControls->addWidget(status, 1);
    layout->addLayout(selectionControls);
    auto *splitter = new QSplitter(this);
    splitter->setChildrenCollapsible(false);
    list = new WallpaperSetList(splitter);
    list->setObjectName("setList");
    list->setIconSize(QSize(120, 70));
    list->setMinimumWidth(230);
    list->setUniformRowHeights(false);
    list->setItemDelegateForColumn(WallpaperSetList::Name, new LibraryNameDelegate(list));
    connect(list->header(), &QHeaderView::sectionResized, list, [this](int column) {
        if (column != WallpaperSetList::Name) return;
        const int width = list->columnWidth(column) - style()->pixelMetric(QStyle::PM_IndicatorWidth) - 16;
        const int thumbnailWidth = qBound(64, width, maximumThumbnail.width());
        list->setIconSize(QSize(thumbnailWidth, qMin(maximumThumbnail.height(), thumbnailWidth * 9 / 16)));
        list->doItemsLayout();
    }, Qt::QueuedConnection);
    list->sortBy(WallpaperSetList::DateAdded, Qt::DescendingOrder);
    auto *panel = new QWidget(splitter);
    auto *panelLayout = new QVBoxLayout(panel);
    panelLayout->setContentsMargins(6, 0, 0, 0);
    auto *heading = new QHBoxLayout;
    setName = new QLabel(panel);
    setName->setTextFormat(Qt::PlainText);
    setName->setTextInteractionFlags(Qt::TextSelectableByMouse);
    setName->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    auto titleFont = setName->font();
    titleFont.setBold(true);
    setName->setFont(titleFont);
    heading->addWidget(setName, 1);
    panelLayout->addLayout(heading);
    layoutNotice = new QLabel(panel);
    layoutNotice->setObjectName("setLayoutNotice");
    layoutNotice->setTextFormat(Qt::PlainText);
    layoutNotice->setWordWrap(true);
    panelLayout->addWidget(layoutNotice);
    recropButton = new QPushButton(tr("Re-crop Original…"), panel);
    recropButton->setObjectName("recropSet");
    recropButton->setToolTip(tr("Open the original image in the editor with this set's saved framing."));
    recropButton->setAutoDefault(false);
    heading->addWidget(recropButton);
    connect(recropButton, &QPushButton::clicked, this, &SetLibraryDialog::openSourceForRecrop);
    auto *previewSplitter = new QSplitter(Qt::Vertical, panel);
    previewSplitter->setChildrenCollapsible(false);
    preview = new LibraryPreview(previewSplitter);
    details = new QPlainTextEdit(previewSplitter);
    details->setReadOnly(true);
    details->document()->setDocumentMargin(8);
    previewSplitter->setSizes({600, 260});
    panelLayout->addWidget(previewSplitter, 1);
    splitter->setSizes({320, 640});
    layout->addWidget(splitter, 1);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    applyButton = buttons->addButton(tr("Reapply"), QDialogButtonBox::ActionRole);
    applyButton->setObjectName("reapplySet");
    lockScreenButton = buttons->addButton(tr("Set as Lock Screen"), QDialogButtonBox::ActionRole);
    lockScreenButton->setObjectName("applyLockScreen");
    lockScreenButton->setToolTip(tr("Apply this set across all connected lock screen displays."));
    lockScreenButton->setAutoDefault(false);
    renameButton = buttons->addButton(tr("Rename"), QDialogButtonBox::ActionRole);
    renameButton->setObjectName("renameSet");
    renameButton->setIcon(QIcon::fromTheme(QStringLiteral("edit-rename"),
                                          style()->standardIcon(QStyle::SP_FileDialogDetailedView)));
    deleteButton = buttons->addButton(tr("Delete selected"), QDialogButtonBox::ActionRole);
    deleteButton->setObjectName("deleteSelectedSets");
    deleteButton->setIcon(QIcon::fromTheme(QStringLiteral("edit-delete"),
                                          style()->standardIcon(QStyle::SP_TrashIcon)));
    exportButton = buttons->addButton(tr("Export"), QDialogButtonBox::ActionRole);
    exportButton->setObjectName("exportSet");
    exportButton->setIcon(QIcon::fromTheme(QStringLiteral("document-save-as"),
                                          style()->standardIcon(QStyle::SP_DialogSaveButton)));
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(list, &WallpaperSetList::currentItemChanged, this, [this] { select(); });
    connect(list, &WallpaperSetList::itemChanged, this, [this] { updateBulkControls(); });
    connect(selectAllCheckBox, &QCheckBox::clicked, this, [this](bool checked) {
        const auto state = checked ? Qt::Checked : Qt::Unchecked;
        const QSignalBlocker blocker(list);
        for (int i = 0; i < list->topLevelItemCount(); ++i)
            list->topLevelItem(i)->setCheckState(WallpaperSetList::Name, state);
        updateBulkControls();
    });
    connect(exportButton, &QPushButton::clicked, this, [this] {
        const QStringList ids = actionIds();
        if (ids.size() != 1) return;
        auto preferences = AppSettings::load();
        const QString directory = QFileDialog::getExistingDirectory(
            this, tr("Export wallpaper crops"), preferences.exportDirectory,
            QFileDialog::ShowDirsOnly);
        if (directory.isEmpty()) return;
        ExportOptions options{directory, preferences.fileNameTemplate, preferences.collisionPolicy,
                              preferences.outputFormat, preferences.jpegQuality};
        auto result = library.exportSet(ids.first(), options);
        if (!result.success && result.error == OperationError::Collision
            && options.collisionPolicy == CollisionPolicy::Ask) {
            QMessageBox question(QMessageBox::Question, tr("Export files already exist"),
                tr("Replace the existing crop files or create a new revision?"),
                QMessageBox::Cancel, this);
            auto *replace = question.addButton(tr("Replace"), QMessageBox::DestructiveRole);
            auto *revision = question.addButton(tr("New Revision"), QMessageBox::AcceptRole);
            question.exec();
            if (question.clickedButton() == replace)
                options.collisionPolicy = CollisionPolicy::Replace;
            else if (question.clickedButton() == revision)
                options.collisionPolicy = CollisionPolicy::Revision;
            else
                return;
            result = library.exportSet(ids.first(), options);
        }
        if (!result.success) {
            report(result);
            return;
        }
        preferences.exportDirectory = directory;
        AppSettings::save(preferences);
        status->setText(tr("Exported %n wallpaper crop(s) to %1.", nullptr, result.paths.size())
                            .arg(directory));
    });
    connect(applyButton, &QPushButton::clicked, this, [this] {
        const QStringList ids = actionIds();
        if (ids.size() != 1) return;
        const QString id = ids.first();
        QList<QRect> geometries;
        for (const auto *screen : QGuiApplication::screens()) geometries.append(screen->geometry());
        DBusPlasmaApplicator applicator;
        const auto result = library.reapply(id, geometries, applicator);
        refresh(id);
        report(result);
        if (result.success) status->setText(tr("Set applied to the current Plasma activity."));
    });
    connect(lockScreenButton, &QPushButton::clicked, this, &SetLibraryDialog::applyLockScreen);
    connect(renameButton, &QPushButton::clicked, this, [this] {
        const auto *selected = actionSet(actionIds());
        if (!selected) return;
        const auto set = *selected;
        bool accepted = false;
        const QString name = QInputDialog::getText(this, tr("Rename set"), tr("Name:"),
                                                   QLineEdit::Normal, set.name, &accepted);
        if (!accepted) return;
        report(library.rename(set.id, name));
        refresh(set.id);
    });
    connect(deleteButton, &QPushButton::clicked, this, [this] {
        const QStringList ids = actionIds();
        if (ids.isEmpty()) return;
        QStringList names;
        for (const auto &set : entries)
            if (ids.contains(set.id)) names.append(set.name);
        const QString prompt = ids.size() == 1
            ? tr("Delete “%1” and its generated images? Your source image and exports will be kept. "
                 "Sets still referenced by Plasma cannot be deleted.").arg(names.value(0))
            : tr("Delete %n selected wallpaper set(s) and their generated images? Your source images "
                 "and exports will be kept. Sets still referenced by Plasma cannot be deleted.",
                 nullptr, ids.size());
        QMessageBox question(QMessageBox::Warning, tr("Delete wallpaper set"),
            prompt, QMessageBox::Yes | QMessageBox::Cancel, this);
        question.setTextFormat(Qt::PlainText);
        question.setDefaultButton(QMessageBox::Cancel);
        question.button(QMessageBox::Yes)->setText(
            ids.size() == 1 ? tr("Delete") : tr("Delete selected"));
        if (question.exec() != QMessageBox::Yes) return;
        DBusPlasmaApplicator applicator;
        QStringList failures;
        QStringList deletedIds;
        for (int i = 0; i < ids.size(); ++i) {
            const auto result = library.remove(ids[i], applicator);
            if (result.success) deletedIds.append(ids[i]);
            else failures.append(tr("%1: %2").arg(names.value(i), result.message));
        }
        report(collections.forgetDeletedSets(deletedIds));
        SystemdSlideshowScheduler scheduler;
        const auto updated = Slideshow().removeSets(deletedIds, scheduler);
        if (!updated.success)
            QMessageBox::warning(this, tr("Could not update slideshow"),
                tr("The deleted sets could not be removed from the slideshow playlists. %1").arg(updated.message));
        refresh();
        if (failures.isEmpty()) {
            status->setText(tr("Deleted %n wallpaper set(s).", nullptr, deletedIds.size()));
        } else {
            status->setText(tr("Deleted %1 of %2 selected wallpaper sets.").arg(deletedIds.size()).arg(ids.size()));
            QMessageBox warning(QMessageBox::Warning, tr("Some wallpaper sets were not deleted"),
                tr("%n selected set(s) could not be deleted.", nullptr, failures.size()),
                QMessageBox::Ok, this);
            warning.setDetailedText(failures.join('\n'));
            warning.exec();
        }
    });
    refresh();
}

void SetLibraryDialog::editCollection(bool rename, const QStringList &ids) {
    const QString previous = rename ? collectionFilter->currentData().toString() : QString();
    bool ok = false;
    const auto name = QInputDialog::getText(this, rename ? tr("Rename collection") : tr("New collection"),
        tr("Collection name:"), QLineEdit::Normal, previous, &ok).trimmed();
    if (!ok) return;
    const auto result = rename ? collections.rename(previous, name) : collections.create(name, ids);
    if (!result.success) return report(result);
    refresh({}, name);
}

void SetLibraryDialog::refreshCollections(const QString &name) {
    const QSignalBlocker blocker(collectionFilter);
    collectionFilter->clear();
    collectionFilter->addItem(tr("All sets"));
    for (const auto &key : groups.keys()) collectionFilter->addItem(key, key);
    collectionFilter->setCurrentIndex(qMax(0, collectionFilter->findData(name)));
    const bool filtered = collectionFilter->currentIndex() > 0;
    renameCollection->setEnabled(filtered);
    deleteCollection->setEnabled(filtered);
    removeFromCollection->setVisible(filtered);
}

void SetLibraryDialog::refresh(const QString &selectedId, const QString &collection) {
    const QString currentId = selectedId.isEmpty() ? WallpaperSetList::setId(list->currentItem()) : selectedId;
    const QStringList checkedList = checkedIds();
    const QSet<QString> checked(checkedList.cbegin(), checkedList.cend());
    const QSignalBlocker blocker(list);
    list->clear();
    const auto loaded = collections.load(&groups);
    refreshCollections(collection.isNull() ? collectionFilter->currentData().toString() : collection);
    const auto filter = collectionFilter->currentData().toString();
    entries = library.sets();
    if (!filter.isEmpty()) {
        const auto &ids = groups.constFind(filter).value();
        const QSet<QString> members(ids.cbegin(), ids.cend());
        entries.removeIf([&](const auto &set) { return !members.contains(set.id); });
    }
    layoutMismatches.clear();
    const auto monitors = MonitorLayout::connectedMonitors();
    const auto monitorPreferences = AppSettings::loadMonitors();
    const auto warning = QIcon::fromTheme(QStringLiteral("dialog-warning"),
                                          style()->standardIcon(QStyle::SP_MessageBoxWarning));
    const int iconSize = style()->pixelMetric(QStyle::PM_SmallIconSize);
    const QIcon warningIcon(warning.pixmap(iconSize, iconSize));
    QTreeWidgetItem *selected = nullptr;
    for (const auto &set : entries) {
        auto *item = list->addSet(set, libraryThumbnail(set, maximumThumbnail),
                                  checked.contains(set.id) ? Qt::Checked : Qt::Unchecked);
        if (set.problem.isEmpty() && !SetLibrary::matchesMonitorLayout(set, monitors, monitorPreferences)) {
            layoutMismatches.insert(set.id);
            item->setIcon(WallpaperSetList::DateAdded, warningIcon);
            const QString date = item->toolTip(WallpaperSetList::DateAdded);
            const QString notice = tr("Saved crops use a different monitor layout.");
            item->setToolTip(WallpaperSetList::DateAdded, date.isEmpty() ? notice : notice + '\n' + date);
        }
        if (set.id == currentId) selected = item;
    }
    list->refreshSort();
    status->setText(entries.isEmpty()
        ? tr("No wallpaper sets yet. Open an image and choose Save to Library or Apply.")
        : tr("%n saved set(s). Reapply uses the current Plasma activity.", nullptr, entries.size()));
    if (!loaded.success) status->setText(loaded.message);
    else if (entries.isEmpty() && !filter.isEmpty())
        status->setText(tr("This collection is empty. Choose All sets and use Add to collection."));
    if (!entries.isEmpty()) list->setCurrentItem(selected ? selected : list->topLevelItem(0));
    select();
    updateBulkControls();
}

void SetLibraryDialog::select() {
    const auto *selected = actionSet({WallpaperSetList::setId(list->currentItem())});
    details->clear();
    preview->showSet(selected);
    setName->setText(selected ? selected->name : QString());
    setName->setToolTip(setName->text());
    const bool layoutChanged = selected && layoutMismatches.contains(selected->id);
    layoutNotice->setVisible(layoutChanged);
    recropButton->setVisible(selected && selected->problem.isEmpty());
    if (!selected) {
        updateBulkControls();
        return;
    }
    const auto &set = *selected;
    if (layoutChanged) {
        const QFileInfo source(set.manifest.value("sourcePath").toString());
        layoutNotice->setText(source.isAbsolute() && source.isFile() && source.isReadable()
            ? tr("Saved crops use a different monitor layout. Re-crop the original image to update the set.")
            : tr("Saved crops use a different monitor layout. Locate the original image to re-crop and update the set."));
    }
    const auto &m = set.manifest;
    const auto date = QDateTime::fromString(m.value("createdAt").toString(), Qt::ISODateWithMs);
    QString text = tr("Source: %1\nCreated: %2\nLast apply result: %3\n")
        .arg(m.value("sourcePath").toString(m.value("sourceName").toString()),
             date.isValid() ? date.toLocalTime().toString(Qt::TextDate) : tr("Unknown"),
             m.value("status").toString());
    QStringList names;
    for (auto it = groups.cbegin(); it != groups.cend(); ++it)
        if (it.value().contains(set.id)) names.append(it.key());
    if (!names.isEmpty()) text += tr("Collections: %1\n").arg(names.join(", "));
    if (!set.problem.isEmpty()) text += '\n' + set.problem + '\n';
    if (!m.value("error").toString().isEmpty()) text += '\n' + m.value("error").toString() + '\n';
    for (int i = 0; i < set.screens.size(); ++i) {
        const auto &s = set.screens[i];
        text += tr("\nScreen %1 — %2     Layout: %3 × %4 at (%5, %6)     Crop: %7 × %8 at (%9, %10)\nFile: %11\n")
            .arg(s.number).arg(s.name).arg(s.desktopGeometry.width()).arg(s.desktopGeometry.height())
            .arg(s.desktopGeometry.x()).arg(s.desktopGeometry.y()).arg(s.cropRect.width()).arg(s.cropRect.height())
            .arg(s.cropRect.x()).arg(s.cropRect.y()).arg(set.paths.value(i));
    }
    details->setPlainText(text);
    updateBulkControls();
}

void SetLibraryDialog::openSourceForRecrop() {
    const auto *selected = actionSet({WallpaperSetList::setId(list->currentItem())});
    if (!selected || !selected->problem.isEmpty()) return;
    const QFileInfo recorded(selected->manifest.value("sourcePath").toString());
    QString path = recorded.absoluteFilePath();
    if (!recorded.isAbsolute() || !recorded.isFile() || !QImageReader(path).canRead()) {
        const QString directory = recorded.isAbsolute() && recorded.dir().exists()
            ? recorded.absolutePath() : AppSettings::load().inputDirectory;
        path = QFileDialog::getOpenFileName(this, tr("Locate the original wallpaper image"), directory,
                                            tr("Images (*.jpg *.jpeg *.png *.bmp *.webp);;All files (*)"));
    }
    if (path.isEmpty()) return;
    recropSource = path;
    recropSet = *selected;
    accept();
}

QSet<QString> SetLibraryDialog::outdatedIds(const QStringList &checked) const {
    if (checked.isEmpty()) return layoutMismatches;
    return QSet<QString>(checked.cbegin(), checked.cend()).intersect(layoutMismatches);
}

void SetLibraryDialog::recropSets(RecropMode mode) {
    const auto checked = checkedIds();
    const auto ids = mode == RecropMode::SavedFraming
        ? outdatedIds(checked) : QSet<QString>(checked.cbegin(), checked.cend());
    if (ids.isEmpty()) return;
    QList<WallpaperSet> targets;
    for (const auto &set : std::as_const(entries))
        if (ids.contains(set.id)) targets.append(set);
    QString title, description, confirm;
    switch (mode) {
    case RecropMode::SavedFraming:
        title = tr("Re-crop for Current Monitors");
        description = tr("Full images and panoramas will fit the new layout. Custom crops keep their saved framing. "
                         "Sets that need manual review will be skipped. Your current wallpaper won't change.");
        confirm = tr("Re-crop");
        break;
    case RecropMode::Stretch:
        title = tr("Stretch Across Screens");
        description = tr("This replaces saved framing, even for up-to-date sets. Each original image will stretch "
                         "to the outer edges of the layout, which can change its proportions.");
        confirm = tr("Stretch");
        break;
    case RecropMode::Panorama:
        title = tr("Fill Panorama");
        description = tr("This replaces saved framing, even for up-to-date sets. Each original image will be "
                         "centered and cropped to fill the layout while keeping its proportions.");
        confirm = tr("Fill Panorama");
        break;
    }
    QString prompt;
    if (targets.size() == 1)
        prompt = tr("Re-crop “%1” for the current monitors?").arg(targets.first().name);
    else if (mode != RecropMode::SavedFraming)
        prompt = tr("Replace the saved crops for all %1 checked sets?").arg(targets.size());
    else if (checked.isEmpty())
        prompt = tr("Re-crop all %1 outdated sets in this list for the current monitors?").arg(targets.size());
    else
        prompt = tr("Re-crop the %1 outdated sets you checked for the current monitors?").arg(targets.size());
    QMessageBox question(QMessageBox::Question, title, prompt,
                         QMessageBox::Yes | QMessageBox::Cancel, this);
    question.setTextFormat(Qt::PlainText);
    question.setInformativeText(description);
    question.button(QMessageBox::Yes)->setText(confirm);
    question.setDefaultButton(QMessageBox::Cancel);
    if (question.exec() != QMessageBox::Yes) return;

    const auto monitors = MonitorLayout::connectedMonitors();
    const auto calibration = AppSettings::loadMonitors();
    const auto preferences = AppSettings::load();
    int updated = 0;
    QStringList problems;
    {
        QProgressDialog progress(tr("Re-cropping wallpaper sets…"), tr("Cancel"), 0, targets.size(), this);
        progress.setWindowTitle(title);
        progress.setValue(0);
        // Process one source at a time and finish any active replacement before stopping.
        std::unique_ptr<QThread> worker(QThread::create([&] {
            for (int i = 0; i < targets.size(); ++i) {
                if (QThread::currentThread()->isInterruptionRequested()) break;
                const auto &set = targets.at(i);
                QMetaObject::invokeMethod(&progress, [&progress, i] {
                    progress.setLabelText(tr("Re-cropping set %1 of %2…").arg(i + 1).arg(progress.maximum()));
                    progress.setValue(i);
                }, Qt::QueuedConnection);
                const auto result = SetLibrary::recrop(set, monitors, calibration,
                                                       preferences.outputFormat, preferences.jpegQuality, mode);
                if (result.success) ++updated;
                else problems.append(tr("%1: %2").arg(set.name, result.message));
            }
        }));
        connect(worker.get(), &QThread::finished, &progress, &QDialog::accept);
        worker->start();
        if (progress.exec() == QDialog::Rejected) worker->requestInterruption();
        worker->wait();
    }
    refresh();
    QString summary = tr("Updated %1 of %2 sets.").arg(updated).arg(targets.size());
    if (targets.size() == 1)
        summary = updated ? tr("Updated the saved crops.") : tr("The saved crops were not updated.");
    if (updated + problems.size() < targets.size())
        summary += tr(" Re-cropping was canceled. Completed updates were kept.");
    status->setText(summary);
    if (!problems.isEmpty()) {
        QMessageBox warning(QMessageBox::Warning, tr("Some sets were not updated"), summary,
                            QMessageBox::Ok, this);
        warning.setInformativeText(tr("See details for each skipped set. Use Re-crop Original "
                                      "to locate an original image or review the framing."));
        warning.setDetailedText(problems.join('\n'));
        warning.exec();
    }
}

QStringList SetLibraryDialog::checkedIds() const {
    return list->setIds(true);
}

QStringList SetLibraryDialog::actionIds() const {
    QStringList ids = checkedIds();
    if (ids.isEmpty() && list->currentItem())
        ids.append(WallpaperSetList::setId(list->currentItem()));
    return ids;
}

const WallpaperSet *SetLibraryDialog::actionSet(const QStringList &ids) const {
    if (ids.size() != 1) return nullptr;
    const auto found = std::find_if(entries.cbegin(), entries.cend(), [&ids](const auto &set) {
        return set.id == ids.first();
    });
    return found == entries.cend() ? nullptr : &*found;
}

void SetLibraryDialog::applyLockScreen() {
    const auto *selected = actionSet(actionIds());
    if (!selected || !selected->problem.isEmpty()) return;
    const auto result = library.applyLockScreen(selected->id, MonitorLayout::connectedMonitors());
    report(result);
    if (result.success) status->setText(tr("This set will span your displays the next time you lock your screen."));
}

void SetLibraryDialog::updateBulkControls() {
    const auto checkedSets = checkedIds();
    const int checked = checkedSets.size();
    const int outdated = outdatedIds(checkedSets).size();
    batchActionsButton->setVisible(checked > 0);
    recropCheckedAction->setEnabled(checked > 0 && outdated > 0);
    recropCheckedAction->setText(tr("Re-crop for Current Monitors (%1 outdated)…").arg(outdated));
    recropOutdatedButton->setVisible(checked == 0 && outdated > 0);
    recropOutdatedButton->setText(tr("Re-crop Outdated Sets (%1)…").arg(outdated));
    const QStringList ids = actionIds();
    const QSignalBlocker blocker(selectAllCheckBox);
    selectAllCheckBox->setEnabled(list->topLevelItemCount() > 0);
    selectAllCheckBox->setCheckState(checked == 0 ? Qt::Unchecked
                                     : checked == list->topLevelItemCount() ? Qt::Checked
                                     : Qt::PartiallyChecked);
    const auto *set = actionSet(ids);
    const bool usable = set && set->problem.isEmpty();
    applyButton->setEnabled(usable);
    lockScreenButton->setEnabled(usable);
    exportButton->setEnabled(usable);
    renameButton->setEnabled(set != nullptr);
    addToCollection->setEnabled(!ids.isEmpty());
    removeFromCollection->setEnabled(!ids.isEmpty());
    deleteButton->setEnabled(!ids.isEmpty());
    deleteButton->setText(checked > 0
        ? tr("Delete selected (%1)").arg(checked)
        : tr("Delete"));
}

void SetLibraryDialog::report(const OperationResult &result) {
    if (!result.success) QMessageBox::warning(this, tr("Wallpaper set operation failed"), result.message);
}
