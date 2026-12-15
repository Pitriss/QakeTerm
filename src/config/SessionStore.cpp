#include "SessionStore.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QSet>
#include <QStringList>
#include <QUuid>
#include <utility>

namespace {
constexpr qint64 MaxSessionBytes = 8 * 1024 * 1024;
constexpr qsizetype MaxSessionTabs = 1024;

bool fail(QString *error, const QString &message)
{
    if (error) {
        *error = message;
    }
    return false;
}

QByteArray encode(const SavedSession &state)
{
    QJsonArray tabs;
    for (const SavedTerminalTab &tab : state.tabs) {
        tabs.append(QJsonObject{
            {QStringLiteral("id"), tab.id},
            {QStringLiteral("kind"), tab.kind},
            {QStringLiteral("launchProfile"), tab.launchProfileId},
            {QStringLiteral("profile"), tab.profileId},
            {QStringLiteral("shell"), tab.shellProgram},
            {QStringLiteral("cwd"), tab.cwd},
            {QStringLiteral("title"), tab.manualTitle},
            {QStringLiteral("font"), tab.font},
            {QStringLiteral("scrollback"), tab.scrollback},
            {QStringLiteral("locked"), tab.locked},
            {QStringLiteral("running"), tab.running},
        });
    }
    return QJsonDocument(QJsonObject{
        {QStringLiteral("version"), 1},
        {QStringLiteral("activeTab"), state.activeTabId},
        {QStringLiteral("tabs"), tabs},
    }).toJson(QJsonDocument::Compact);
}

bool decode(const QByteArray &bytes, SavedSession &state, QString *error)
{
    if (bytes.size() > MaxSessionBytes) {
        return fail(error, QStringLiteral("Session file exceeds the size limit."));
    }
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(bytes, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        return fail(error, QStringLiteral("Invalid session JSON: %1").arg(parseError.errorString()));
    }
    const QJsonObject root = document.object();
    if (root.value(QStringLiteral("version")).toInt(-1) != 1
        || !root.value(QStringLiteral("activeTab")).isString()
        || !root.value(QStringLiteral("tabs")).isArray()) {
        return fail(error, QStringLiteral("Unsupported or incomplete session format."));
    }
    const QJsonArray entries = root.value(QStringLiteral("tabs")).toArray();
    if (entries.size() > MaxSessionTabs) {
        return fail(error, QStringLiteral("Session contains too many tabs."));
    }
    SavedSession parsed;
    QSet<QString> ids;
    for (const QJsonValue &entry : entries) {
        if (!entry.isObject()) {
            return fail(error, QStringLiteral("Invalid session tab."));
        }
        const QJsonObject object = entry.toObject();
        const QStringList strings{QStringLiteral("id"), QStringLiteral("kind"),
            QStringLiteral("launchProfile"), QStringLiteral("profile"), QStringLiteral("shell"),
            QStringLiteral("cwd"), QStringLiteral("title"), QStringLiteral("font")};
        for (const QString &field : strings) {
            if (!object.value(field).isString()) {
                return fail(error, QStringLiteral("Missing session field: %1").arg(field));
            }
        }
        SavedTerminalTab tab;
        tab.id = object.value(QStringLiteral("id")).toString();
        tab.kind = object.value(QStringLiteral("kind")).toString();
        tab.launchProfileId = object.value(QStringLiteral("launchProfile")).toString();
        tab.profileId = object.value(QStringLiteral("profile")).toString();
        tab.shellProgram = object.value(QStringLiteral("shell")).toString();
        tab.cwd = object.value(QStringLiteral("cwd")).toString();
        tab.manualTitle = object.value(QStringLiteral("title")).toString();
        tab.font = object.value(QStringLiteral("font")).toString();
        tab.scrollback = object.value(QStringLiteral("scrollback")).toInt(-3);
        if (QUuid(tab.id).isNull() || ids.contains(tab.id)
            || tab.kind != QStringLiteral("qtermwidget")
            || tab.launchProfileId.isEmpty() || tab.profileId.isEmpty() || tab.shellProgram.isEmpty()
            || (!tab.cwd.isEmpty() && !QDir::isAbsolutePath(tab.cwd))
            || tab.scrollback < -2 || tab.scrollback > 1000000
            || !object.value(QStringLiteral("locked")).isBool()
            || !object.value(QStringLiteral("running")).isBool()) {
            return fail(error, QStringLiteral("Invalid or unsupported session tab metadata."));
        }
        tab.locked = object.value(QStringLiteral("locked")).toBool();
        tab.running = object.value(QStringLiteral("running")).toBool();
        ids.insert(tab.id);
        parsed.tabs.append(tab);
    }
    parsed.activeTabId = root.value(QStringLiteral("activeTab")).toString();
    if ((!parsed.activeTabId.isEmpty() && !ids.contains(parsed.activeTabId))
        || (parsed.tabs.isEmpty() && !parsed.activeTabId.isEmpty())) {
        return fail(error, QStringLiteral("Session active tab does not exist."));
    }
    state = std::move(parsed);
    return true;
}
} // namespace

SessionStore::SessionStore(QString filePath)
    : path_(std::move(filePath)), lock_(path_ + QStringLiteral(".lock"))
{
    // Lifetime lock: a slow but living instance is not stale.
    lock_.setStaleLockTime(0);
}

bool SessionStore::acquire(QString *error)
{
    if (error) {
        error->clear();
    }
    if (lock_.isLocked()) {
        return true;
    }
    if (!QDir().mkpath(QFileInfo(path_).absolutePath())) {
        return fail(error, QStringLiteral("Cannot create the session directory."));
    }
    if (!lock_.tryLock(0)) {
        return fail(error, QStringLiteral("Session storage is unavailable or owned by another instance."));
    }
    return true;
}

void SessionStore::release()
{
    if (lock_.isLocked()) {
        lock_.unlock();
    }
    lastSaved_.clear();
}

SessionStore::LoadResult SessionStore::load(SavedSession &state, QString *error)
{
    if (error) {
        error->clear();
    }
    if (!lock_.isLocked()) {
        fail(error, QStringLiteral("Session lock is not held."));
        return LoadResult::Error;
    }
    QFile file(path_);
    if (!file.exists()) {
        state = {};
        lastSaved_.clear();
        return LoadResult::Missing;
    }
    if (!file.open(QIODevice::ReadOnly)) {
        fail(error, file.errorString());
        return LoadResult::Error;
    }
    if (!decode(file.read(MaxSessionBytes + 1), state, error)) {
        return LoadResult::Error;
    }
    lastSaved_ = encode(state);
    return LoadResult::Loaded;
}

bool SessionStore::save(const SavedSession &state, QString *error)
{
    if (error) {
        error->clear();
    }
    if (!lock_.isLocked()) {
        return fail(error, QStringLiteral("Session lock is not held."));
    }
    const QByteArray bytes = encode(state);
    if (bytes == lastSaved_) {
        return true;
    }
    SavedSession validated;
    if (!decode(bytes, validated, error)) {
        return false;
    }
    QSaveFile file(path_);
    file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly)) {
        return fail(error, file.errorString());
    }
    if (!file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner)
        || file.write(bytes) != bytes.size() || !file.commit()) {
        return fail(error, file.errorString());
    }
    lastSaved_ = bytes;
    return true;
}
