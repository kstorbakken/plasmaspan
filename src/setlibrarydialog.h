#ifndef PLASMASPAN_SETLIBRARYDIALOG_H
#define PLASMASPAN_SETLIBRARYDIALOG_H
#include <QDialog>
#include <QSet>
#include "setlibrary.h"
#include "collections.h"
class QComboBox;
class QAction;
class WallpaperSetList;
class LibraryPreview;
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QCheckBox;

class SetLibraryDialog : public QDialog {
public:
    explicit SetLibraryDialog(QWidget *parent = nullptr, const QString &root = {});
    QString sourceToRecrop() const { return recropSource; }
    const WallpaperSet &setToRecrop() const { return recropSet; }
private:
    SetLibrary library;
    Collections collections;
    Collections::Groups groups;
    QComboBox *collectionFilter;
    QPushButton *addToCollection;
    QPushButton *removeFromCollection;
    QAction *renameCollection;
    QAction *deleteCollection;
    void editCollection(bool rename, const QStringList &ids = {});
    void refreshCollections(const QString &name);
    QList<WallpaperSet> entries;
    QSet<QString> layoutMismatches;
    QString recropSource;
    WallpaperSet recropSet;
    WallpaperSetList *list;
    LibraryPreview *preview;
    QLabel *setName;
    QLabel *status;
    QLabel *layoutNotice;
    QPushButton *recropButton;
    QPushButton *recropOutdatedButton;
    QPushButton *batchActionsButton;
    QAction *recropCheckedAction;
    QPlainTextEdit *details;
    QCheckBox *selectAllCheckBox;
    QPushButton *applyButton;
    QPushButton *lockScreenButton;
    QPushButton *exportButton;
    QPushButton *renameButton;
    QPushButton *deleteButton;
    void refresh(const QString &selectedId = {}, const QString &collection = {});
    void select();
    void updateBulkControls();
    void applyLockScreen();
    void openSourceForRecrop();
    void recropSets(RecropMode mode);
    QSet<QString> outdatedIds(const QStringList &checked) const;
    QStringList checkedIds() const;
    QStringList actionIds() const;
    const WallpaperSet *actionSet(const QStringList &ids) const;
    void report(const OperationResult &result);
};
#endif
