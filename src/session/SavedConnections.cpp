#include "SavedConnections.h"
#include "SessionGroupPaths.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QUuid>
#include <utility>

namespace {
constexpr qint64 maxFileSize = 1024 * 1024;
constexpr int maxConnections = 1000;
constexpr int maxGroups = 4096;
constexpr int maxOptions = 32;

bool fail(QString *error, const QString &message)
{
    if (error)
        *error = message;
    return false;
}

bool plainText(const QString &value, int maxLength)
{
    if (value.size() > maxLength)
        return false;
    for (const QChar ch : value) {
        if (ch.category() == QChar::Other_Control)
            return false;
    }
    return true;
}

bool validKey(const QString &key)
{
    static const QRegularExpression pattern(QStringLiteral("^[a-z][a-z0-9._-]{0,63}$"));
    return pattern.match(key).hasMatch();
}

bool validUuid(const QString &id)
{
    const QUuid uuid(id);
    return !uuid.isNull() && id == uuid.toString(QUuid::WithoutBraces);
}
}

SavedConnections::SavedConnections(QString path) : path_(std::move(path)) {}

bool SavedConnections::read(QByteArray &bytes, bool &missing, QString *error) const
{
    bytes.clear();
    const QFileInfo info(path_);
    if (info.isSymLink() || (info.exists() && !info.isFile()))
        return fail(error, QStringLiteral("Connections path is not a regular file."));
    missing = !info.exists();
    if (missing)
        return true;
    QFile file(path_);
    if (!file.open(QIODevice::ReadOnly))
        return fail(error, QStringLiteral("Cannot read saved connections: %1").arg(file.errorString()));
    if (file.size() > maxFileSize)
        return fail(error, QStringLiteral("Saved connections file is too large."));
    bytes = file.read(maxFileSize + 1);
    if (file.error() != QFileDevice::NoError || bytes.size() > maxFileSize)
        return fail(error, QStringLiteral("Could not read the complete saved connections file."));
    return true;
}

QString SavedConnections::validate(const QList<SavedConnection> &connections)
{
    if (connections.size() > maxConnections)
        return QStringLiteral("Too many saved connections.");
    QSet<QString> ids;
    for (const auto &connection : connections) {
        if (!validUuid(connection.id) || ids.contains(connection.id)
            || connection.name.trimmed().isEmpty() || !plainText(connection.name, 256)
            || !plainText(connection.group, 256) || !validKey(connection.providerId)
            || connection.options.size() > maxOptions)
            return QStringLiteral("Invalid or duplicate saved connection record.");
        ids.insert(connection.id);
        for (auto it = connection.options.cbegin(); it != connection.options.cend(); ++it) {
            if (!validKey(it.key()) || !plainText(it.value(), 4096))
                return QStringLiteral("Invalid saved connection option.");
        }
    }
    return {};
}

bool SavedConnections::load(QList<SavedConnection> &connections, QString *error)
{
    if (error) error->clear();
    loaded_ = false;
    groups_.clear();
    QByteArray bytes;
    bool missing = false;
    if (!read(bytes, missing, error))
        return false;
    QList<SavedConnection> result;
    QStringList groups;
    if (!missing) {
        QJsonParseError parse;
        const auto document = QJsonDocument::fromJson(bytes, &parse);
        if (parse.error != QJsonParseError::NoError || !document.isObject())
            return fail(error, QStringLiteral("Invalid saved connections JSON."));
        const auto root = document.object();
        if (root.value(QStringLiteral("version")).toDouble(-1) != 1.0
            || !root.value(QStringLiteral("connections")).isArray())
            return fail(error, QStringLiteral("Unsupported saved connections format."));
        // Groups are an optional backward-compatible extension to v1.
        // Old files need no migration and derive their groups from records.
        if (root.contains(QStringLiteral("groups"))) {
            const auto groupValue = root.value(QStringLiteral("groups"));
            if (!groupValue.isArray() || groupValue.toArray().size() > maxGroups)
                return fail(error, QStringLiteral("Invalid saved groups."));
            for (const auto &value : groupValue.toArray()) {
                const auto group = value.toString();
                if (!value.isString() || group.isEmpty() || !plainText(group, 256)
                    || groups.contains(group))
                    return fail(error, QStringLiteral("Invalid or duplicate saved group."));
                groups.append(group);
            }
        }
        const auto records = root.value(QStringLiteral("connections")).toArray();
        if (records.size() > maxConnections)
            return fail(error, QStringLiteral("Too many saved connections."));
        for (const auto &value : records) {
            if (!value.isObject())
                return fail(error, QStringLiteral("Invalid saved connection record."));
            const auto object = value.toObject();
            for (const QString &key : {QStringLiteral("id"), QStringLiteral("name"),
                                       QStringLiteral("group"), QStringLiteral("provider")}) {
                if (!object.value(key).isString())
                    return fail(error, QStringLiteral("Invalid saved connection field."));
            }
            const auto optionValue = object.value(QStringLiteral("options"));
            if (!optionValue.isObject())
                return fail(error, QStringLiteral("Invalid saved connection options."));
            SavedConnection connection{object.value(QStringLiteral("id")).toString(),
                object.value(QStringLiteral("name")).toString(),
                object.value(QStringLiteral("group")).toString(),
                object.value(QStringLiteral("provider")).toString(), {}};
            const auto options = optionValue.toObject();
            for (auto it = options.constBegin(); it != options.constEnd(); ++it) {
                if (!it.value().isString())
                    return fail(error, QStringLiteral("Invalid saved connection option type."));
                connection.options.insert(it.key(), it.value().toString());
            }
            result.append(connection);
        }
        const QString invalid = validate(result);
        if (!invalid.isEmpty())
            return fail(error, invalid);
    }
    connections = result;
    groups_ = SessionGroupPaths::all(groups, result);
    loadedBytes_ = bytes;
    loadedMissing_ = missing;
    loaded_ = true;
    return true;
}

