#ifndef PLASMASPAN_SETTINGSDIALOG_H
#define PLASMASPAN_SETTINGSDIALOG_H

#include <QDialog>

#include "appsettings.h"

class QBoxLayout;
class QComboBox;
class QCheckBox;
class QLineEdit;
class QScrollArea;
class QSpinBox;

class SettingsDialog final : public QDialog {
    Q_OBJECT

public:
    explicit SettingsDialog(const UserPreferences &preferences, QWidget *parent = nullptr);
    UserPreferences preferences() const;

private slots:
    void accept() override;
    void resetDefaults();

private:
    void resizeEvent(QResizeEvent *event) override;
    QScrollArea *scroll;
    QBoxLayout *sections;
    UserPreferences initialPreferences;
    QCheckBox *closeAfterApply{};
    QCheckBox *onlineWallpapers{};
    QLineEdit *inputDirectory{};
    QLineEdit *exportDirectory{};
    QLineEdit *libraryDirectory{};
    QLineEdit *originalsDirectory{};
    QSpinBox *previewSeconds{};
    QCheckBox *showDesktopDuringPreview{};
    QLineEdit *fileNameTemplate{};
    QComboBox *collisionPolicy{};
    QComboBox *outputFormat{};
    QSpinBox *jpegQuality{};
};

#endif
