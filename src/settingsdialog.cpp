#include "settingsdialog.h"

#include <QDir>
#include <QFileInfo>
#include <QTemporaryFile>
#include <QComboBox>
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QScrollArea>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QStyle>
#include <QStandardPaths>
#include <QSpinBox>
#include <QVBoxLayout>

namespace {
QWidget *directoryRow(QLineEdit **editor, QWidget *parent) {
    auto *container = new QWidget(parent);
    auto *layout = new QHBoxLayout(container);
    layout->setContentsMargins(0, 0, 0, 0);
    *editor = new QLineEdit(container);
    auto *browse = new QPushButton(QObject::tr("Browse"), container);
    browse->setIcon(QIcon::fromTheme(QStringLiteral("folder-open"),
                                    container->style()->standardIcon(QStyle::SP_DialogOpenButton)));
    layout->addWidget(*editor);
    layout->addWidget(browse);
    QObject::connect(browse, &QPushButton::clicked, container, [editor, container] {
        const QString selected = QFileDialog::getExistingDirectory(
                container, QObject::tr("Select folder"),
                (*editor)->text().isEmpty() ? (*editor)->placeholderText() : (*editor)->text(),
                QFileDialog::ShowDirsOnly);
        if (!selected.isEmpty()) (*editor)->setText(selected);
    });
    return container;
}

QLabel *hint(const QString &text, QWidget *parent) {
    auto *label = new QLabel(text, parent);
    auto font = label->font();
    if (font.pointSizeF() > 9) font.setPointSizeF(font.pointSizeF() - 1);
    label->setFont(font);
    label->setWordWrap(true);
    label->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
    return label;
}

QString picturesDirectory() {
    const QString location = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    return location.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::HomeLocation)
                              : location;
}
}

