#include "ProfileStore.h"
#include "CommandLineText.h"

#include <QTemporaryDir>
#include <QtTest>

class ProfileTests final : public QObject
{
    Q_OBJECT

private slots:
    void defaultProfileIsValid()
    {
        const TerminalProfile profile = TerminalProfile::defaultProfile();
        QString error;
        QVERIFY2(profile.isValid(&error), qPrintable(error));
        QCOMPARE(profile.name, QStringLiteral("Default"));
        QVERIFY(!profile.shellProgram.isEmpty());
    }

    void profileStoreRoundTrip()
    {
        QTemporaryDir temporaryDirectory;
        QVERIFY(temporaryDirectory.isValid());

        ProfileStore store(temporaryDirectory.filePath(QStringLiteral("profiles.ini")));
        TerminalProfile profile = TerminalProfile::defaultProfile();
        profile.id = QStringLiteral("development");
        profile.name = QStringLiteral("Development");
        profile.shellProgram = QStringLiteral("/bin/bash");
        profile.arguments = {QStringLiteral("--login")};
        profile.workingDirectory = QStringLiteral("/home/example/project");
        profile.environment = {QStringLiteral("EDITOR=vim"), QStringLiteral("PAGER=less")};
        profile.colorScheme = QStringLiteral("/home/example/.local/share/qaketerm/color-schemes/Dracula.colorscheme");
        profile.backgroundImagePath = QStringLiteral("/home/example/Pictures/terminal.png");
        profile.backgroundImageMode = TerminalProfile::BackgroundImageMode::Fit;
        profile.fontFamily = QStringLiteral("Monospace");
        profile.fontPointSize = 11;
        profile.historyLines = 25000;
        profile.inheritGlobalTabTitleSettings = false;
        profile.tabTitleSettings.source = TabTitleSettings::Source::TerminalTitle;
        profile.tabTitleSettings.pathFormat = TabTitleSettings::PathFormat::DirectoryName;
        profile.tabTitleSettings.tooltipFields = {
            QStringLiteral("hostname"), QStringLiteral("terminalTitle")};

        QString error;
        QVERIFY2(store.save({profile}, &error), qPrintable(error));
        const QList<TerminalProfile> loaded = store.load(&error);
        QCOMPARE(loaded.size(), 1);
        QCOMPARE(loaded.constFirst().id, profile.id);
        QCOMPARE(loaded.constFirst().name, profile.name);
        QCOMPARE(loaded.constFirst().shellProgram, profile.shellProgram);
        QCOMPARE(loaded.constFirst().arguments, profile.arguments);
        QCOMPARE(loaded.constFirst().workingDirectory, profile.workingDirectory);
        QCOMPARE(loaded.constFirst().environment, profile.environment);
        QCOMPARE(loaded.constFirst().colorScheme, profile.colorScheme);
        QCOMPARE(loaded.constFirst().backgroundImagePath, profile.backgroundImagePath);
        QCOMPARE(static_cast<int>(loaded.constFirst().backgroundImageMode),
                 static_cast<int>(profile.backgroundImageMode));
        QCOMPARE(loaded.constFirst().fontPointSize, profile.fontPointSize);
        QCOMPARE(loaded.constFirst().historyLines, profile.historyLines);
        QCOMPARE(loaded.constFirst().inheritGlobalTabTitleSettings,
                 profile.inheritGlobalTabTitleSettings);
        QCOMPARE(static_cast<int>(loaded.constFirst().tabTitleSettings.source),
                 static_cast<int>(profile.tabTitleSettings.source));
        QCOMPARE(static_cast<int>(loaded.constFirst().tabTitleSettings.pathFormat),
                 static_cast<int>(profile.tabTitleSettings.pathFormat));
        QCOMPARE(loaded.constFirst().tabTitleSettings.tooltipFields,
                 profile.tabTitleSettings.tooltipFields);
    }


