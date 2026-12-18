#include "RdpOptions.h"

#include <QCoreApplication>
#include <QList>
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
    QCoreApplication app(argc, argv);
    SessionProfileOptions options{{QStringLiteral("host"), QStringLiteral("win.example.net")},
                                  {QStringLiteral("user"), QStringLiteral("DOMAIN\\user")}};
    RdpOptions::Connection connection;
    check(RdpOptions::parse(options, connection).isEmpty(), "minimal saved profile");
    check(connection.endpoint() == QStringLiteral("win.example.net"), "default endpoint");
    check(connection.port == 3389 && !connection.audio && !connection.clipboard
        && connection.certificate == QStringLiteral("deny"), "safe defaults");
    const QString password = QStringLiteral("p@ss with space:&%\\\" "); // synthetic test value
    const auto lines = RdpOptions::arguments(connection, 12345, 803, 601, password).split('\n');
    check(lines.contains("/v:win.example.net") && lines.contains("/u:user")
        && lines.contains("/d:DOMAIN"), "qualified login normalized into separate arguments");
    check(lines.contains("/parent-window:12345") && lines.contains("/size:800x601"), "native parent and aligned size");
    check(lines.contains("/cert:deny") && lines.contains("/sec:rdp:off") && !lines.contains("/cert:ignore"), "certificate and transport policy");
    check(lines.contains("-grab-keyboard") && lines.contains("-toggle-fullscreen"), "preserve local shortcuts and embedding");
    check(lines.contains("-clipboard") && lines.contains("/audio-mode:2"), "redirection disabled by default");
    check(lines.contains(QByteArray("/p:") + password.toUtf8()), "password serialized as one exact stdin argument");
    check(RdpOptions::arguments(connection, 12345, 800, 600, QStringLiteral("abc\n/cert:ignore")).isEmpty(), "password newline injection rejected");
    check(RdpOptions::arguments(connection, 0, 800, 600, password).isEmpty(), "missing parent rejected");
    check(!RdpOptions::validPassword(QStringLiteral("abc\rdef")), "password CR rejected");
    check(!RdpOptions::validPassword(QString()), "empty password rejected");
    check(!RdpOptions::validPassword(QString(1025, QLatin1Char('x'))), "oversized password rejected");
    check(connection.user == QStringLiteral("user") && connection.domain == QStringLiteral("DOMAIN"), "qualified login normalized");
    auto credentials = options;
    credentials.insert(QStringLiteral("domain"), QStringLiteral("domain"));
    check(RdpOptions::parse(credentials, connection).isEmpty()
        && connection.domain == QStringLiteral("DOMAIN"), "duplicate identical domain accepted case-insensitively");
    credentials.insert(QStringLiteral("domain"), QStringLiteral("OTHER"));
    check(!RdpOptions::parse(credentials, connection).isEmpty(), "conflicting domains rejected");
    credentials.insert(QStringLiteral("user"), QStringLiteral("user"));
    check(RdpOptions::parse(credentials, connection).isEmpty()
        && connection.user == QStringLiteral("user") && connection.domain == QStringLiteral("OTHER"), "separate domain accepted");
    credentials.insert(QStringLiteral("user"), QStringLiteral("user@example.net"));
    check(!RdpOptions::parse(credentials, connection).isEmpty(), "UPN with separate domain rejected");
    credentials.remove(QStringLiteral("domain"));
    check(RdpOptions::parse(credentials, connection).isEmpty()
        && connection.user == QStringLiteral("user@example.net") && connection.domain.isEmpty(), "UPN accepted unchanged");
    const auto upn = RdpOptions::arguments(connection, 12345, 800, 600, password).split('\n');
    check(upn.contains("/u:user@example.net")
        && std::none_of(upn.cbegin(), upn.cend(), [](const QByteArray &line) { return line.startsWith("/d:"); }),
        "UPN serialized without extra domain");
    for (const auto &invalid : {QStringLiteral("\\user"), QStringLiteral("DOMAIN\\"),
                                QStringLiteral("DOMAIN\\OTHER\\user"), QStringLiteral("DOMAIN\\user@domain")}) {
        credentials.insert(QStringLiteral("user"), invalid);
        check(!RdpOptions::parse(credentials, connection).isEmpty(), "malformed or mixed qualified username rejected");
    }
    credentials.insert(QStringLiteral("user"), QStringLiteral("user"));
    credentials.insert(QStringLiteral("domain"), QStringLiteral("DOMAIN\\OTHER"));
    check(!RdpOptions::parse(credentials, connection).isEmpty(), "domain field rejects qualified login");
    auto bad = options;
    bad.insert(QStringLiteral("host"), QStringLiteral("rdp://server"));
    check(!RdpOptions::parse(bad, connection).isEmpty(), "URL rejected");
    bad = options;
    bad.insert(QStringLiteral("host"), QStringLiteral("server:3389"));
    check(!RdpOptions::parse(bad, connection).isEmpty(), "embedded port rejected");
    bad = options;
    bad.insert(QStringLiteral("port"), QStringLiteral("65536"));
    check(!RdpOptions::parse(bad, connection).isEmpty(), "out-of-range port rejected");
    bad = options;
    bad.insert(QStringLiteral("certificate"), QStringLiteral("ignore"));
    check(!RdpOptions::parse(bad, connection).isEmpty(), "insecure certificate mode rejected");
    bad = options;
    bad.insert(QStringLiteral("user"), QStringLiteral("test\n/cert:ignore"));
    check(!RdpOptions::parse(bad, connection).isEmpty(), "username newline injection rejected");
    bad = options;
    bad.insert(QStringLiteral("password"), QStringLiteral("synthetic"));
    check(!RdpOptions::parse(bad, connection).isEmpty(), "password not a profile field");
    options.insert(QStringLiteral("host"), QStringLiteral("[2001:db8::1]"));
    options.insert(QStringLiteral("port"), QStringLiteral("3390"));
    options.insert(QStringLiteral("user"), QStringLiteral("user"));
    options.insert(QStringLiteral("domain"), QStringLiteral("WORK"));
    options.insert(QStringLiteral("keyboard"), QStringLiteral("0x00000405"));
    options.insert(QStringLiteral("certificate"), QStringLiteral("tofu"));
    options.insert(QStringLiteral("audio"), QStringLiteral("on"));
    options.insert(QStringLiteral("clipboard"), QStringLiteral("on"));
    check(RdpOptions::parse(options, connection).isEmpty(), "IPv6 profile and optional fields");
    check(connection.endpoint() == QStringLiteral("[2001:db8::1]:3390"), "IPv6 endpoint");
    const auto optional = RdpOptions::arguments(connection, 12345, 200, 150, password).split('\n');
    check(optional.contains("/v:[2001:db8::1]") && optional.contains("/port:3390"), "IPv6 CLI address and port");
    check(optional.contains("/d:WORK") && optional.contains("/kbd:layout:0x00000405"), "domain and Czech keyboard");
    check(optional.contains("/cert:tofu") && optional.contains("/sound") && optional.contains("+clipboard"), "explicit optional policy and redirection");
    check(optional.contains("/size:320x200"), "minimum initial resolution");
    return failures ? 1 : 0;
}
