#include "settingsdialog.h"

#include <QDir>
#include <QFileInfo>
#include <QTemporaryFile>
#include <QComboBox>
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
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

QString picturesDirectory() {
    const QString location = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    return location.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::HomeLocation)
                              : location;
}
}

SettingsDialog::SettingsDialog(const UserPreferences &preferences, QWidget *parent)
        : QDialog(parent), initialPreferences(preferences) {
    setWindowTitle(tr("Settings"));
    resize(650, 430);
    setMinimumSize(560, 360);
    auto *layout = new QVBoxLayout(this);
    auto *form = new QFormLayout();
    form->addRow(tr("Input folder:"), directoryRow(&inputDirectory, this));
    form->addRow(tr("Export folder:"), directoryRow(&exportDirectory, this));
    form->addRow(tr("Library folder:"), directoryRow(&libraryDirectory, this));
    libraryDirectory->setObjectName(QStringLiteral("libraryDirectory"));
    libraryDirectory->setToolTip(tr("Switches libraries. Existing sets stay in their current folder; select it again to access them."));
    auto *originalsField = directoryRow(&originalsDirectory, this);
    form->addRow(tr("Downloads and pasted images:"), originalsField);
    originalsDirectory->setObjectName("originalsDirectory");
    originalsDirectory->setClearButtonEnabled(true);
    originalsDirectory->setToolTip(tr("Leave blank to use the library’s originals folder. Existing files stay where they are."));
    form->labelForField(originalsField)->setToolTip(originalsDirectory->toolTip());
    connect(libraryDirectory, &QLineEdit::textChanged, this, [this](const QString &folder) {
        originalsDirectory->setPlaceholderText(QDir(folder.trimmed()).filePath("originals"));
    });
    previewSeconds = new QSpinBox(this);
    previewSeconds->setObjectName(QStringLiteral("previewSeconds"));
    previewSeconds->setRange(1, 300);
    const auto updateDurationUnit = [this](int seconds) {
        previewSeconds->setSuffix(seconds == 1 ? tr(" second") : tr(" seconds"));
    };
    connect(previewSeconds, &QSpinBox::valueChanged, this, updateDurationUnit);
    updateDurationUnit(previewSeconds->value());
    showDesktopDuringPreview = new QCheckBox(tr("Hide all windows during preview"), this);
    showDesktopDuringPreview->setObjectName("showDesktopDuringPreview");
    showDesktopDuringPreview->setToolTip(tr("Use Plasma’s Show Desktop mode. Bring windows back to end the preview early."));
    auto *previewRow = new QHBoxLayout;
    previewRow->addWidget(previewSeconds);
    previewRow->addWidget(showDesktopDuringPreview);
    previewRow->addStretch();
    form->addRow(tr("Preview duration:"), previewRow);
    fileNameTemplate = new QLineEdit(this);
    fileNameTemplate->setToolTip(tr("Fields: {source}, {screen}, {number}, {revision}, {digest}"));
    form->addRow(tr("Filename template:"), fileNameTemplate);
    outputFormat = new QComboBox(this);
    outputFormat->addItem(tr("Automatic (preserve PNG, JPEG for opaque photos)"),
                          QStringLiteral("automatic"));
    outputFormat->addItem(tr("JPEG"), QStringLiteral("jpeg"));
    outputFormat->addItem(tr("PNG (lossless)"), QStringLiteral("png"));
    form->addRow(tr("Image format:"), outputFormat);
    jpegQuality = new QSpinBox(this);
    jpegQuality->setRange(1, 100);
    jpegQuality->setSuffix(tr("%"));
    form->addRow(tr("JPEG quality:"), jpegQuality);
    collisionPolicy = new QComboBox(this);
    collisionPolicy->addItem(tr("Ask each time"), QStringLiteral("ask"));
    collisionPolicy->addItem(tr("Create a new revision"), QStringLiteral("revision"));
    collisionPolicy->addItem(tr("Replace existing files"), QStringLiteral("replace"));
    form->addRow(tr("When files exist:"), collisionPolicy);
    layout->addLayout(form);
    auto *help = new QLabel(tr("Automatic keeps PNG sources lossless and uses compact, high-quality "
                               "JPEG for opaque photographic sources. In Automatic mode, crops with "
                               "transparency use PNG. Revisions use a set-wide -rN suffix unless {revision} appears "
                               "in the template."), this);
    help->setWordWrap(true);
    layout->addWidget(help);
    closeAfterApply = new QCheckBox(tr("Close the app after successfully applying a wallpaper set"), this);
    closeAfterApply->setObjectName(QStringLiteral("closeAfterApply"));
    closeAfterApply->setChecked(preferences.closeAfterApply);
    layout->addWidget(closeAfterApply);
    onlineWallpapers = new QCheckBox(tr("Enable online wallpaper browsing"), this);
    onlineWallpapers->setObjectName("onlineWallpapers");
    onlineWallpapers->setChecked(preferences.onlineWallpapers);
    layout->addWidget(onlineWallpapers);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel
                                        | QDialogButtonBox::RestoreDefaults, this);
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
    connect(outputFormat, &QComboBox::currentIndexChanged, this, [this] {
        jpegQuality->setEnabled(outputFormat->currentData().toString() != QStringLiteral("png"));
    });
    jpegQuality->setEnabled(preferences.outputFormat != OutputFormat::Png);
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
    libraryDirectory->setText(QDir(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)).filePath("wallpaper-splitter/sets"));
    originalsDirectory->clear();
    previewSeconds->setValue(15);
    showDesktopDuringPreview->setChecked(false);
    fileNameTemplate->setText(QStringLiteral("{source}-{number}"));
    collisionPolicy->setCurrentIndex(collisionPolicy->findData(QStringLiteral("ask")));
    outputFormat->setCurrentIndex(outputFormat->findData(QStringLiteral("automatic")));
    jpegQuality->setValue(90);
}
