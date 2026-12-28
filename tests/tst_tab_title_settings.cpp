#include "TabTitleSettings.h"
#include "../src/config/RemoteTerminalTitle.h"
#include "../src/app/TabLabelDisplay.h"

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

    void hostnameSourcesAndRemotePaths()
    {
        TerminalTitleData data;
        data.remoteSession = true;
        data.hostname = QStringLiteral("server");
        data.foregroundProcess = QStringLiteral("vim");
        data.shell = QStringLiteral("ssh");
        data.workingDirectory = QDir::homePath() + QStringLiteral("/remote");
        TabTitleSettings settings;
        settings.source = TabTitleSettings::Source::WorkingDirectoryAndHostname;
        QVERIFY(settings.isValid());
        QCOMPARE(TabTitleFormatter::formatButtonText(settings, data),
                 QStringLiteral("server:") + data.workingDirectory);
        settings.pathFormat = TabTitleSettings::PathFormat::DirectoryName;
        QCOMPARE(TabTitleFormatter::formatButtonText(settings, data), QStringLiteral("server:remote"));
        settings.source = TabTitleSettings::Source::ForegroundProcessAndHostname;
        QVERIFY(settings.isValid());
        QCOMPARE(TabTitleFormatter::formatButtonText(settings, data), QStringLiteral("server:vim"));
        data.workingDirectory.clear();
        settings.source = TabTitleSettings::Source::WorkingDirectoryAndForegroundProcess;
        QCOMPARE(TabTitleFormatter::formatButtonText(settings, data), QStringLiteral("server:vim"));
    }

    void displayHostnameKeepsRealHostInTooltip()
    {
        TerminalTitleData data;
        data.remoteSession = true;
        data.hostname = QStringLiteral("database-long-name.example.internal");
        data.displayHostname = QStringLiteral("db01");
        data.terminalTitle = QStringLiteral("root@database-long-name.example.internal: /var/log");
        data.workingDirectory = QStringLiteral("/var/log");
        data.foregroundProcess = QStringLiteral("vim");
        TabTitleSettings settings;
        settings.source = TabTitleSettings::Source::WorkingDirectoryAndHostname;
        QCOMPARE(TabTitleFormatter::formatButtonText(settings, data), QStringLiteral("db01:/var/log"));
        settings.source = TabTitleSettings::Source::ForegroundProcessAndHostname;
        QCOMPARE(TabTitleFormatter::formatButtonText(settings, data), QStringLiteral("db01:vim"));
        settings.source = TabTitleSettings::Source::TerminalTitle;
        QCOMPARE(TabTitleFormatter::formatButtonText(settings, data), QStringLiteral("root@db01: /var/log"));
        data.terminalTitle = QStringLiteral("vim /var/log/syslog");
        QCOMPARE(TabTitleFormatter::formatButtonText(settings, data), data.terminalTitle);
        settings.source = TabTitleSettings::Source::WorkingDirectoryAndForegroundProcess;
        QCOMPARE(TabTitleFormatter::formatButtonText(settings, data), QStringLiteral("/var/log:vim"));
        settings.tooltipFields = {QStringLiteral("hostname")};
        QCOMPARE(TabTitleFormatter::formatToolTip(settings, data),
                 QStringLiteral("Hostname: db01 (database-long-name.example.internal)"));
    }

    void remotePromptPreservesRelativePath()
    {
        const auto host = QStringLiteral("db-production.example.internal");
        const auto prompt = RemoteTerminalTitle::prompt(QStringLiteral("root@db-production: logs"),
                                                       host, host, QStringLiteral("workstation"));
        QCOMPARE(prompt.host, QStringLiteral("db-production"));
        QCOMPARE(prompt.path, QStringLiteral("logs"));
        const auto local = RemoteTerminalTitle::prompt(QStringLiteral("root@workstation: ~/local"),
                                                       host, host, QStringLiteral("workstation"));
        QVERIFY(local.host.isEmpty());
        const auto app = RemoteTerminalTitle::prompt(QStringLiteral("vim: filename"),
                                                     host, host, QStringLiteral("workstation"));
        QVERIFY(app.host.isEmpty());
        QCOMPARE(RemoteTerminalTitle::replaceHostname(QStringLiteral("root@db-production: logs"), host,
                                                      QStringLiteral("DB")), QStringLiteral("root@DB: logs"));
    }

    void labelLengthLimitPreservesEnds()
    {
        const QString label = QStringLiteral("abcdefghij");
        QCOMPARE(limitTabLabel(label, 0), label);
        QCOMPARE(limitTabLabel(label, 10), label);
        QCOMPARE(limitTabLabel(label, 5), QStringLiteral("ab…ij"));
        QCOMPARE(limitTabLabel(label, 1), QStringLiteral("…"));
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
