#include "TerminalProfile.h"

#include <QDir>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QtGlobal>

TerminalProfile TerminalProfile::defaultProfile()
{
    TerminalProfile profile;
    profile.id = QStringLiteral("default");
    profile.name = QStringLiteral("Default");
    profile.shellProgram = qEnvironmentVariable("SHELL");
    if (profile.shellProgram.isEmpty()) {
        profile.shellProgram = QStringLiteral("/bin/bash");
    }
    profile.workingDirectory = QDir::homePath();
    profile.fontFamily = QStringLiteral("Monospace");
    return profile;
}

bool TerminalProfile::isValid(QString *error) const
{
    const auto fail = [error](const QString &message) {
        if (error) {
            *error = message;
        }
        return false;
    };

    if (id.trimmed().isEmpty()) {
        return fail(QStringLiteral("Profile ID must not be empty."));
    }
    if (name.trimmed().isEmpty()) {
        return fail(QStringLiteral("Profile name must not be empty."));
    }
    if (shellProgram.trimmed().isEmpty()) {
        return fail(QStringLiteral("Shell program must not be empty."));
    }
    if (fontPointSize < 6 || fontPointSize > 48) {
        return fail(QStringLiteral("Font size must be between 6 and 48 points."));
    }
    if (historyLines < -1 || historyLines > 1000000) {
        return fail(QStringLiteral("Scrollback must be -1 (unlimited), 0 (disabled) or 1 to 1000000 lines."));
    }
    QString titleSettingsError;
    if (!tabTitleSettings.isValid(&titleSettingsError)) {
        return fail(titleSettingsError);
    }

    const int backgroundMode = static_cast<int>(backgroundImageMode);
    if (backgroundMode < static_cast<int>(BackgroundImageMode::None)
        || backgroundMode > static_cast<int>(BackgroundImageMode::Center)) {
        return fail(QStringLiteral("Invalid terminal background image mode."));
    }

    static const QRegularExpression environmentName(
        QStringLiteral("^[A-Za-z_][A-Za-z0-9_]*=")
    );
    for (const QString &entry : environment) {
        if (!environmentName.match(entry).hasMatch()) {
            return fail(QStringLiteral("Invalid environment entry: %1").arg(entry));
        }
    }

    return true;
}