bool SavedConnections::changedOnDisk(bool &changed, QString *error) const
{
    if (error)
        error->clear();
    changed = false;
    if (!loaded_)
        return fail(error, QStringLiteral("Reload saved connections before checking for changes."));
    QByteArray current;
    bool missing = false;
    if (!read(current, missing, error))
        return false;
    changed = missing != loadedMissing_ || current != loadedBytes_;
    return true;
}

bool SavedConnections::save(const QList<SavedConnection> &connections, QString *error)
{
    return save(connections, groups_, error);
}

bool SavedConnections::save(const QList<SavedConnection> &connections, const QStringList &groups, QString *error)
{
    if (error) error->clear();
    if (!loaded_)
        return fail(error, QStringLiteral("Reload saved connections before writing."));
    const QString invalid = validate(connections);
    if (!invalid.isEmpty())
        return fail(error, invalid);
    const auto allGroups = SessionGroupPaths::all(groups, connections);
    if (allGroups.size() > maxGroups)
        return fail(error, QStringLiteral("Too many saved groups."));
    QJsonArray savedGroups;
    for (const auto &group : allGroups) {
        if (!plainText(group, 256))
            return fail(error, QStringLiteral("Invalid saved group."));
        savedGroups.append(group);
    }
    QJsonArray records;
    for (const auto &connection : connections) {
        QJsonObject options;
        for (auto it = connection.options.cbegin(); it != connection.options.cend(); ++it)
            options.insert(it.key(), it.value());
        records.append(QJsonObject{{QStringLiteral("id"), connection.id},
            {QStringLiteral("name"), connection.name}, {QStringLiteral("group"), connection.group},
            {QStringLiteral("provider"), connection.providerId}, {QStringLiteral("options"), options}});
    }
    const QByteArray output = QJsonDocument(QJsonObject{{QStringLiteral("version"), 1},
        {QStringLiteral("connections"), records}, {QStringLiteral("groups"), savedGroups}}).toJson(QJsonDocument::Indented);
    if (output.size() > maxFileSize)
        return fail(error, QStringLiteral("Saved connections file would be too large."));
    if (!QDir().mkpath(QFileInfo(path_).absolutePath()))
        return fail(error, QStringLiteral("Cannot create the connections directory."));
    QLockFile lock(path_ + QStringLiteral(".lock"));
    if (!lock.tryLock(0))
        return fail(error, QStringLiteral("Saved connections are being modified by another instance."));
    QByteArray current;
    bool missing = false;
    if (!read(current, missing, error))
        return false;
    if (missing != loadedMissing_ || current != loadedBytes_) {
        loaded_ = false;
        return fail(error, QStringLiteral("Saved connections changed on disk. Reload before editing again."));
    }
    QSaveFile file(path_);
    if (!file.open(QIODevice::WriteOnly))
        return fail(error, QStringLiteral("Cannot open saved connections for writing: %1").arg(file.errorString()));
    if (!file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner)
        || file.write(output) != output.size()) {
        file.cancelWriting();
        return fail(error, QStringLiteral("Cannot safely write saved connections."));
    }
    if (!file.commit())
        return fail(error, QStringLiteral("Cannot commit saved connections: %1").arg(file.errorString()));
    loadedBytes_ = output;
    groups_ = allGroups;
    loadedMissing_ = false;
    return true;
}