SettingsDialog::SettingsDialog(const UserPreferences &preferences, QWidget *parent)
        : QDialog(parent), initialPreferences(preferences) {
    setWindowTitle(tr("Settings"));
    resize(920, 600);
    setMinimumSize(560, 360);
    auto *outer = new QVBoxLayout(this);
    auto *row = new QHBoxLayout;
    outer->addLayout(row);
    auto *panel = new QWidget(this);
    panel->setMaximumWidth(1080);
    row->addWidget(panel);
    auto *layout = new QVBoxLayout(panel);
    layout->setContentsMargins(0, 0, 0, 0);
    scroll = new QScrollArea(panel);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setAlignment(Qt::AlignCenter);
    scroll->viewport()->setAutoFillBackground(false);
    layout->addWidget(scroll);

    auto *body = new QWidget;
    auto *groups = new QVBoxLayout(body);
    groups->setContentsMargins(0, 0, 0, 0);
    groups->setSpacing(14);
    groups->setAlignment(Qt::AlignVCenter);
    auto *folders = new QGroupBox(tr("Folders"), body);
    auto *form = new QFormLayout(folders);
    form->setFieldGrowthPolicy(QFormLayout::ExpandingFieldsGrow);
    groups->addWidget(folders);
    form->addRow(tr("Input folder:"), directoryRow(&inputDirectory, folders));
    form->addRow(tr("Export folder:"), directoryRow(&exportDirectory, folders));
    form->addRow(tr("Library folder:"), directoryRow(&libraryDirectory, folders));
    libraryDirectory->setObjectName(QStringLiteral("libraryDirectory"));
    libraryDirectory->setToolTip(tr("Switches libraries. Existing sets stay in their current folder; select it again to access them."));
    auto *originalsField = directoryRow(&originalsDirectory, folders);
    form->addRow(tr("Downloads and pasted images:"), originalsField);
    originalsDirectory->setObjectName("originalsDirectory");
    originalsDirectory->setClearButtonEnabled(true);
    originalsDirectory->setToolTip(tr("Leave blank to use the library’s originals folder. Existing files stay where they are."));
    form->labelForField(originalsField)->setToolTip(originalsDirectory->toolTip());
    connect(libraryDirectory, &QLineEdit::textChanged, this, [this](const QString &folder) {
        originalsDirectory->setPlaceholderText(QDir(folder.trimmed()).filePath("originals"));
    });

    sections = new QBoxLayout(QBoxLayout::LeftToRight);
    sections->setSpacing(14);
    groups->addLayout(sections);
    auto *exports = new QGroupBox(tr("Export"), body);
    auto *output = new QFormLayout(exports);
    output->setFieldGrowthPolicy(QFormLayout::ExpandingFieldsGrow);
    output->setRowWrapPolicy(QFormLayout::WrapLongRows);
    sections->addWidget(exports, 1);
    fileNameTemplate = new QLineEdit(exports);
    fileNameTemplate->setToolTip(tr("Fields: {source}, {screen}, {number}, {revision}, {digest}"));
    output->addRow(tr("Filename template:"), fileNameTemplate);
    output->addRow(hint(tr("Use {source}, {screen}, {number}, {revision} or {digest}."), exports));
    outputFormat = new QComboBox(exports);
    outputFormat->addItem(tr("Automatic"), QStringLiteral("automatic"));
    outputFormat->addItem(tr("JPEG"), QStringLiteral("jpeg"));
    outputFormat->addItem(tr("PNG (lossless)"), QStringLiteral("png"));
    output->addRow(tr("Image format:"), outputFormat);
    auto *formatHint = hint(tr("Automatic keeps PNGs and transparent crops lossless and uses JPEG for other photos."), exports);
    output->addRow(formatHint);
    jpegQuality = new QSpinBox(exports);
    jpegQuality->setRange(1, 100);
    jpegQuality->setSuffix(tr("%"));
    output->addRow(tr("JPEG quality:"), jpegQuality);
    collisionPolicy = new QComboBox(exports);
    collisionPolicy->addItem(tr("Ask each time"), QStringLiteral("ask"));
    collisionPolicy->addItem(tr("Create a new revision"), QStringLiteral("revision"));
    collisionPolicy->addItem(tr("Replace existing files"), QStringLiteral("replace"));
    output->addRow(tr("When files exist:"), collisionPolicy);
    output->addRow(hint(tr("New revisions add -rN to each filename unless the template includes {revision}."), exports));

    auto *options = new QVBoxLayout;
    sections->addLayout(options, 1);
    auto *previewGroup = new QGroupBox(tr("Desktop preview"), body);
    auto *preview = new QFormLayout(previewGroup);
    preview->setFieldGrowthPolicy(QFormLayout::ExpandingFieldsGrow);
    options->addWidget(previewGroup);
    previewSeconds = new QSpinBox(previewGroup);
    previewSeconds->setObjectName(QStringLiteral("previewSeconds"));
    previewSeconds->setRange(1, 300);
    const auto updateDurationUnit = [this](int seconds) {
        previewSeconds->setSuffix(seconds == 1 ? tr(" second") : tr(" seconds"));
    };
    connect(previewSeconds, &QSpinBox::valueChanged, this, updateDurationUnit);
    updateDurationUnit(previewSeconds->value());
    showDesktopDuringPreview = new QCheckBox(tr("Hide all windows during preview"), previewGroup);
    showDesktopDuringPreview->setObjectName("showDesktopDuringPreview");
    showDesktopDuringPreview->setToolTip(tr("Use Plasma’s Show Desktop mode. Bring windows back to end the preview early."));
    preview->addRow(tr("Duration:"), previewSeconds);
    preview->addRow(showDesktopDuringPreview);
    preview->addRow(hint(tr("If you hide your windows, bring them back to end the preview early."), previewGroup));

    auto *behavior = new QGroupBox(tr("Application"), body);
    auto *toggles = new QVBoxLayout(behavior);
    options->addWidget(behavior);
    closeAfterApply = new QCheckBox(tr("Close after applying wallpaper"), behavior);
    closeAfterApply->setObjectName(QStringLiteral("closeAfterApply"));
    closeAfterApply->setChecked(preferences.closeAfterApply);
    toggles->addWidget(closeAfterApply);
    onlineWallpapers = new QCheckBox(tr("Enable online wallpaper browsing"), behavior);
    onlineWallpapers->setObjectName("onlineWallpapers");
    onlineWallpapers->setChecked(preferences.onlineWallpapers);
    toggles->addWidget(onlineWallpapers);
    toggles->addWidget(hint(tr("Browse wallpapers from the Open menu."), behavior));

    scroll->setWidget(body);
    body->setAutoFillBackground(false);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel
                                        | QDialogButtonBox::RestoreDefaults, panel);
    connect(buttons, &QDialogButtonBox::accepted, this, &SettingsDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &SettingsDialog::reject);
    connect(buttons->button(QDialogButtonBox::RestoreDefaults), &QPushButton::clicked,
            this, &SettingsDialog::resetDefaults);
    layout->addWidget(buttons);

    inputDirectory->setText(preferences.inputDirectory);
    exportDirectory->setText(preferences.exportDirectory);
    libraryDirectory->setText(preferences.libraryDirectory.isEmpty() ? OutputService::defaultManagedRoot() : preferences.libraryDirectory);
    originalsDirectory->setText(preferences.originalsDirectory);
    previewSeconds->setValue(preferences.previewSeconds);
    showDesktopDuringPreview->setChecked(preferences.showDesktopDuringPreview);
    fileNameTemplate->setText(preferences.fileNameTemplate);
    const int policyIndex = collisionPolicy->findData(
            OutputService::collisionPolicyName(preferences.collisionPolicy));
    collisionPolicy->setCurrentIndex(qMax(0, policyIndex));
    const int formatIndex = outputFormat->findData(
            OutputService::outputFormatName(preferences.outputFormat));
    outputFormat->setCurrentIndex(qMax(0, formatIndex));
    jpegQuality->setValue(preferences.jpegQuality);
    const auto updateFormat = [this, formatHint] {
        formatHint->setVisible(outputFormat->currentData() == QStringLiteral("automatic"));
        jpegQuality->setEnabled(outputFormat->currentData().toString() != QStringLiteral("png"));
    };
    connect(outputFormat, &QComboBox::currentIndexChanged, this, updateFormat);
    updateFormat();
}

