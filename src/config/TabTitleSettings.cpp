#include "TabTitleSettings.h"
#include "RemoteTerminalTitle.h"

#include <QDir>
#include <QFileInfo>

QStringList TabTitleSettings::availableTooltipFields()
{
    return {
        QStringLiteral("workingDirectory"),
        QStringLiteral("foregroundProcess"),
        QStringLiteral("shell"),
        QStringLiteral("profileName"),
        QStringLiteral("hostname"),
        QStringLiteral("terminalTitle"),
    };
}

bool TabTitleSettings::isValid(QString *error) const
{
    if (error) {
        error->clear();
    }
    const auto fail = [error](const QString &message) {
        if (error) {
            *error = message;
        }
        return false;
    };

    const int sourceValue = static_cast<int>(source);
    if (sourceValue < static_cast<int>(Source::WorkingDirectoryAndForegroundProcess)
        || sourceValue > static_cast<int>(Source::ForegroundProcessAndHostname)) {
        return fail(QStringLiteral("Invalid tab title source."));
    }

    const int pathValue = static_cast<int>(pathFormat);
    if (pathValue < static_cast<int>(PathFormat::HomeRelative)
        || pathValue > static_cast<int>(PathFormat::Absolute)) {
        return fail(QStringLiteral("Invalid tab title path format."));
    }

    const QStringList availableFields = availableTooltipFields();
    for (const QString &field : tooltipFields) {
        if (!availableFields.contains(field)) {
            return fail(QStringLiteral("Unknown tab tooltip field: %1").arg(field));
        }
    }
    return true;
}

QString TabTitleFormatter::formatPath(const QString &path, TabTitleSettings::PathFormat format)
{
    if (path.trimmed().isEmpty()) {
        return {};
    }

    const QString cleanPath = QDir::cleanPath(path);
    const QString homePath = QDir::cleanPath(QDir::homePath());
    switch (format) {
    case TabTitleSettings::PathFormat::HomeRelative:
        if (cleanPath == homePath) {
            return QStringLiteral("~");
        }
        if (cleanPath.startsWith(homePath + QDir::separator())) {
            return QStringLiteral("~") + cleanPath.mid(homePath.size());
        }
        return cleanPath;
    case TabTitleSettings::PathFormat::DirectoryName: {
        const QString name = QFileInfo(cleanPath).fileName();
        return name.isEmpty() ? cleanPath : name;
    }
    case TabTitleSettings::PathFormat::RelativeToHome:
        return QDir(homePath).relativeFilePath(cleanPath);
    case TabTitleSettings::PathFormat::Absolute:
        return cleanPath;
    }
    return cleanPath;
}

QString TabTitleFormatter::formatButtonText(const TabTitleSettings &settings,
                                            const TerminalTitleData &data)
{
    const QString path = data.remoteSession && settings.pathFormat != TabTitleSettings::PathFormat::DirectoryName
        ? data.workingDirectory : formatPath(data.workingDirectory, settings.pathFormat);
    const QString foreground = data.foregroundProcess.isEmpty()
        ? data.shell : data.foregroundProcess;
    const auto combinePathAndProgram = [&path](const QString &program) {
        if (path.isEmpty()) {
            return program;
        }
        if (program.isEmpty()) {
            return path;
        }
        return path + QLatin1Char(':') + program;
    };

    const QString hostname = data.displayHostname.isEmpty() ? data.hostname : data.displayHostname;
    const auto hostAnd = [&hostname](const QString &value) {
        if (hostname.isEmpty()) return value;
        if (value.isEmpty()) return hostname;
        return hostname + QLatin1Char(':') + value;
    };
    switch (settings.source) {
    case TabTitleSettings::Source::WorkingDirectoryAndForegroundProcess:
        return data.remoteSession && path.isEmpty() ? hostAnd(foreground)
            : combinePathAndProgram(foreground.isEmpty() ? data.profileName : foreground);
    case TabTitleSettings::Source::WorkingDirectoryAndShell:
        return data.remoteSession && path.isEmpty() ? hostAnd(data.shell)
            : combinePathAndProgram(data.shell.isEmpty() ? data.profileName : data.shell);
    case TabTitleSettings::Source::TerminalTitle:
        if (data.terminalTitle.isEmpty())
            return data.remoteSession && !hostname.isEmpty() ? hostname : data.profileName;
        return RemoteTerminalTitle::replaceHostname(data.terminalTitle, data.hostname, data.displayHostname);
    case TabTitleSettings::Source::ForegroundProcessOnly:
        return foreground.isEmpty() ? data.profileName : foreground;
    case TabTitleSettings::Source::ShellOnly:
        return data.shell.isEmpty() ? data.profileName : data.shell;
    case TabTitleSettings::Source::ProfileName:
        return data.profileName;
    case TabTitleSettings::Source::WorkingDirectoryAndHostname:
        return hostAnd(path);
    case TabTitleSettings::Source::ForegroundProcessAndHostname:
        return hostAnd(foreground);
    }
    return data.profileName;
}

QString TabTitleFormatter::formatToolTip(const TabTitleSettings &settings,
                                        const TerminalTitleData &data)
{
    QStringList lines;
    for (const QString &field : settings.tooltipFields) {
        QString label;
        QString value;
        if (field == QStringLiteral("workingDirectory")) {
            label = QStringLiteral("Working directory");
            value = data.workingDirectory;
        } else if (field == QStringLiteral("foregroundProcess")) {
            label = data.remoteProgramTitle ? QStringLiteral("Remote application title") : QStringLiteral("Foreground process");
            value = data.foregroundProcess;
        } else if (field == QStringLiteral("shell")) {
            label = QStringLiteral("Shell");
            value = data.shell;
        } else if (field == QStringLiteral("profileName")) {
            label = QStringLiteral("Profile");
            value = data.profileName;
        } else if (field == QStringLiteral("hostname")) {
            label = QStringLiteral("Hostname");
            value = data.displayHostname.isEmpty() ? data.hostname : data.displayHostname;
            if (!data.hostname.isEmpty() && data.hostname != value)
                value += QStringLiteral(" (%1)").arg(data.hostname);
        } else if (field == QStringLiteral("terminalTitle")) {
            label = QStringLiteral("Terminal title");
            value = data.terminalTitle;
        }
        if (!value.isEmpty()) {
            lines.append(label + QStringLiteral(": ") + value);
        }
    }
    return lines.join(QLatin1Char('\n'));
}
