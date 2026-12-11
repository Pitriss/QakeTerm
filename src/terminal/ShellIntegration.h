#pragma once

#include <QProcessEnvironment>
#include <QString>

class ShellIntegration
{
public:
    static QProcessEnvironment withAutomaticBashTitle(const QString &shellProgram,
                                                       QProcessEnvironment environment);
};