void SettingsDialog::resizeEvent(QResizeEvent *event) {
    QDialog::resizeEvent(event);
    sections->setDirection(width() >= 860 ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom);
    // Keep the dialog buttons close to the form even on a maximized window.
    scroll->parentWidget()->setMaximumHeight(scroll->widget()->sizeHint().height() + 80);
}

UserPreferences SettingsDialog::preferences() const {
    UserPreferences result = initialPreferences;
    result.closeAfterApply = closeAfterApply->isChecked();
    result.onlineWallpapers = onlineWallpapers->isChecked();
    result.inputDirectory = inputDirectory->text().trimmed();
    result.exportDirectory = exportDirectory->text().trimmed();
    result.libraryDirectory = QDir::cleanPath(libraryDirectory->text().trimmed());
    result.originalsDirectory = originalsDirectory->text().trimmed();
    if (!result.originalsDirectory.isEmpty()) result.originalsDirectory = QDir::cleanPath(result.originalsDirectory);
    result.previewSeconds = previewSeconds->value();
    result.showDesktopDuringPreview = showDesktopDuringPreview->isChecked();
    result.fileNameTemplate = fileNameTemplate->text();
    OutputService::parseCollisionPolicy(collisionPolicy->currentData().toString(),
                                        &result.collisionPolicy);
    OutputService::parseOutputFormat(outputFormat->currentData().toString(),
                                     &result.outputFormat);
    result.jpegQuality = jpegQuality->value();
    return result;
}

void SettingsDialog::accept() {
    const UserPreferences values = preferences();
    if (values.inputDirectory.isEmpty() || values.exportDirectory.isEmpty()) {
        QMessageBox::warning(this, tr("Invalid settings"),
                             tr("Input and export folders cannot be empty."));
        return;
    }
    const OperationResult validation = OutputService::validateFileNameTemplate(
            values.fileNameTemplate);
    if (!validation.success) {
        QMessageBox::warning(this, tr("Invalid filename template"), validation.message);
        return;
    }
    if (libraryDirectory->text().trimmed().isEmpty() || !QFileInfo(values.libraryDirectory).isAbsolute()
        || !QDir().mkpath(values.libraryDirectory)) {
        QMessageBox::warning(this, tr("Invalid library folder"), tr("Choose an absolute library folder that can be created."));
        return;
    }
    QTemporaryFile probe(QDir(values.libraryDirectory).filePath(".write-test-XXXXXX"));
    if (!probe.open()) {
        QMessageBox::warning(this, tr("Invalid library folder"), tr("The library folder is not writable."));
        return;
    }
    if (!values.originalsDirectory.isEmpty()) {
        const auto ready = OutputService::ensureOriginalsFolder(values.originalsDirectory);
        QTemporaryFile writeTest(QDir(values.originalsDirectory).filePath(".write-test-XXXXXX"));
        if (!ready.success || !writeTest.open()) {
            QMessageBox::warning(this, tr("Invalid originals folder"),
                ready.success ? tr("The originals folder is not writable.") : ready.message);
            return;
        }
    }
    QDialog::accept();
}

void SettingsDialog::resetDefaults() {
    initialPreferences = UserPreferences{};
    closeAfterApply->setChecked(true);
    onlineWallpapers->setChecked(false);
    inputDirectory->setText(picturesDirectory());
    exportDirectory->setText(picturesDirectory());
    libraryDirectory->setText(QDir(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)).filePath("plasmaspan/sets"));
    originalsDirectory->clear();
    previewSeconds->setValue(15);
    showDesktopDuringPreview->setChecked(false);
    fileNameTemplate->setText(QStringLiteral("{source}-{number}"));
    collisionPolicy->setCurrentIndex(collisionPolicy->findData(QStringLiteral("ask")));
    outputFormat->setCurrentIndex(outputFormat->findData(QStringLiteral("automatic")));
    jpegQuality->setValue(90);
}
