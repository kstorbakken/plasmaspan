#ifndef PLASMASPAN_MAINWINDOW_H
#define PLASMASPAN_MAINWINDOW_H

#include <QDialog>
#include <QFileInfo>
#include <QGraphicsItemGroup>
#include <memory>

#include "appsettings.h"
#include "outputservice.h"
#include "screensitem.h"

class ResizableImageItem;
class QPushButton;
class QAction;
struct WallpaperSet;

QT_BEGIN_NAMESPACE
namespace Ui { class MainWindow; }
QT_END_NAMESPACE

class MainWindow : public QDialog {
Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;
    static QStringList splitImage(const QImage &image, const QString &path,
                                  QPoint topLeft = {0, 0}, QPoint bottomRight = {0, 0},
                                  const QString &outputBaseName = "wallpaper");
    static QStringList splitImage(const QImage &image, const QList<QRect> &screens,
                                  const QString &path,
                                  const QString &outputBaseName = "wallpaper");
    void addImage(QImage &image);
    void addImage(const QUrl &url);

private:
    Ui::MainWindow *ui;
    ScreensItem *screenGroup{};
    ResizableImageItem *imageItem{};
    QFileInfo imageFile;
    QSize originalImageSize;
    QImage pendingClipboard;
    UserPreferences preferences;
    QPushButton *previewButton{};
    QAction *browseOnline{};
    QPushButton *saveUpdateButton{};
    std::unique_ptr<WallpaperSet> replacementSet;
    enum class LayoutMode { Original, Stretch, Panorama };
    LayoutMode layoutMode{LayoutMode::Original};
    void toggleLayoutMode(LayoutMode mode);

    void scaleView();
    void openImage(const QUrl &url, const WallpaperSet *set);
    void displayImage(const QImage &image);
    QList<ScreenCrop> currentScreenCrops() const;
    QString sourceName() const;
    OperationResult saveClipboardOriginal();
    OperationResult saveCurrentSet(const QString &root = {});
    void refreshMonitors();
    void showOperationError(const OperationResult &result);

private slots:
    void selectImage();
    void splitFolder();
    void previewWallpaper();
    void applyDesktopWallpaper();
    void applyLockScreenWallpaper();
    void saveToLibrary();
    void replaceLibrarySet();
    void exportWallpapers();
    void showSettings();

protected:
    void resizeEvent(QResizeEvent *event) override;
};

#endif
