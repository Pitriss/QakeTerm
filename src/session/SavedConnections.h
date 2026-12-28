#pragma once

#include "SessionProfileProvider.h"

#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>

struct SavedConnection
{
    QString id;
    QString name;
    QString group;
    QString providerId;
    SessionProfileOptions options;
};

// Separate from the terminal session snapshot. Never replace an unreadable,
// unsupported or concurrently modified file. A successful load is required
// before saving; writes are atomic and serialized between app instances.
class SavedConnections final
{
public:
    explicit SavedConnections(QString path);
    bool load(QList<SavedConnection> &connections, QString *error = nullptr);
    bool save(const QList<SavedConnection> &connections, QString *error = nullptr);
    bool save(const QList<SavedConnection> &connections, const QStringList &groups, QString *error = nullptr);
    const QStringList &groups() const { return groups_; }
    bool changedOnDisk(bool &changed, QString *error = nullptr) const;
    static QString validate(const QList<SavedConnection> &connections);

private:
    bool read(QByteArray &bytes, bool &missing, QString *error) const;
    QString path_;
    QByteArray loadedBytes_;
    QStringList groups_;
    bool loadedMissing_ = false;
    bool loaded_ = false;
};
