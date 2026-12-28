#pragma once

#include "SavedConnections.h"

#include <QObject>
#include <QSet>
#include <QStringList>

namespace SessionGroupPaths {

inline bool valid(const QString &path)
{
    if (path.isEmpty() || path.size() > 256)
        return false;
    for (const auto &part : path.split(QLatin1Char('/'))) {
        if (part.isEmpty() || part != part.trimmed() || part == QStringLiteral(".") || part == QStringLiteral(".."))
            return false;
        for (auto ch : part)
            if (ch.category() == QChar::Other_Control || ch.unicode() == 0x2028 || ch.unicode() == 0x2029)
                return false;
    }
    return true;
}

// Old flat group strings are retained. If a legacy name isn't a valid
// hierarchical path, display it as one top-level group until renamed.
inline QString parent(const QString &path)
{
    return valid(path) && path.contains(QLatin1Char('/'))
        ? path.left(path.lastIndexOf(QLatin1Char('/'))) : QString();
}

inline QString leaf(const QString &path)
{
    const auto ancestor = parent(path);
    return ancestor.isEmpty() ? path : path.mid(ancestor.size() + 1);
}

inline bool inSubtree(const QString &path, const QString &root)
{
    if (root.isEmpty()) return false;
    return path == root || (valid(root) && valid(path) && path.startsWith(root + QLatin1Char('/')));
}

inline QString joined(const QString &parentPath, const QString &name)
{
    return parentPath.isEmpty() ? name : parentPath + QLatin1Char('/') + name;
}

inline QStringList all(const QStringList &explicitGroups, const QList<SavedConnection> &connections)
{
    QSet<QString> paths;
    const auto include = [&](QString path) {
        while (!path.isEmpty() && !paths.contains(path)) {
            paths.insert(path);
            path = parent(path);
        }
    };
    for (const auto &path : explicitGroups) include(path);
    for (const auto &entry : connections) include(entry.group);
    QStringList result = paths.values();
    result.sort();
    return result;
}

inline QString rename(QStringList &groups, QList<SavedConnection> &connections,
                      const QString &source, const QString &destination)
{
    const auto before = all(groups, connections);
    if (source.isEmpty() || !before.contains(source))
        return QObject::tr("The group no longer exists.");
    if (!valid(destination))
        return QObject::tr("Invalid group name or parent.");
    if (source == destination)
        return {};
    if (inSubtree(destination, source))
        return QObject::tr("A group cannot be moved inside itself.");
    if (before.contains(destination))
        return QObject::tr("A group with this name already exists at the destination.");
    const auto targetParent = parent(destination);
    if (!targetParent.isEmpty() && !before.contains(targetParent))
        return QObject::tr("The destination parent group no longer exists.");

    const auto renamed = [&](const QString &path) {
        return inSubtree(path, source) ? destination + path.mid(source.size()) : path;
    };
    QStringList nextGroups;
    for (const auto &path : before) {
        const auto next = renamed(path);
        if (inSubtree(path, source) && !valid(next))
            return QObject::tr("One of the resulting subgroup paths is invalid or too long.");
        if (nextGroups.contains(next))
            return QObject::tr("The move would merge existing groups.");
        nextGroups.append(next);
    }
    auto nextConnections = connections;
    for (auto &entry : nextConnections)
        entry.group = renamed(entry.group);

    groups = nextGroups;
    connections = nextConnections;
    return {};
}

inline bool empty(const QString &path, const QStringList &groups, const QList<SavedConnection> &connections)
{
    if (path.isEmpty()) return false;
    for (const auto &other : groups)
        if (other != path && inSubtree(other, path)) return false;
    for (const auto &entry : connections)
        if (inSubtree(entry.group, path)) return false;
    return true;
}

} // namespace SessionGroupPaths
