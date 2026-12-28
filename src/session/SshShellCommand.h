#pragma once

#include <QDir>
#include <QRegularExpression>
#include <QString>
#include <QUuid>

namespace SshShellCommand {

// Only stage a command from a trusted provider launch request and the
// validated saved connection UUID. Never interpolate names, hostnames,
// flags or secrets into a shell command.
inline QString make(QString program, const QString &id)
{
    if (!QDir::isAbsolutePath(program) || QUuid(id).isNull()
        || QUuid(id).toString(QUuid::WithoutBraces) != id
        || program.contains(QRegularExpression(QStringLiteral("[\\x00-\\x1f\\x7f]"))))
        return {};
    program.replace(QLatin1Char('\''), QStringLiteral("'\\''"));
    return QLatin1Char('\'') + program + QStringLiteral("' ssh open ") + id;
}
}
