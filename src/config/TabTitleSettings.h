#pragma once

#include <QString>
#include <QStringList>

struct TabTitleSettings
{
    enum class Source : int {
        WorkingDirectoryAndForegroundProcess = 0,
        WorkingDirectoryAndShell = 1,
        TerminalTitle = 2,
        ForegroundProcessOnly = 3,
        ShellOnly = 4,
        ProfileName = 5,
        WorkingDirectoryAndHostname = 6,
        ForegroundProcessAndHostname = 7,
    };

    enum class PathFormat : int {
        HomeRelative = 0,
        DirectoryName = 1,
        RelativeToHome = 2,
        Absolute = 3,
    };

    Source source = Source::WorkingDirectoryAndForegroundProcess;
    PathFormat pathFormat = PathFormat::HomeRelative;
    QStringList tooltipFields = {
        QStringLiteral("workingDirectory"),
        QStringLiteral("foregroundProcess"),
        QStringLiteral("shell"),
        QStringLiteral("profileName"),
        QStringLiteral("hostname"),
        QStringLiteral("terminalTitle"),
    };

    static QStringList availableTooltipFields();
    bool isValid(QString *error = nullptr) const;
};

struct TerminalTitleData
{
    QString workingDirectory;
    QString foregroundProcess;
    QString shell;
    QString profileName;
    QString hostname;
    QString terminalTitle;
    bool remoteSession = false;
    bool remoteProgramTitle = false;
    QString displayHostname; // Optional visual replacement for hostname, not title contents.
};

class TabTitleFormatter
{
public:
    static QString formatButtonText(const TabTitleSettings &settings,
                                    const TerminalTitleData &data);
    static QString formatToolTip(const TabTitleSettings &settings,
                                 const TerminalTitleData &data);
    static QString formatPath(const QString &path, TabTitleSettings::PathFormat format);
};
