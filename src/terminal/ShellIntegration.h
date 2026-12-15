#pragma once

#include <QProcessEnvironment>
#include <QString>
#include <QStringList>

class ShellIntegration
{
public:
    static QProcessEnvironment withAutomaticBashTitle(const QString &shellProgram,
                                                       QProcessEnvironment environment);
    static bool supportsBashCloseGuard(const QString &shellProgram, const QStringList &arguments);
    static QProcessEnvironment withBashCloseGuard(QProcessEnvironment environment,
                                                   const QString &lockFile);
};
