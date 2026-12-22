#include "collections.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QRegularExpression>
#include <QSaveFile>

namespace {
OperationResult error(const QString &message) {
    return OperationResult::failure(OperationError::FileSystem, message);
}

bool validName(const QString &name) {
    return !name.isEmpty() && name.size() <= 100 && name == name.trimmed() && !name.contains('\n');
}

bool validId(const QString &id) {
    static const QRegularExpression pattern(QStringLiteral("\\Aset-[a-f0-9]{32}\\z"));
    return pattern.match(id).hasMatch();
}

OperationResult missing() {
    return error(QObject::tr("This collection no longer exists. Reopen the library and try again."));
}

OperationResult insertGroup(Collections::Groups &groups, const QString &name, const QStringList &ids) {
    if (!validName(name)) return error(QObject::tr("Enter a collection name of 1 to 100 characters."));
    if (QStringList(groups.keys()).contains(name, Qt::CaseInsensitive))
        return error(QObject::tr("A collection with that name already exists."));
    groups.insert(name, ids);
    return OperationResult::ok();
}
}

Collections::Collections(const QString &libraryRoot)
    : root(libraryRoot.isEmpty() ? OutputService::defaultManagedRoot() : libraryRoot) {}

OperationResult Collections::load(Groups *groups) const {
    groups->clear();
    QFile file(QDir(root).filePath("collections.json"));
    const QFileInfo info(file);
    if (!info.exists() && !info.isSymLink()) return OperationResult::ok();
    if (info.isSymLink() || !info.isFile() || !file.open(QIODevice::ReadOnly))
        return error(QObject::tr("Cannot read collections from %1.").arg(file.fileName()));
    const auto data = QJsonDocument::fromJson(file.readAll()).object();
    const auto invalid = error(QObject::tr("Invalid or unsupported collection file: %1").arg(file.fileName()));
    if (data.value("version").toInt() != 1 || !data.value("collections").isObject()) return invalid;
    const auto entries = data.value("collections").toObject();
    Groups loaded;
    for (auto it = entries.begin(); it != entries.end(); ++it) {
        if (!it.value().isArray()) return invalid;
        QStringList ids;
        for (const auto &id : it.value().toArray()) {
            if (!validId(id.toString())) return invalid;
            ids.append(id.toString());
        }
        ids.removeDuplicates();
        if (!insertGroup(loaded, it.key(), ids).success) return invalid;
    }
    *groups = loaded;
    return OperationResult::ok();
}

OperationResult Collections::edit(const std::function<OperationResult(Groups &)> &change) const {
    if (!QDir().mkpath(root)) return error(QObject::tr("Cannot create the library folder."));
    QLockFile lock(QDir(root).filePath(".operation.lock"));
    lock.setStaleLockTime(0);
    if (!lock.tryLock()) return error(QObject::tr("The library is busy. Try again shortly."));
    Groups groups;
    auto result = load(&groups);
    if (!result.success) return result;
    const auto previous = groups;
    result = change(groups);
    if (!result.success || previous == groups) return result;
    QJsonObject entries;
    for (auto it = groups.cbegin(); it != groups.cend(); ++it) {
        for (const auto &id : it.value()) {
            if (!validId(id)) return error(QObject::tr("Invalid wallpaper set ID."));
        }
        entries.insert(it.key(), QJsonArray::fromStringList(it.value()));
    }
    QSaveFile file(QDir(root).filePath("collections.json"));
    const auto bytes = QJsonDocument(QJsonObject{{"version", 1}, {"collections", entries}}).toJson();
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit())
        return error(QObject::tr("Could not save collections: %1").arg(file.errorString()));
    return OperationResult::ok();
}

OperationResult Collections::create(const QString &name, const QStringList &ids) const {
    return edit([&](Groups &groups) {
        auto members = ids;
        members.removeDuplicates();
        return insertGroup(groups, name.trimmed(), members);
    });
}

OperationResult Collections::rename(const QString &name, const QString &newName) const {
    return edit([&](Groups &groups) {
        if (!groups.contains(name)) return missing();
        return insertGroup(groups, newName.trimmed(), groups.take(name));
    });
}

OperationResult Collections::remove(const QString &name) const {
    return edit([&](Groups &groups) {
        return groups.remove(name) ? OperationResult::ok() : missing();
    });
}

OperationResult Collections::addSets(const QString &name, const QStringList &ids) const {
    return edit([&](Groups &groups) {
        if (!groups.contains(name)) return missing();
        groups[name].append(ids);
        groups[name].removeDuplicates();
        return OperationResult::ok();
    });
}

OperationResult Collections::removeSets(const QString &name, const QStringList &ids) const {
    return edit([&](Groups &groups) {
        if (!groups.contains(name)) return missing();
        for (const auto &id : ids) groups[name].removeAll(id);
        return OperationResult::ok();
    });
}

OperationResult Collections::forgetDeletedSets(const QStringList &ids) const {
    if (ids.isEmpty()) return OperationResult::ok();
    return edit([&](Groups &groups) {
        for (auto &members : groups)
            for (const auto &id : ids) members.removeAll(id);
        return OperationResult::ok();
    });
}
