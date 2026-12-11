#pragma once

#include <QString>
#include <QStringList>
#include "TabTitleSettings.h"

struct TerminalProfile
{
    enum class BackgroundImageMode : int {
        None = 0,
        Stretch = 1,
        Zoom = 2,
        Fit = 3,
        Center = 4,
    };

    QString id;
    QString name;
    QString shellProgram;
    QStringList arguments;
    QString workingDirectory;
    QStringList environment;
    QString colorScheme;
    QString backgroundImagePath;
    BackgroundImageMode backgroundImageMode = BackgroundImageMode::Zoom;
    QString fontFamily;
    int fontPointSize = 10;
    int historyLines = 10000; // -1 unlimited, 0 disabled, positive values limit history.
    bool inheritGlobalTabTitleSettings = true;
    TabTitleSettings tabTitleSettings;

    static TerminalProfile defaultProfile();
    bool isValid(QString *error = nullptr) const;
};
