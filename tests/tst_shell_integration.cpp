#include "ShellIntegration.h"

#include <QtTest>

class ShellIntegrationTests final : public QObject
{
    Q_OBJECT

private slots:
    void appendsTitleCommandForBash()
    {
        QProcessEnvironment environment;
        environment.insert(QStringLiteral("USER"), QStringLiteral("peva"));
        const QProcessEnvironment result = ShellIntegration::withAutomaticBashTitle(
            QStringLiteral("/bin/bash"), environment);
        const QString command = result.value(QStringLiteral("PROMPT_COMMAND"));
        QVERIFY(command.contains(QStringLiteral("printf")));
        QVERIFY(command.contains(QStringLiteral("\\033]0;")));
        QVERIFY(command.contains(QStringLiteral("${HOSTNAME%%.*}")));
        QVERIFY(command.contains(QStringLiteral("${PWD/#$HOME/~}")));
    }

    void preservesExistingPromptCommand()
    {
        QProcessEnvironment environment;
        environment.insert(QStringLiteral("PROMPT_COMMAND"), QStringLiteral("history -a"));
        const QProcessEnvironment result = ShellIntegration::withAutomaticBashTitle(
            QStringLiteral("bash"), environment);
        const QString command = result.value(QStringLiteral("PROMPT_COMMAND"));
        QVERIFY(command.startsWith(QStringLiteral("history -a; ")));
        QVERIFY(command.contains(QStringLiteral("printf")));
    }

    void doesNotChangeOtherShells()
    {
        QProcessEnvironment environment;
        environment.insert(QStringLiteral("PROMPT_COMMAND"), QStringLiteral("custom"));
        const QProcessEnvironment result = ShellIntegration::withAutomaticBashTitle(
            QStringLiteral("/usr/bin/zsh"), environment);
        QCOMPARE(result.value(QStringLiteral("PROMPT_COMMAND")), QStringLiteral("custom"));
    }

    void doesNotAppendTwice()
    {
        QProcessEnvironment environment;
        const QProcessEnvironment once = ShellIntegration::withAutomaticBashTitle(
            QStringLiteral("bash"), environment);
        const QProcessEnvironment twice = ShellIntegration::withAutomaticBashTitle(
            QStringLiteral("bash"), once);
        QCOMPARE(twice.value(QStringLiteral("PROMPT_COMMAND")),
                 once.value(QStringLiteral("PROMPT_COMMAND")));
    }
};

QTEST_GUILESS_MAIN(ShellIntegrationTests)

#include "tst_shell_integration.moc"
