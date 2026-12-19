#include "RdpCredentials.h"
#include "RdpProfileFields.h"

#include <QApplication>
#include <QFile>
#include <QTemporaryDir>
#include <cstdio>

namespace {
int failures = 0;
void check(bool result, const char *description)
{
    if (!result) {
        std::fprintf(stderr, "FAIL: %s\n", description);
        ++failures;
    }
}
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QTemporaryDir directory;
    if (!directory.isValid())
        return 1;
    // All credentials in this test are synthetic. Replace secret-tool with
    // a local fake so the test never contacts a real password store or bus.
    const QString toolPath = directory.filePath(QStringLiteral("secret-tool"));
    QFile tool(toolPath);
    const QByteArray script = R"SH(#!/bin/sh
operation=$1
shift
if [ "$operation" = store ]; then
    case "$1" in --label=*) ;; *) exit 20;; esac
    shift
fi
[ "$#" = 4 ] && [ "$1" = application ] && [ "$2" = io.github.pitriss.qaketerm ] && [ "$3" = credential-key ] || exit 21
case "$4" in *[!0-9a-f]*|'') exit 22;; esac
[ "${#4}" = 64 ] || exit 23
file="$QAKETERM_TEST_SECRETS/$4"
case "$operation" in
    store) umask 077; /bin/cat > "$file";;
    lookup) /bin/cat "$file";;
    clear) /bin/rm "$file";;
    *) exit 24;;
esac
)SH";
    if (!tool.open(QIODevice::WriteOnly) || tool.write(script) != script.size())
        return 1;
    tool.close();
    if (!tool.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner))
        return 1;
    qputenv("PATH", directory.path().toUtf8());
    qputenv("QAKETERM_TEST_SECRETS", directory.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", directory.filePath(QStringLiteral("config")).toUtf8());
    check(SessionSecretStore::executable() == toolPath, "fake helper selected, no external keyring");
    if (SessionSecretStore::executable() != toolPath)
        return 1;

    SessionProfileOptions qualified{{QStringLiteral("host"), QStringLiteral("SERVER")},
        {QStringLiteral("user"), QStringLiteral("DOMAIN\\login")}};
    RdpOptions::Connection connection;
    check(RdpOptions::parse(qualified, connection).isEmpty(), "parse qualified identity");
    auto separate = qualified;
    separate.insert(QStringLiteral("host"), QStringLiteral("server"));
    separate.insert(QStringLiteral("user"), QStringLiteral("login"));
    separate.insert(QStringLiteral("domain"), QStringLiteral("domain"));
    RdpOptions::Connection other;
    check(RdpOptions::parse(separate, other).isEmpty(), "parse separate identity");
    const auto key = RdpCredentials::key(connection);
    check(key.size() == 64 && key == RdpCredentials::key(other), "equivalent login shares key");
    check(RdpCredentials::key(connection, QStringLiteral("/config/a")) !=
        RdpCredentials::key(connection, QStringLiteral("/config/b")), "configuration isolation");
    other.port = 3390;
    check(key != RdpCredentials::key(other), "different port isolated");
    other = connection;
    other.user = QStringLiteral("another");
    check(key != RdpCredentials::key(other), "different user isolated");
    other = connection;
    other.domain = QStringLiteral("OTHER");
    check(key != RdpCredentials::key(other), "different domain isolated");
    other = connection;
    other.host = QStringLiteral("another-server");
    check(key != RdpCredentials::key(other), "different host isolated");

    QWidget parent;
    RdpCredentials::Editor editor(true, &parent);
    auto *remember = editor.findChild<QCheckBox *>(QStringLiteral("rdpRememberPassword"));
    auto *forget = editor.findChild<QCheckBox *>(QStringLiteral("rdpForgetPassword"));
    check(remember && forget && !remember->isChecked() && !forget->isChecked(), "explicit checkbox defaults");
    if (!remember || !forget)
        return 1;
    check(editor.passwordField()->echoMode() == QLineEdit::Password, "masked password field");
    const QString synthetic = QString::fromUtf8("  synthetic-\xc4\x8d $ ' \\ pass  ");
    editor.passwordField()->setText(synthetic);
    check(!editor.validate().isEmpty(), "password is not silently discarded in saved editor");
    remember->setChecked(true);
    check(editor.validate().isEmpty(), "explicit remember accepted");
    forget->setChecked(true);
    check(!editor.validate().isEmpty(), "conflicting remember and forget rejected");
    forget->setChecked(false);
    QString entered = editor.takePassword();
    check(entered == synthetic && editor.passwordField()->text().isEmpty(), "transient password extracted");
    check(RdpCredentials::store(connection, entered, &parent), "store through stdin");
    SessionSecretStore::wipe(entered);
    QFile recorded(directory.filePath(key));
    check(recorded.open(QIODevice::ReadOnly), "fake secret store recorded payload");
    check(recorded.readAll() == synthetic.toUtf8(), "exact stdin payload, no extra newline");
    recorded.close();
    auto fetched = RdpCredentials::lookup(connection, &parent);
    check(fetched == synthetic, "exact lookup, Unicode and whitespace preserved");
    SessionSecretStore::wipe(fetched);
    check(RdpCredentials::lookup(other, &parent).isEmpty(), "different identity cannot retrieve secret");
    check(!RdpCredentials::store(connection, QStringLiteral("bad\n/option"), &parent), "unsafe password rejected");
    check(SessionSecretStore::clear(key, &parent), "forget matching credential");
    check(RdpCredentials::lookup(connection, &parent).isEmpty(), "no credential after clear");
    for (const auto &field : RdpProfileFields::fields())
        check(field.key != QStringLiteral("password"), "no password in durable fields");
    qualified.insert(QStringLiteral("password"), synthetic);
    check(!RdpOptions::parse(qualified, other).isEmpty(), "profile rejects password option");
    qputenv("PATH", directory.filePath(QStringLiteral("missing")).toUtf8());
    qputenv("QAKETERM_TEST_DISABLE_SECRET_SERVICE", "1");
    check(!SessionSecretStore::available(), "all password-store backends disabled");
    check(!RdpCredentials::store(connection, synthetic, &parent), "no plaintext fallback");
    check(RdpCredentials::lookup(connection, &parent).isEmpty(), "missing store permits manual entry");
    return failures ? 1 : 0;
}
