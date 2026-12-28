#pragma once

#include "SavedConnections.h"
#include <QStringList>

namespace SshDisplayHostname {

inline constexpr auto option = "display-hostname";
inline constexpr auto launchHostnameProperty = "qaketermSshLaunchDisplayHostname";
inline constexpr auto launchEndpointProperty = "qaketermSshLaunchDisplayEndpoint";

// Display metadata only: no control characters, no changes to SSH argv.
inline QString label(QString text)
{
    text = text.trimmed();
    if (text.size() > 64)
        return {};
    for (const auto ch : text) {
        if (ch.category() == QChar::Other_Control || ch.category() == QChar::Other_Format
            || ch.unicode() == 0x2028 || ch.unicode() == 0x2029)
            return {};
    }
    return text;
}

// Match only explicitly specified destination/login/port/protocol. Do not
// guess values that SSH may read from ~/.ssh/config.
inline QStringList endpoint(const SessionProfileOptions &options)
{
    QString host = options.value(QStringLiteral("host")).trimmed();
    QString user = options.value(QStringLiteral("user")).trimmed();
    const auto at = host.indexOf(QLatin1Char('@'));
    if (at >= 0) {
        const auto embedded = host.left(at);
        if (embedded.isEmpty() || (!user.isEmpty() && embedded != user))
            return {};
        user = embedded;
        host = host.mid(at + 1);
    }
    if (host.startsWith(QLatin1Char('[')) && host.endsWith(QLatin1Char(']')))
        host = host.mid(1, host.size() - 2);
    bool ok = false;
    const int port = options.value(QStringLiteral("port"), QStringLiteral("0")).toInt(&ok);
    if (!ok || port < 0 || port > 65535 || host.isEmpty())
        return {};
    QString protocol = options.value(QStringLiteral("protocol"), QStringLiteral("ssh2"));
    if (protocol == QStringLiteral("legacy2"))
        protocol = QStringLiteral("ssh2");
    if (protocol != QStringLiteral("ssh1") && protocol != QStringLiteral("ssh2"))
        return {};
    return {host.toCaseFolded(), user, QString::number(port), protocol};
}

inline QString resolveSaved(const QList<SavedConnection> &entries,
                            const SessionProfileOptions &detected)
{
    const auto key = endpoint(detected);
    if (key.isEmpty())
        return {};
    QString match;
    bool found = false;
    for (const auto &entry : entries) {
        if (entry.providerId != QStringLiteral("ssh") || endpoint(entry.options) != key)
            continue;
        const auto candidate = label(entry.options.value(QString::fromLatin1(option)));
        // A manually started or current-terminal SSH may match several saved
        // profiles. Do not choose an arbitrary alias when they disagree.
        if (found && match != candidate)
            return {};
        match = candidate;
        found = true;
    }
    return match;
}

} // namespace SshDisplayHostname
