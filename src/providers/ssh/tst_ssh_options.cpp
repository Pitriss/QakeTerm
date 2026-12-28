#include "SshOptions.h"
#include "SshRemoteTitles.h"
#include <QCoreApplication>
#include <cstdio>

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    if (app.arguments().contains(QStringLiteral("--remote-title-script"))) {
        std::fputs(SshRemoteTitles::shellScript().toUtf8().constData(), stdout);
        return 0;
    }
    int failures = 0;
    const auto check = [&](bool ok, const char *description) {
        std::printf("%s %s\n", ok ? "PASS" : "FAIL", description);
        if (!ok) ++failures;
    };
    SessionProfileOptions options{{QStringLiteral("host"), QStringLiteral("server.example.com")},
        {QStringLiteral("user"), QStringLiteral("tester")}, {QStringLiteral("auth"), QStringLiteral("password")},
        {QStringLiteral("port"), QStringLiteral("2222")},
        {QStringLiteral("extra"), QStringLiteral("-J gateway -o KexAlgorithms=+diffie-hellman-group1-sha1")}};
    SshOptions::Connection value;
    check(SshOptions::parse(options, value).isEmpty(), "valid profile");
    const auto args = SshOptions::arguments(value);
    check(args.contains(QStringLiteral("2222")) && args.contains(QStringLiteral("tester"))
        && args.last() == QStringLiteral("server.example.com"), "explicit SSH destination");
    check(!args.contains(QStringLiteral("PreferredAuthentications=password"))
        && !args.contains(QStringLiteral("PubkeyAuthentication=no"))
        && !args.contains(QStringLiteral("KbdInteractiveAuthentication=no")),
        "legacy authentication value no longer forces an authentication method");
    check(args.contains(QStringLiteral("KexAlgorithms=+diffie-hellman-group1-sha1")),
        "legacy options explicit");
    check(!args.contains(QStringLiteral("HostKeyAlgorithms=+ssh-rsa")), "legacy support off by default");
    options[QStringLiteral("legacy-support")] = QStringLiteral("on");
    check(SshOptions::parse(options, value).isEmpty(), "legacy support profile");
    const auto legacyArgs = SshOptions::arguments(value);
    check(legacyArgs.contains(QStringLiteral("HostKeyAlgorithms=+ssh-rsa"))
        && legacyArgs.contains(QStringLiteral("PubkeyAcceptedKeyTypes=+ssh-rsa"))
        && !legacyArgs.contains(QStringLiteral("-1")), "legacy support adds SSH2 compatibility only");
    check(legacyArgs.contains(QStringLiteral("KexAlgorithms=+diffie-hellman-group1-sha1"))
        && !legacyArgs.contains(QStringLiteral("KexAlgorithms=+diffie-hellman-group14-sha1,diffie-hellman-group1-sha1")),
        "explicit algorithms override legacy preset");
    check(!legacyArgs.contains(QStringLiteral("StrictHostKeyChecking=no")), "legacy support keeps host verification");
    options[QStringLiteral("legacy-support")] = QStringLiteral("invalid");
    check(!SshOptions::parse(options, value).isEmpty(), "invalid legacy toggle rejected");
    options[QStringLiteral("legacy-support")] = QStringLiteral("on");
    SessionProfileOptions decoded;
    check(SshOptions::decode(SshOptions::encode(options), decoded) && decoded == options, "profile payload round trip");
    options[QStringLiteral("host")] = QStringLiteral("-oProxyCommand=malicious");
    check(!SshOptions::parse(options, value).isEmpty(), "no option injection through host");
    options[QStringLiteral("host")] = QStringLiteral("server");
    options[QStringLiteral("extra")] = QStringLiteral("-o StrictHostKeyChecking=no");
    check(!SshOptions::parse(options, value).isEmpty(), "no hidden host verification override");
    options[QStringLiteral("extra")] = QStringLiteral("-o HostName=elsewhere");
    check(!SshOptions::parse(options, value).isEmpty(), "no hidden destination override");
    options[QStringLiteral("extra")] = QStringLiteral("secondhost");
    check(!SshOptions::parse(options, value).isEmpty(), "no second destination");
    options[QStringLiteral("extra")].clear();
    options[QStringLiteral("protocol")] = QStringLiteral("ssh1");
    check(!SshOptions::parse(options, value).isEmpty(), "SSH1 requires explicit client");
    options[QStringLiteral("client")] = QStringLiteral("/opt/legacy/bin/ssh");
    check(SshOptions::parse(options, value).isEmpty()
        && SshOptions::arguments(value).contains(QStringLiteral("-1"))
        && !SshOptions::arguments(value).contains(QStringLiteral("HostKeyAlgorithms=+ssh-rsa")),
        "explicit SSH1 does not receive SSH2 compatibility preset");
    options[QStringLiteral("protocol")] = QStringLiteral("ssh2");
    options[QStringLiteral("port")] = QStringLiteral("0");
    check(SshOptions::parse(options, value).isEmpty()
        && !SshOptions::arguments(value).contains(QStringLiteral("-p")), "use SSH config port");
    options[QStringLiteral("host")] = QStringLiteral("tester@[2001:db8::1]");
    options[QStringLiteral("user")].clear();
    check(SshOptions::parse(options, value).isEmpty()
        && value.user == QStringLiteral("tester") && value.host == QStringLiteral("2001:db8::1"),
        "user@server with IPv6");
    options[QStringLiteral("user")] = QStringLiteral("different");
    check(!SshOptions::parse(options, value).isEmpty(), "conflicting logins rejected");
    options[QStringLiteral("host")] = QStringLiteral("server");
    options[QStringLiteral("user")] = QStringLiteral("tester");
    options[QStringLiteral("certificate-file")] = QStringLiteral("~/.ssh/id-cert.pub");
    options[QStringLiteral("key-file")] = QStringLiteral("~/.ssh/id");
    check(SshOptions::parse(options, value).isEmpty()
        && SshOptions::arguments(value).contains(QStringLiteral("CertificateFile=") + QDir::homePath() + QStringLiteral("/.ssh/id-cert.pub")),
        "explicit certificate and private key");
    const auto scope = SshOptions::credentialKey(value);
    const auto unchangedArgs = SshOptions::arguments(value);
    options[QStringLiteral("display-hostname")] = QStringLiteral("db01");
    check(SshOptions::parse(options, value).isEmpty()
        && value.displayHostname == QStringLiteral("db01")
        && SshOptions::arguments(value) == unchangedArgs
        && SshOptions::credentialKey(value) == scope, "display hostname never changes SSH arguments or credential scope");
    check(SshOptions::decode(SshOptions::encode(options), decoded) && decoded == options,
        "display hostname survives profile encoding");
    const SavedConnection aliasEntry{QStringLiteral("id1"), QStringLiteral("Database"), {}, QStringLiteral("ssh"), options};
    auto detected = options;
    detected.remove(QStringLiteral("display-hostname"));
    check(SshDisplayHostname::resolveSaved({aliasEntry}, detected) == QStringLiteral("db01"),
        "unique saved endpoint aliases manually launched SSH");
    auto other = aliasEntry;
    other.options[QStringLiteral("display-hostname")] = QStringLiteral("different");
    check(SshDisplayHostname::resolveSaved({aliasEntry, other}, detected).isEmpty(),
        "ambiguous aliases are not guessed");
    other.options[QStringLiteral("port")] = QStringLiteral("2222");
    check(SshDisplayHostname::resolveSaved({aliasEntry, other}, detected) == QStringLiteral("db01"),
        "display hostname matching respects explicit port");
    options[QStringLiteral("display-hostname")] = QStringLiteral("bad\nlabel");
    check(!SshOptions::parse(options, value).isEmpty(), "display hostname rejects control characters");
    options[QStringLiteral("display-hostname")] = QStringLiteral("db01");
    check(SshOptions::credentialVariant(scope, QStringLiteral("key")) != SshOptions::credentialVariant(scope, QStringLiteral("login")),
        "separate credential scopes");
    options[QStringLiteral("remote-titles")] = QStringLiteral("on");
    options[QStringLiteral("client")].clear();
    check(SshOptions::parse(options, value).isEmpty() && value.remoteTitles, "remote title option");
    const auto ordinaryArgs = SshOptions::arguments(value);
    const auto titleArgs = SshRemoteTitles::arguments(value, true);
    check(titleArgs.contains(QStringLiteral("-t"))
        && titleArgs.last().startsWith(QStringLiteral("exec /bin/sh -c ")),
        "temporary title hook requires SSH PTY and fixed remote command");
    check(SshRemoteTitles::arguments(value, false) == ordinaryArgs
        && SshRemoteTitles::arguments(value, true, true) == ordinaryArgs,
        "non-PTY and existing remote command are unchanged");
    auto forwarding = value;
    forwarding.extra.append(QStringLiteral("-N"));
    check(SshRemoteTitles::arguments(forwarding, true) == SshOptions::arguments(forwarding),
        "forwarding-only SSH unchanged");
    forwarding.extra = {QStringLiteral("-T")};
    check(SshRemoteTitles::arguments(forwarding, true) == SshOptions::arguments(forwarding),
        "no-PTY SSH unchanged");
    value.remoteTitles = false;
    check(SshRemoteTitles::arguments(value, true) == ordinaryArgs, "disabled title hook leaves SSH untouched");
    options.insert(QStringLiteral("password"), QStringLiteral("not-allowed"));
    check(!SshOptions::decode(SshOptions::encode(options), decoded), "never accept password profile field");
    return failures ? 1 : 0;
}
