#ifndef WALLPAPER_SPLITTER_ONLINEDIALOG_H
#define WALLPAPER_SPLITTER_ONLINEDIALOG_H

#include "onlineprovider.h"
#include <QDialog>
#include <QSet>
#include <functional>

class QComboBox;
class QLabel;
class QLineEdit;
class OnlineGallery;
class QNetworkAccessManager;
class QNetworkReply;
class QPushButton;
class QStackedWidget;
class QTimer;
class QMenu;

class OnlineDialog : public QDialog {
public:
    explicit OnlineDialog(QWidget *parent = nullptr, QNetworkAccessManager *manager = nullptr,
                          PlasmaApplicator *applicator = nullptr);
    ~OnlineDialog() override;
    QString downloadedPath() const { return path; }
    const QImage &downloadedImage() const { return downloaded; }
private:
    QString root;
    QString originalsFolder;
    QString path;
    QImage downloaded;
    QImage pasted;
    QString pastedPath;
    QPushButton *paste;
    QNetworkAccessManager *network;
    PlasmaApplicator *previewApplicator;
    QByteArray previewBytes;
    QSet<QNetworkReply *> pending;
    QLineEdit *query;
    QComboBox *service;
    QStackedWidget *providers;
    OnlineProvider *provider{};
    QPushButton *presets;
    QPushButton *reset;
    QTimer *refresh;
    QVariantMap savedFilters;
    QComboBox *saveLayout;
    QComboBox *collection;
    OnlineGallery *gallery;
    QLabel *status;
    QLabel *pageLabel;
    QPushButton *previous;
    QPushButton *next;
    QPushButton *search;
    QPushButton *source;
    QPushButton *preview;
    QPushButton *edit;
    QPushButton *save;
    QPushButton *newCollection;
    QList<OnlineWallpaper> items;
    int page{1};
    int lastPage{1};
    QString searchText;
    bool downloading{false};
    void addProvider(OnlineProvider *entry);
    void selectProvider(int index);
    void applyFilters();
    void populatePresets(QMenu *menu);
    void savePreset();
    void startSearch();
    void request(QNetworkRequest request, int limit, std::function<void(QByteArray, QString)> done);
    void cancelRequests();
    void clearResults(int number);
    void browse(int number);
    void showResults(const QByteArray &bytes);
    enum class Action { Preview, Edit, Save };
    void importSelected(Action action);
    void useDownload(Action action, const OnlineWallpaper &item, const QByteArray &bytes);
    void previewImage(const QImage &image);
    void finishImport(bool openEditor, const QString &original, const QImage &image, const QString &name);
    void pasteImage();
    bool eventFilter(QObject *object, QEvent *event) override;
    void updateActions();
};

#endif
