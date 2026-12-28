#include "../../session/SavedSshPicker.h"
#include "../../session/SshShellCommand.h"

#include <QApplication>
#include <QTimer>
#include <QTreeWidgetItemIterator>
#include <cstdio>

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    int failures = 0;
    const auto check = [&](bool ok, const char *description) {
        std::printf("%s %s\n", ok ? "PASS" : "FAIL", description);
        if (!ok) ++failures;
    };
    const QString first = QStringLiteral("c83cd116-4acf-48c8-996e-bdfa62bb561c");
    const QString second = QStringLiteral("942f9110-1421-4b79-97dc-fef97038a817");
    const QString nonSsh = QStringLiteral("221f3cca-250e-4e31-95d2-56f97bf03ac7");
    const QList<SavedConnection> entries{
        {first, QStringLiteral("Production"), QStringLiteral("Servers/Databases"), QStringLiteral("ssh"),
            {{QStringLiteral("host"), QStringLiteral("db.example")}, {QStringLiteral("user"), QStringLiteral("admin")}}},
        {second, QStringLiteral("Lab"), QStringLiteral("Servers"), QStringLiteral("ssh"),
            {{QStringLiteral("host"), QStringLiteral("lab.example")}}},
        {nonSsh, QStringLiteral("Not SSH"), QString(), QStringLiteral("rdp"), {}}
    };
    QTimer::singleShot(0, [&] {
        auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        auto *list = dialog ? dialog->findChild<QTreeWidget *>(QStringLiteral("savedSshList")) : nullptr;
        auto *search = dialog ? dialog->findChild<QLineEdit *>(QStringLiteral("savedSshSearch")) : nullptr;
        auto *accept = dialog ? dialog->findChild<QPushButton *>(QStringLiteral("savedSshAccept")) : nullptr;
        check(list && search && accept, "picker controls");
        if (!list || !search || !accept) {
            if (dialog) dialog->reject();
            return;
        }
        const auto countConnections = [&] {
            int count = 0;
            for (QTreeWidgetItemIterator it(list); *it; ++it)
                if (!(*it)->data(0, Qt::UserRole).toString().isEmpty()) ++count;
            return count;
        };
        check(countConnections() == 2, "only SSH sessions displayed");
        check(list->topLevelItemCount() == 1 && list->topLevelItem(0)->text(0) == QStringLiteral("Servers"),
            "hierarchical group root");
        search->setText(QStringLiteral("not-present"));
        check(countConnections() == 0 && !accept->isEnabled(), "empty filter disables connect");
        search->setText(QStringLiteral("ADMIN"));
        check(countConnections() == 1 && accept->isEnabled(), "login filter is case insensitive");
        check(list->currentItem() && list->currentItem()->parent()->text(0) == QStringLiteral("Databases"),
            "nested group retained in filtered picker");
        accept->click();
    });
    check(SavedSshPicker::select(entries, QStringLiteral("Connect")) == first, "stable selected ID");
    QTimer::singleShot(0, [&] {
        if (auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget()))
            dialog->reject();
    });
    check(SavedSshPicker::select(entries, QStringLiteral("Connect")).isEmpty(), "cancel does not connect");
    check(SshShellCommand::make(QStringLiteral("/usr/bin/qts-cli"), second)
        == QStringLiteral("'/usr/bin/qts-cli' ssh open ") + second, "safe command uses UUID");
    check(SshShellCommand::make(QStringLiteral("/tmp/it's here/qts-cli"), second)
        == QStringLiteral("'/tmp/it'\\''s here/qts-cli' ssh open ") + second, "path shell quoting");
    check(SshShellCommand::make(QStringLiteral("qts-cli"), second).isEmpty(), "require absolute CLI path");
    check(SshShellCommand::make(QStringLiteral("/usr/bin/qts-cli\n"), second).isEmpty(), "reject control characters");
    check(SshShellCommand::make(QStringLiteral("/usr/bin/qts-cli"), QStringLiteral("bad;id")).isEmpty(),
        "reject non UUID");
    return failures ? 1 : 0;
}