    void globalTabTitleSettingsRoundTrip()
    {
        QTemporaryDir temporaryDirectory;
        QVERIFY(temporaryDirectory.isValid());
        const QString path = temporaryDirectory.filePath(QStringLiteral("ui.ini"));

        TabTitleSettings settings;
        settings.source = TabTitleSettings::Source::TerminalTitle;
        settings.pathFormat = TabTitleSettings::PathFormat::Absolute;
        settings.tooltipFields = {QStringLiteral("hostname"),
                                  QStringLiteral("terminalTitle")};
        QString error;
        QVERIFY2(ProfileStore::saveGlobalTabTitleSettings(settings, path, &error),
                 qPrintable(error));
        const TabTitleSettings loaded = ProfileStore::loadGlobalTabTitleSettings(path, &error);
        QCOMPARE(static_cast<int>(loaded.source), static_cast<int>(settings.source));
        QCOMPARE(static_cast<int>(loaded.pathFormat), static_cast<int>(settings.pathFormat));
        QCOMPARE(loaded.tooltipFields, settings.tooltipFields);
    }

    void commandLineArgumentsRoundTrip()
    {
        const QStringList expected {
            QStringLiteral("--login"),
            QStringLiteral("two words"),
            QString(),
            QStringLiteral("embedded\"quote"),
            QStringLiteral("single'quote"),
            QStringLiteral("back\\slash"),
            QStringLiteral("mixed \"quotes\" and \\slashes")
        };

        const QString encoded = CommandLineText::format(expected);
        QCOMPARE(CommandLineText::parse(encoded), expected);
    }

    void unlimitedScrollbackIsValid()
    {
        TerminalProfile profile = TerminalProfile::defaultProfile();
        profile.historyLines = -1;
        QString error;
        QVERIFY2(profile.isValid(&error), qPrintable(error));
    }

    void unlimitedScrollbackRoundTrip()
    {
        QTemporaryDir temporaryDirectory;
        QVERIFY(temporaryDirectory.isValid());

        ProfileStore store(temporaryDirectory.filePath(QStringLiteral("profiles.ini")));
        TerminalProfile profile = TerminalProfile::defaultProfile();
        profile.historyLines = -1;

        QString error;
        QVERIFY2(store.save({profile}, &error), qPrintable(error));
        const QList<TerminalProfile> loaded = store.load(&error);
        QCOMPARE(loaded.size(), 1);
        QCOMPARE(loaded.constFirst().historyLines, -1);
    }

    void scrollbackBelowUnlimitedSentinelIsRejected()
    {
        TerminalProfile profile = TerminalProfile::defaultProfile();
        profile.historyLines = -2;
        QString error;
        QVERIFY(!profile.isValid(&error));
        QVERIFY(error.contains(QStringLiteral("Scrollback")));
    }


    void backgroundImageModeDefaultsToZoom()
    {
        const TerminalProfile profile = TerminalProfile::defaultProfile();
        QCOMPARE(static_cast<int>(profile.backgroundImageMode),
                 static_cast<int>(TerminalProfile::BackgroundImageMode::Zoom));
        QVERIFY(profile.backgroundImagePath.isEmpty());
    }


    void missingBackgroundImageDoesNotInvalidateProfile()
    {
        TerminalProfile profile = TerminalProfile::defaultProfile();
        profile.backgroundImagePath = QStringLiteral("/missing/qaketerm-background.png");
        QString error;
        QVERIFY2(profile.isValid(&error), qPrintable(error));
    }

    void invalidBackgroundImageModeIsRejected()
    {
        TerminalProfile profile = TerminalProfile::defaultProfile();
        profile.backgroundImageMode = static_cast<TerminalProfile::BackgroundImageMode>(99);
        QString error;
        QVERIFY(!profile.isValid(&error));
        QVERIFY(error.contains(QStringLiteral("background image mode"), Qt::CaseInsensitive));
    }

    void invalidEnvironmentIsRejected()
    {
        TerminalProfile profile = TerminalProfile::defaultProfile();
        profile.environment = {QStringLiteral("not-an-assignment")};
        QString error;
        QVERIFY(!profile.isValid(&error));
        QVERIFY(error.contains(QStringLiteral("environment"), Qt::CaseInsensitive));
    }
};

QTEST_GUILESS_MAIN(ProfileTests)

#include "tst_profiles.moc"
