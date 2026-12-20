#ifndef WALLPAPER_SPLITTER_ONLINEDIALOG_H
#define WALLPAPER_SPLITTER_ONLINEDIALOG_H

#include "wallhaven.h"
#include <QDialog>
#include <QSet>
#include <functional>

class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QNetworkAccessManager;
class QNetworkReply;
class QPushButton;

class OnlineDialog : public QDialog {
public:
    explicit OnlineDialog(QWidget *parent = nullptr, QNetworkAccessManager *manager = nullptr);
    ~OnlineDialog() override;
    QString downloadedPath() const { return path; }
    const QImage &downloadedImage() const { return downloaded; }
private:
    QString root;
    QString path;
    QImage downloaded;
    QNetworkAccessManager *network;
    QSet<QNetworkReply *> pending;
    QLineEdit *query;
    QComboBox *ratio;
    QComboBox *collection;
    QListWidget *gallery;
    QLabel *status;
    QLabel *pageLabel;
    QPushButton *previous;
    QPushButton *next;
    QPushButton *search;
    QPushButton *source;
    QPushButton *edit;
    QPushButton *save;
    QPushButton *newCollection;
    QList<OnlineWallpaper> items;
    int page{1};
    int lastPage{1};
    QString searchText;
    QString searchRatio;
    bool downloading{false};
    void request(const QUrl &url, int limit, std::function<void(QByteArray, QString)> done);
    void cancelRequests();
    void browse(int number);
    void download(bool openEditor);
    void updateActions();
};

#endif
