#pragma once

#include "../../session/SessionProfileProvider.h"

#include <QByteArray>
#include <QRegularExpression>
#include <QStringList>
#include <QtGlobal>
#include <arpa/inet.h>
#include <algorithm>

namespace RdpOptions {

inline bool lineSafe(const QString &value, qsizetype maxBytes)
{
    if (value.toUtf8().size() > maxBytes)
        return false;
    for (QChar ch : value) {
        if (ch.unicode() < 32 || ch.unicode() == 127
            || ch.unicode() == 0x2028 || ch.unicode() == 0x2029)
            return false;
    }
    return true;
}

inline bool isIpv6(const QString &host)
{
    in6_addr address{};
    return lineSafe(host, 128)
        && inet_pton(AF_INET6, host.toLatin1().constData(), &address) == 1;
}

inline QString normalizedHost(QString host)
{
    host = host.trimmed();
    if (host.startsWith(QLatin1Char('[')) && host.endsWith(QLatin1Char(']')))
        host = host.mid(1, host.size() - 2);
    if (isIpv6(host))
        return host;
    static const QRegularExpression name(QStringLiteral("^[A-Za-z0-9][A-Za-z0-9_.-]{0,252}$"));
    return lineSafe(host, 253) && name.match(host).hasMatch() ? host : QString();
}

struct Connection
{
    QString host;
    int port = 3389;
    QString user;
    QString domain;
    QString keyboard;
    QString certificate = QStringLiteral("deny");
    bool audio = false;
    bool clipboard = false;

