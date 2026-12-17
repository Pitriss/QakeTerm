#pragma once

#include "SessionUri.h"

#include <QCryptographicHash>
#include <QDir>
#include <QObject>
#include <QByteArray>
#include <QString>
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
    void setHandler(std::function<bool(const QString &)> handler)
    {
        handler_ = std::move(handler);
    }

public slots:
    Q_SCRIPTABLE bool OpenVmrc(const QString &uri)
    {
        return handler_ && isValidVmrcUri(uri) && handler_(uri);
    }

private:
    std::function<bool(const QString &)> handler_;
};
