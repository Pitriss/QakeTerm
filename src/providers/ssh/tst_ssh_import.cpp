#include "SshRunningImport.h"
#include <QCoreApplication>
#include <cstdio>

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    int failures = 0;
    const auto check = [&](bool ok, const char *description) {
        std::printf("%s %s\n", ok ? "PASS" : "FAIL", description);
        if (!ok) ++failures;
    };
    SessionRunningImport result;
    const auto parse = [&](const QStringList &args, const QString &executable = QStringLiteral("/usr/bin/ssh")) {
        return SshRunningImport::parseCommand(args, executable, QStringLiteral("/home/test"), result);
    };
    auto error = parse({"ssh", "-p2222", "-l", "admin", "-i", ".ssh/work key",
        "-o", "CertificateFile=cert.pub", "-J", "jump", "-vv", "host.example"});
    check(error.isEmpty() && result.options.value("host") == "host.example"
        && result.options.value("user") == "admin" && result.options.value("port") == "2222", "host, user and port");
    check(result.options.value("key-file") == "/home/test/.ssh/work key"
        && result.options.value("certificate-file") == "/home/test/cert.pub", "resolve relative identity paths");
    SshOptions::Connection connection;
    check(SshOptions::parse(result.options, connection).isEmpty()
        && connection.extra.contains("jump") && connection.extra.contains("-v"), "supported flags round trip");
    check(parse({"ssh", "root@server", "-p", "2200"}).isEmpty()
        && result.options.value("user") == "root" && result.options.value("port") == "2200", "options after destination");
    check(parse({"ssh", "--", "admin@[2001:db8::1]"}).isEmpty()
        && result.options.value("host") == "2001:db8::1", "IPv6 destination");
    check(parse({"ssh", "ssh://one@host.example:2222"}).isEmpty()
        && result.options.value("user") == "one" && result.options.value("port") == "2222", "SSH URI destination");
    check(!parse({"ssh", "ssh://one:private-password@host.example"}).isEmpty()
        && result.options.isEmpty(), "URI password not imported");
    check(parse({"ssh", "-o", "ProxyCommand=secret command", "-F", "/tmp/custom",
        "host", "remote-command private-token"}).isEmpty()
        && !result.options.contains("extra") && !result.notice.contains("private-token")
        && !result.notice.contains("secret command") && result.notice.contains("remote command", Qt::CaseInsensitive),
        "unsupported options and remote commands never persisted");
    check(parse({"ssh", "-o", "KexAlgorithms=+diffie-hellman-group1-sha1", "-o", "ProxyJump=jump", "host"}).isEmpty()
        && SshOptions::parse(result.options, connection).isEmpty()
        && connection.extra.contains("KexAlgorithms=+diffie-hellman-group1-sha1")
        && connection.extra.contains("jump"), "legacy compatibility flags and proxy jump");
    check(parse({"ssh", "-1", "host"}, "/opt/old/bin/ssh").isEmpty()
        && result.options.value("protocol") == "ssh1" && result.options.value("client") == "/opt/old/bin/ssh",
        "explicit legacy client");
    check(!parse({"ssh", "-p"}).isEmpty(), "missing operand rejected");
    check(!parse({"ssh", "-Z", "host"}).isEmpty(), "ambiguous option rejected");
    check(!parse({"ssh", "-l", "one", "two@host"}).isEmpty(), "conflicting login rejected");
    check(!parse({"sshpass", "-p", "secret", "ssh", "host"}, "/usr/bin/sshpass").isEmpty(),
        "password wrapper is not imported");
    check(!parse({"ssh: user@host"}, "/usr/bin/ssh").isEmpty(), "rewritten process title rejected");
    check(!SshRunningImport::importForeground(-1, -1, result, &error) && result.options.isEmpty(),
        "invalid foreground process rejected");
    return failures ? 1 : 0;
}
