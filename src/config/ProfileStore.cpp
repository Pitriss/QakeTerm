#include "ProfileStore.h"

#include <QDir>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>
#include <utility>

ProfileStore::ProfileStore(QString filePath)
    : filePath_(filePath.isEmpty() ? defaultFilePath() : std::move(filePath))
{
}

QList<TerminalProfile> ProfileStore::load(QString *error) const
{
    if (error) {
        error->clear();
    }
    const QFileInfo fileInfo(filePath_);
    if (!fileInfo.exists()) {
        return {TerminalProfile::defaultProfile()};
    }

    QSettings settings(filePath_, QSettings::IniFormat);
    QList<TerminalProfile> profiles;
    const int count = settings.beginReadArray(QStringLiteral("profiles"));
    for (int i = 0; i < count; ++i) {
        settings.setArrayIndex(i);
        TerminalProfile profile;
        profile.id = settings.value(QStringLiteral("id")).toString();
        profile.name = settings.value(QStringLiteral("name")).toString();
        profile.shellProgram = settings.value(QStringLiteral("shellProgram")).toString();
        profile.arguments = settings.value(QStringLiteral("arguments")).toStringList();
        profile.workingDirectory = settings.value(QStringLiteral("workingDirectory")).toString();
        profile.environment = settings.value(QStringLiteral("environment")).toStringList();
        profile.colorScheme = settings.value(QStringLiteral("colorScheme")).toString();
        profile.backgroundImagePath = settings.value(QStringLiteral("backgroundImagePath")).toString();
        const int backgroundMode = settings.value(QStringLiteral("backgroundImageMode"),
            static_cast<int>(TerminalProfile::BackgroundImageMode::Zoom)).toInt();
        if (backgroundMode >= static_cast<int>(TerminalProfile::BackgroundImageMode::None)
            && backgroundMode <= static_cast<int>(TerminalProfile::BackgroundImageMode::Center)) {
            profile.backgroundImageMode = static_cast<TerminalProfile::BackgroundImageMode>(backgroundMode);
        }
        profile.fontFamily = settings.value(QStringLiteral("fontFamily"),
                                             QStringLiteral("Monospace")).toString();
        profile.fontPointSize = settings.value(QStringLiteral("fontPointSize"), 10).toInt();
        profile.historyLines = settings.value(QStringLiteral("historyLines"), 10000).toInt();
        profile.inheritGlobalTabTitleSettings = settings.value(
            QStringLiteral("inheritGlobalTabTitleSettings"), true).toBool();
        settings.beginGroup(QStringLiteral("tabTitle"));
        profile.tabTitleSettings.source = static_cast<TabTitleSettings::Source>(
            settings.value(QStringLiteral("source"),
                static_cast<int>(profile.tabTitleSettings.source)).toInt());
        profile.tabTitleSettings.pathFormat = static_cast<TabTitleSettings::PathFormat>(
            settings.value(QStringLiteral("pathFormat"),
                static_cast<int>(profile.tabTitleSettings.pathFormat)).toInt());
        profile.tabTitleSettings.tooltipFields = settings.value(
            QStringLiteral("tooltipFields"), profile.tabTitleSettings.tooltipFields).toStringList();
        settings.endGroup();
        profiles.append(profile);
    }
    settings.endArray();

    if (settings.status() != QSettings::NoError) {
        if (error) {
            *error = QStringLiteral("Could not read profile settings from %1.").arg(filePath_);
        }
        return {TerminalProfile::defaultProfile()};
    }

    if (profiles.isEmpty()) {
        profiles.append(TerminalProfile::defaultProfile());
    }
    return profiles;
}

