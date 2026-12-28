#pragma once

#include <QRegularExpression>
#include <QString>

namespace RemoteTerminalTitle {

struct Prompt
{
    QString host;
    QString path;
};

// Only parse a hostname prefix at the start of an OSC title. Never treat
// arbitrary application text as a hostname merely because it contains one.
inline const QRegularExpression &prefix()
{
    static const QRegularExpression expression(
        QStringLiteral("^(?:([^@\\s]+)@)?(\\[[^\\]]+\\]|[^:@\\s]+)(?::\\s*(.*))?$"));
    return expression;
}

inline bool sameHost(QString left, QString right)
{
    if (left.startsWith(QLatin1Char('[')) && left.endsWith(QLatin1Char(']')))
        left = left.mid(1, left.size() - 2);
    if (right.startsWith(QLatin1Char('[')) && right.endsWith(QLatin1Char(']')))
        right = right.mid(1, right.size() - 2);
    if (left.isEmpty() || right.isEmpty())
        return false;
    if (left.compare(right, Qt::CaseInsensitive) == 0)
        return true;
    // A shell may report a short DNS name rather than the configured FQDN.
    if (!left.contains(QLatin1Char('.')) && right.contains(QLatin1Char('.'))
        && !left.at(0).isDigit())
        return left.compare(right.section(QLatin1Char('.'), 0, 0), Qt::CaseInsensitive) == 0;
    if (!right.contains(QLatin1Char('.')) && left.contains(QLatin1Char('.'))
        && !right.at(0).isDigit())
        return right.compare(left.section(QLatin1Char('.'), 0, 0), Qt::CaseInsensitive) == 0;
    return false;
}

inline Prompt prompt(const QString &title, const QString &destination,
                     const QString &observedHost, const QString &localHost)
{
    const auto match = prefix().match(title);
    if (!match.hasMatch())
        return {};
    const auto host = match.captured(2);
    const auto path = match.captured(3).trimmed();
    if (path.isEmpty())
        return {};
    const bool knownRemote = sameHost(host, destination) || sameHost(host, observedHost);
    if (sameHost(host, localHost) && !sameHost(destination, localHost))
        return {};
    // Bash and other shells can report a directory basename or relative
    // path instead of an absolute path. Accept this for a known remote host
    // or an explicit login@host prefix, without matching e.g. "vim: file".
    if (!knownRemote && match.captured(1).isEmpty()
        && !path.startsWith(QLatin1Char('/')) && !path.startsWith(QLatin1Char('~')))
        return {};
    return {host, path};
}

inline QString replaceHostname(QString title, const QString &detectedHost,
                               const QString &displayHostname)
{
    if (displayHostname.isEmpty() || detectedHost.isEmpty())
        return title;
    const auto match = prefix().match(title);
    if (match.hasMatch() && sameHost(match.captured(2), detectedHost))
        title.replace(match.capturedStart(2), match.capturedLength(2), displayHostname);
    return title;
}

} // namespace RemoteTerminalTitle
