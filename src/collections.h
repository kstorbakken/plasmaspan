#ifndef WALLPAPER_SPLITTER_COLLECTIONS_H
#define WALLPAPER_SPLITTER_COLLECTIONS_H

#include "outputservice.h"
#include <QMap>
#include <functional>

class Collections {
public:
    using Groups = QMap<QString, QStringList>;
    explicit Collections(const QString &libraryRoot = {});
    OperationResult load(Groups *groups) const;
    OperationResult create(const QString &name, const QStringList &ids = {}) const;
    OperationResult rename(const QString &name, const QString &newName) const;
    OperationResult remove(const QString &name) const;
    OperationResult addSets(const QString &name, const QStringList &ids) const;
    OperationResult removeSets(const QString &name, const QStringList &ids) const;
    OperationResult forgetDeletedSets(const QStringList &ids) const;
private:
    QString root;
    OperationResult edit(const std::function<OperationResult(Groups &)> &change) const;
};

#endif