bool ProfileStore::save(const QList<TerminalProfile> &profiles, QString *error) const
{
    if (error) {
        error->clear();
    }
    if (profiles.isEmpty()) {
        if (error) {
            *error = QStringLiteral("At least one terminal profile is required.");
        }
        return false;
    }

    for (const TerminalProfile &profile : profiles) {
        QString validationError;
        if (!profile.isValid(&validationError)) {
            if (error) {
                *error = QStringLiteral("Profile '%1': %2").arg(profile.name, validationError);
            }
            return false;
        }
    }

    const QString directory = QFileInfo(filePath_).absolutePath();
    if (!QDir().mkpath(directory)) {
        if (error) {
            *error = QStringLiteral("Could not create configuration directory %1.").arg(directory);
        }
        return false;
    }

    QSettings settings(filePath_, QSettings::IniFormat);
    settings.clear();
    settings.beginWriteArray(QStringLiteral("profiles"), profiles.size());
    for (qsizetype i = 0; i < profiles.size(); ++i) {
        const TerminalProfile &profile = profiles.at(i);
        settings.setArrayIndex(static_cast<int>(i));
        settings.setValue(QStringLiteral("id"), profile.id);
        settings.setValue(QStringLiteral("name"), profile.name);
        settings.setValue(QStringLiteral("shellProgram"), profile.shellProgram);
        settings.setValue(QStringLiteral("arguments"), profile.arguments);
        settings.setValue(QStringLiteral("workingDirectory"), profile.workingDirectory);
        settings.setValue(QStringLiteral("environment"), profile.environment);
        settings.setValue(QStringLiteral("colorScheme"), profile.colorScheme);
        settings.setValue(QStringLiteral("backgroundImagePath"), profile.backgroundImagePath);
        settings.setValue(QStringLiteral("backgroundImageMode"),
                          static_cast<int>(profile.backgroundImageMode));
        settings.setValue(QStringLiteral("fontFamily"), profile.fontFamily);
        settings.setValue(QStringLiteral("fontPointSize"), profile.fontPointSize);
        settings.setValue(QStringLiteral("historyLines"), profile.historyLines);
        settings.setValue(QStringLiteral("inheritGlobalTabTitleSettings"),
                          profile.inheritGlobalTabTitleSettings);
        settings.beginGroup(QStringLiteral("tabTitle"));
        settings.setValue(QStringLiteral("source"),
                          static_cast<int>(profile.tabTitleSettings.source));
        settings.setValue(QStringLiteral("pathFormat"),
                          static_cast<int>(profile.tabTitleSettings.pathFormat));
        settings.setValue(QStringLiteral("tooltipFields"),
                          profile.tabTitleSettings.tooltipFields);
        settings.endGroup();
    }
    settings.endArray();
    settings.sync();

    if (settings.status() != QSettings::NoError) {
        if (error) {
            *error = QStringLiteral("Could not write profile settings to %1.").arg(filePath_);
        }
        return false;
    }
    return true;
}

QString ProfileStore::filePath() const
{
    return filePath_;
}

QString ProfileStore::defaultConfigDirectory()
{
    return QStandardPaths::writableLocation(QStandardPaths::ConfigLocation)
        + QStringLiteral("/qaketerm");
}

QString ProfileStore::defaultFilePath()
{
    return defaultConfigDirectory() + QStringLiteral("/profiles.ini");
}

QString ProfileStore::uiSettingsFilePath()
{
    return defaultConfigDirectory() + QStringLiteral("/ui.ini");
}

TabTitleSettings ProfileStore::loadGlobalTabTitleSettings(const QString &filePath,
                                                               QString *error)
{
    if (error) {
        error->clear();
    }

    TabTitleSettings result;
    const QString settingsPath = filePath.isEmpty() ? uiSettingsFilePath() : filePath;
    QSettings settings(settingsPath, QSettings::IniFormat);
    settings.beginGroup(QStringLiteral("tabTitle"));
    result.source = static_cast<TabTitleSettings::Source>(settings.value(
        QStringLiteral("source"), static_cast<int>(result.source)).toInt());
    result.pathFormat = static_cast<TabTitleSettings::PathFormat>(settings.value(
        QStringLiteral("pathFormat"), static_cast<int>(result.pathFormat)).toInt());
    result.tooltipFields = settings.value(QStringLiteral("tooltipFields"),
                                          result.tooltipFields).toStringList();
    settings.endGroup();

    QString validationError;
    if (!result.isValid(&validationError)) {
        if (error) {
            *error = QStringLiteral("Invalid global tab title settings: %1").arg(validationError);
        }
        return TabTitleSettings{};
    }
    if (settings.status() != QSettings::NoError) {
        if (error) {
            *error = QStringLiteral("Could not read global tab title settings from %1.")
                         .arg(settingsPath);
        }
        return TabTitleSettings{};
    }
    return result;
}

bool ProfileStore::saveGlobalTabTitleSettings(const TabTitleSettings &settings,
                                                const QString &filePath,
                                                QString *error)
{
    if (error) {
        error->clear();
    }
    QString validationError;
    if (!settings.isValid(&validationError)) {
        if (error) {
            *error = validationError;
        }
        return false;
    }
    const QString settingsPath = filePath.isEmpty() ? uiSettingsFilePath() : filePath;
    const QString settingsDirectory = QFileInfo(settingsPath).absolutePath();
    if (!QDir().mkpath(settingsDirectory)) {
        if (error) {
            *error = QStringLiteral("Could not create configuration directory %1.")
                         .arg(settingsDirectory);
        }
        return false;
    }

    QSettings store(settingsPath, QSettings::IniFormat);
    store.beginGroup(QStringLiteral("tabTitle"));
    store.setValue(QStringLiteral("source"), static_cast<int>(settings.source));
    store.setValue(QStringLiteral("pathFormat"), static_cast<int>(settings.pathFormat));
    store.setValue(QStringLiteral("tooltipFields"), settings.tooltipFields);
    store.endGroup();
    store.sync();
    if (store.status() != QSettings::NoError) {
        if (error) {
            *error = QStringLiteral("Could not write global tab title settings to %1.")
                         .arg(settingsPath);
        }
        return false;
    }
    return true;
}
