#include "TabTitleSettings.h"

#include <QDir>
#include <QtTest>

class TabTitleSettingsTests final : public QObject
{
    Q_OBJECT

private slots:
    void defaultsAreValid()
    {
        const TabTitleSettings settings;
        QString error;
        QVERIFY2(settings.isValid(&error), qPrintable(error));
        QCOMPARE(static_cast<int>(settings.source),
                 static_cast<int>(TabTitleSettings::Source::WorkingDirectoryAndForegroundProcess));
        QCOMPARE(static_cast<int>(settings.pathFormat),
                 static_cast<int>(TabTitleSettings::PathFormat::HomeRelative));
        QCOMPARE(settings.tooltipFields.size(), 6);
    }

    void formatsWorkingDirectoryAndForegroundProcess()
    {
        TabTitleSettings settings;
        TerminalTitleData data;
        data.workingDirectory = QDir::homePath() + QStringLiteral("/src/QakeTerm");
        data.foregroundProcess = QStringLiteral("vim");
        data.shell = QStringLiteral("bash");
        data.profileName = QStringLiteral("Development");

        QCOMPARE(TabTitleFormatter::formatButtonText(settings, data),
                 QStringLiteral("~/src/QakeTerm:vim"));
        data.foregroundProcess.clear();
        QCOMPARE(TabTitleFormatter::formatButtonText(settings, data),
                 QStringLiteral("~/src/QakeTerm:bash"));
    }

    void supportsEveryButtonTitleSource()
    {
        TerminalTitleData data;
        data.workingDirectory = QDir::homePath() + QStringLiteral("/project");
        data.foregroundProcess = QStringLiteral("ssh");
        data.shell = QStringLiteral("zsh");
        data.profileName = QStringLiteral("Remote");
        data.terminalTitle = QStringLiteral("user@host: project");

        TabTitleSettings settings;
        settings.source = TabTitleSettings::Source::WorkingDirectoryAndShell;
        QCOMPARE(TabTitleFormatter::formatButtonText(settings, data),
                 QStringLiteral("~/project:zsh"));
        settings.source = TabTitleSettings::Source::TerminalTitle;
        QCOMPARE(TabTitleFormatter::formatButtonText(settings, data), data.terminalTitle);
        data.terminalTitle.clear();
        QCOMPARE(TabTitleFormatter::formatButtonText(settings, data), QStringLiteral("Remote"));
        data.terminalTitle = QStringLiteral("user@host: project");
        settings.source = TabTitleSettings::Source::ForegroundProcessOnly;
        QCOMPARE(TabTitleFormatter::formatButtonText(settings, data), QStringLiteral("ssh"));
        settings.source = TabTitleSettings::Source::ShellOnly;
        QCOMPARE(TabTitleFormatter::formatButtonText(settings, data), QStringLiteral("zsh"));
        data.shell.clear();
        QCOMPARE(TabTitleFormatter::formatButtonText(settings, data), QStringLiteral("Remote"));
        data.shell = QStringLiteral("zsh");
        settings.source = TabTitleSettings::Source::ProfileName;
        QCOMPARE(TabTitleFormatter::formatButtonText(settings, data), QStringLiteral("Remote"));
    }

    void pathFormatsAreConfigurable()
    {
        const QString path = QDir::homePath() + QStringLiteral("/src/QakeTerm");
        QCOMPARE(TabTitleFormatter::formatPath(path, TabTitleSettings::PathFormat::HomeRelative),
                 QStringLiteral("~/src/QakeTerm"));
        QCOMPARE(TabTitleFormatter::formatPath(path, TabTitleSettings::PathFormat::DirectoryName),
                 QStringLiteral("QakeTerm"));
        QCOMPARE(TabTitleFormatter::formatPath(path, TabTitleSettings::PathFormat::RelativeToHome),
                 QStringLiteral("src/QakeTerm"));
        QCOMPARE(TabTitleFormatter::formatPath(path, TabTitleSettings::PathFormat::Absolute),
                 QDir::cleanPath(path));
    }

    void tooltipUsesOnlySelectedFields()
    {
        TabTitleSettings settings;
        settings.tooltipFields = {QStringLiteral("hostname"), QStringLiteral("terminalTitle")};
        TerminalTitleData data;
        data.workingDirectory = QDir::homePath() + QStringLiteral("/project");
        data.hostname = QStringLiteral("host01");
        data.terminalTitle = QStringLiteral("user@host01: project");

        QCOMPARE(TabTitleFormatter::formatToolTip(settings, data),
                 QStringLiteral("Hostname: host01\nTerminal title: user@host01: project"));
    }

    void invalidSettingsAreRejected()
    {
        TabTitleSettings settings;
        settings.source = static_cast<TabTitleSettings::Source>(99);
        QString error;
        QVERIFY(!settings.isValid(&error));
        QVERIFY(error.contains(QStringLiteral("source"), Qt::CaseInsensitive));

        settings = TabTitleSettings{};
        settings.tooltipFields = {QStringLiteral("unknown")};
        QVERIFY(!settings.isValid(&error));
        QVERIFY(error.contains(QStringLiteral("tooltip field"), Qt::CaseInsensitive));
    }
};

QTEST_GUILESS_MAIN(TabTitleSettingsTests)

#include "tst_tab_title_settings.moc"
