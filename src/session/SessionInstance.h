#pragma once

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusReply>
#include <QElapsedTimer>
#include <QString>
#include <QThread>

namespace SessionInstance {

inline QString routerPath() { return QStringLiteral("/SessionRouter"); }
inline QString routerInterface() { return QStringLiteral("io.github.pitriss.qaketerm.SessionRouter1"); }

// Resolve the unique owner instead of sending the ticket to a well-known
// name that might have been transferred to another process in the meantime.
inline QString serviceOwner(const QDBusConnection &bus, const QString &service)
{
    auto request = QDBusMessage::createMethodCall(
        QStringLiteral("org.freedesktop.DBus"), QStringLiteral("/org/freedesktop/DBus"),
        QStringLiteral("org.freedesktop.DBus"), QStringLiteral("GetNameOwner"));
    request << service;
    const QDBusReply<QString> reply = bus.call(request, QDBus::Block, 1000);
    if (!reply.isValid() || !reply.value().startsWith(QLatin1Char(':')))
        return {};
    return reply.value();
}

inline bool call(const QDBusConnection &bus, const QString &owner,
                 const QString &method, const QString &uri = {}, int timeout = 15000)
{
    if (owner.isEmpty())
        return false;
    auto message = QDBusMessage::createMethodCall(owner, routerPath(), routerInterface(), method);
    if (method == QStringLiteral("OpenVmrc") || method == QStringLiteral("OpenSavedSsh"))
        message << uri;
    const QDBusReply<bool> reply = bus.call(message, QDBus::Block, timeout);
    // Never log a reply or retry a mutating call: it might already have run.
    return reply.isValid() && reply.value();
}

inline QString waitForReadyOwner(const QDBusConnection &bus, const QString &service,
                                 int timeout = 20000)
{
    QElapsedTimer clock;
    clock.start();
    do {
        if (!bus.isConnected())
            return {};
        const QString owner = serviceOwner(bus, service);
        if (!owner.isEmpty() && call(bus, owner, QStringLiteral("Ready"), {}, 750))
            return owner;
        // Readiness checks carry no ticket and have no side effects. A short
        // blocking wait is intentional in a launcher, not in the primary GUI.
        QThread::msleep(100);
    } while (clock.elapsed() < timeout);
    return {};
}

} // namespace SessionInstance