    QString endpoint() const
    {
        const QString address = isIpv6(host)
            ? QStringLiteral("[") + host + QStringLiteral("]") : host;
        return port == 3389 ? address : address + QLatin1Char(':') + QString::number(port);
    }
};

inline QString parse(const SessionProfileOptions &options, Connection &out)
{
    static const QStringList keys{QStringLiteral("host"), QStringLiteral("port"),
        QStringLiteral("user"), QStringLiteral("domain"), QStringLiteral("keyboard"),
        QStringLiteral("certificate"), QStringLiteral("audio"), QStringLiteral("clipboard")};
    for (auto it = options.cbegin(); it != options.cend(); ++it) {
        if (!keys.contains(it.key()))
            return QStringLiteral("Unknown RDP profile field. Passwords must not be stored in profiles.");
    }
    Connection value;
    value.host = normalizedHost(options.value(QStringLiteral("host")));
    if (value.host.isEmpty())
        return QStringLiteral("Enter a hostname or IP address without a port, path or URL.");
    bool ok = false;
    const QString port = options.value(QStringLiteral("port"), QStringLiteral("3389"));
    static const QRegularExpression portPattern(QStringLiteral("^[0-9]{1,5}$"));
    value.port = port.toInt(&ok);
    if (!ok || !portPattern.match(port).hasMatch() || value.port < 1 || value.port > 65535)
        return QStringLiteral("RDP port must be between 1 and 65535.");
    const QString rawUser = options.value(QStringLiteral("user"));
    const QString rawDomain = options.value(QStringLiteral("domain"));
    if (!lineSafe(rawUser, 512) || !lineSafe(rawDomain, 512))
        return QStringLiteral("Enter a valid RDP username and optional domain.");
    value.user = rawUser.trimmed();
    value.domain = rawDomain.trimmed();
    // Canonicalize DOMAIN\login to /u:login and /d:DOMAIN. Do not rely
    // on client-specific parsing of a qualified username plus /d:.
    const QChar separator = QLatin1Char('\\');
    if (value.domain.contains(separator) || value.domain.contains(QLatin1Char('@')))
        return QStringLiteral("The separate Domain field must contain only a domain name.");
    const auto slash = value.user.indexOf(separator);
    if (slash >= 0) {
        const QString qualifiedDomain = value.user.left(slash).trimmed();
        const QString login = value.user.mid(slash + 1).trimmed();
        if (qualifiedDomain.isEmpty() || login.isEmpty() || login.contains(separator)
            || qualifiedDomain.contains(QLatin1Char('@')) || login.contains(QLatin1Char('@')))
            return QStringLiteral("Use DOMAIN\\login, login@domain or a plain username.");
        if (!value.domain.isEmpty() && value.domain.compare(qualifiedDomain, Qt::CaseInsensitive) != 0)
            return QStringLiteral("The username and Domain field specify different domains. Leave Domain empty or enter the same domain.");
        value.user = login;
        value.domain = qualifiedDomain;
    } else if (value.user.contains(QLatin1Char('@')) && !value.domain.isEmpty()) {
        return QStringLiteral("Leave Domain empty when using login@domain.");
    }
    value.keyboard = options.value(QStringLiteral("keyboard")).trimmed();
    value.certificate = options.value(QStringLiteral("certificate"), QStringLiteral("deny")).trimmed().toLower();
    if (value.user.isEmpty() || !lineSafe(value.user, 512) || !lineSafe(value.domain, 512))
        return QStringLiteral("Enter a valid RDP username and optional domain.");
    static const QRegularExpression keyboardPattern(QStringLiteral("^(?:0[xX][0-9A-Fa-f]{1,8})?$"));
    if (!keyboardPattern.match(value.keyboard).hasMatch())
        return QStringLiteral("Keyboard must be empty (automatic) or a hexadecimal RDP layout ID, e.g. 0x00000405.");
    if (value.certificate != QStringLiteral("deny") && value.certificate != QStringLiteral("tofu"))
        return QStringLiteral("Certificate policy must be deny (strict) or tofu (trust on first use).");
    const auto flag = [&](const QString &key, bool &target) {
        const QString text = options.value(key, QStringLiteral("off")).trimmed().toLower();
        if (text == QStringLiteral("on")) {
            target = true;
            return true;
        }
        return text == QStringLiteral("off");
    };
    if (!flag(QStringLiteral("audio"), value.audio) || !flag(QStringLiteral("clipboard"), value.clipboard))
        return QStringLiteral("Audio and clipboard must be on or off.");
    out = value;
    return {};
}

inline bool validPassword(const QString &password)
{
    // FreeRDP's args-from protocol is one argument per line. Never allow a
    // password (or other field) to introduce another client command line option.
    return !password.isEmpty() && lineSafe(password, 1024);
}

inline QByteArray arguments(const Connection &connection, quint32 parent,
                            int width, int height, const QString &password)
{
    if (!parent || !validPassword(password))
        return {};
    width = std::clamp(width, 320, 8192) & ~3;
    height = std::clamp(height, 200, 8192);
    const QString address = isIpv6(connection.host)
        ? QStringLiteral("[") + connection.host + QStringLiteral("]") : connection.host;
    QStringList args{QStringLiteral("/v:") + address,
        QStringLiteral("/port:") + QString::number(connection.port),
        QStringLiteral("/u:") + connection.user,
        QStringLiteral("/parent-window:") + QString::number(parent),
        QStringLiteral("/size:%1x%2").arg(width).arg(height),
        QStringLiteral("/smart-sizing"), QStringLiteral("-decorations"),
        QStringLiteral("-grab-keyboard"), QStringLiteral("-grab-mouse"),
        QStringLiteral("-toggle-fullscreen"),
        QStringLiteral("/sec:rdp:off"), QStringLiteral("/cert:") + connection.certificate,
        QStringLiteral("/log-level:WARN"),
        connection.audio ? QStringLiteral("/sound") : QStringLiteral("/audio-mode:2"),
        connection.clipboard ? QStringLiteral("+clipboard") : QStringLiteral("-clipboard")};
    if (!connection.domain.isEmpty())
        args.append(QStringLiteral("/d:") + connection.domain);
    if (!connection.keyboard.isEmpty())
        args.append(QStringLiteral("/kbd:layout:") + connection.keyboard);
    // Serialize the non-secret arguments first, checking each full line.
    QByteArray result;
    for (const auto &arg : args) {
        if (!lineSafe(arg, 2048))
            return {};
        result.append(arg.toUtf8());
        result.append('\n');
    }
    result.append("/p:");
    QByteArray passwordBytes = password.toUtf8();
    result.append(passwordBytes);
    passwordBytes.fill('\0');
    result.append('\n');
    return result;
}

} // namespace RdpOptions
