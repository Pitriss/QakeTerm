#pragma once

#include "SessionUri.h"

#include <QCryptographicHash>
#include <QDir>
#include <QObject>
#include <QByteArray>
#include <QString>
#include <QUuid>
#include <functional>
#include <utility>

// The name is scoped to the absolute configuration path, so an isolated
// developer instance cannot accidentally send tickets to the normal app.
inline QString sessionUriServiceName(const QString &configDirectory)
{
    const QDir dir(configDirectory);
    // Do not switch to a different name when a new config directory is
    // created, including when its parent is a symlink.
    const QByteArray hash = QCryptographicHash::hash(
        QDir::cleanPath(dir.absolutePath()).toUtf8(),
        QCryptographicHash::Sha256).toHex();
    return QStringLiteral("io.github.pitriss.qaketerm.SessionRouter.s")
        + QString::fromLatin1(hash.left(32));
}

class SessionUriRouter final : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "io.github.pitriss.qaketerm.SessionRouter1")
public:
    void setHandlers(std::function<bool(const QString &)> handler,
                     std::function<bool()> activate,
                     std::function<bool(const QString &)> openSavedSsh = {})
    {
        handler_ = std::move(handler);
        activate_ = std::move(activate);
        openSavedSsh_ = std::move(openSavedSsh);
    }

public slots:
    Q_SCRIPTABLE bool Ready() const
    {
        return static_cast<bool>(handler_) && static_cast<bool>(activate_);
    }

    Q_SCRIPTABLE bool Activate()
    {
        return Ready() && activate_();
    }

    Q_SCRIPTABLE bool OpenVmrc(const QString &uri)
    {
        return Ready() && isValidVmrcUri(uri) && handler_(uri);
    }

    Q_SCRIPTABLE bool OpenSavedSsh(const QString &id)
    {
        if (!Ready() || !openSavedSsh_ || id.size() != 36)
            return false;
        const QUuid uuid(id);
        return !uuid.isNull() && id == uuid.toString(QUuid::WithoutBraces)
            && openSavedSsh_(id);
    }

private:
    std::function<bool(const QString &)> openSavedSsh_;
    std::function<bool(const QString &)> handler_;
    std::function<bool()> activate_;
};
