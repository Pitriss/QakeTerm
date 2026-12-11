#include "TabTitleSettings.h"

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
        || sourceValue > static_cast<int>(Source::ProfileName)) {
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
    const QString path = formatPath(data.workingDirectory, settings.pathFormat);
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

    switch (settings.source) {
    case TabTitleSettings::Source::WorkingDirectoryAndForegroundProcess:
        return combinePathAndProgram(foreground.isEmpty() ? data.profileName : foreground);
    case TabTitleSettings::Source::WorkingDirectoryAndShell:
        return combinePathAndProgram(data.shell.isEmpty() ? data.profileName : data.shell);
    case TabTitleSettings::Source::TerminalTitle:
        return data.terminalTitle.isEmpty() ? data.profileName : data.terminalTitle;
    case TabTitleSettings::Source::ForegroundProcessOnly:
        return foreground.isEmpty() ? data.profileName : foreground;
    case TabTitleSettings::Source::ShellOnly:
        return data.shell.isEmpty() ? data.profileName : data.shell;
    case TabTitleSettings::Source::ProfileName:
        return data.profileName;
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
            label = QStringLiteral("Foreground process");
            value = data.foregroundProcess;
        } else if (field == QStringLiteral("shell")) {
            label = QStringLiteral("Shell");
            value = data.shell;
        } else if (field == QStringLiteral("profileName")) {
            label = QStringLiteral("Profile");
            value = data.profileName;
        } else if (field == QStringLiteral("hostname")) {
            label = QStringLiteral("Hostname");
            value = data.hostname;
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
