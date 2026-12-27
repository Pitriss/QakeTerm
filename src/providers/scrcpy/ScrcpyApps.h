#pragma once

#include <QByteArray>
#include <QList>
#include <QRegularExpression>
#include <QString>

struct ScrcpyApp
{
    QString name;
    QString packageName;
    bool system = false;
};

inline QString stripScrcpyLogPrefix(QString line)
{
    line.remove(QLatin1Char('\r'));
    static const QRegularExpression serverPrefix(
        QStringLiteral("^\\[[^\\]]+\\]\\s*"));
    static const QRegularExpression levelPrefix(
        QStringLiteral("^(?:VERBOSE|DEBUG|INFO|WARN|ERROR):\\s*"));
    auto match = serverPrefix.match(line);
    if (match.hasMatch())
        line.remove(0, match.capturedLength());
    match = levelPrefix.match(line);
    if (match.hasMatch())
        line.remove(0, match.capturedLength());
    return line;
}

inline QList<ScrcpyApp> parseScrcpyApps(const QByteArray &output)
{
    QList<ScrcpyApp> apps;
    bool listStarted = false;
    QString pendingName;
    bool pendingSystem = false;
    static const QRegularExpression direct(
        QStringLiteral("^(.+?)\\s{2,}([A-Za-z0-9_][A-Za-z0-9._]*)$"));
    static const QRegularExpression packageOnly(
        QStringLiteral("^[A-Za-z0-9_][A-Za-z0-9._]*$"));

    const auto lines = QString::fromUtf8(output).split(QLatin1Char('\n'));
    for (QString line : lines) {
        line = stripScrcpyLogPrefix(line);
        const QString trimmed = line.trimmed();
        if (!listStarted) {
            if (trimmed == QStringLiteral("List of apps:"))
                listStarted = true;
            continue;
        }
        if (trimmed.isEmpty() || trimmed == QStringLiteral("(none)"))
            continue;

        if (trimmed.startsWith(QStringLiteral("* "))
            || trimmed.startsWith(QStringLiteral("- "))) {
            pendingSystem = trimmed.at(0) == QLatin1Char('*');
            const QString body = trimmed.mid(2).trimmed();
            const auto match = direct.match(body);
            if (match.hasMatch()) {
                apps.append({match.captured(1).trimmed(), match.captured(2), pendingSystem});
                pendingName.clear();
            } else {
                pendingName = body;
            }
            continue;
        }

        if (!pendingName.isEmpty() && packageOnly.match(trimmed).hasMatch()) {
            apps.append({pendingName, trimmed, pendingSystem});
            pendingName.clear();
        }
    }
    return apps;
}
