#pragma once

#include "../../session/SessionProfileProvider.h"
#include "../../session/SshDisplayHostname.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QObject>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>

namespace SshOptions {

struct Connection
{
    QString host;
    QString user;
    QString displayHostname;
    int port = 0;
    QString protocol;
    QString client;
    QString keyFile;
    QString certificateFile;
    QString terminalProfile;
    QStringList extra;
    bool x11 = false;
    bool agent = false;
    bool keepalive = true;
    bool legacySupport = false;
    bool remoteTitles = false;

    QString endpoint() const
    {
        const auto address = host.contains(QLatin1Char(':'))
            ? QStringLiteral("[%1]").arg(host) : host;
        return (user.isEmpty() ? QString() : user + QLatin1Char('@'))
            + address + (port == 22 || port == 0 ? QString() : QStringLiteral(":%1").arg(port));
    }
};

inline bool clean(const QString &value, qsizetype max = 4096)
{
    if (value.size() > max)
        return false;
    for (const auto ch : value)
        if (ch.category() == QChar::Other_Control || ch.unicode() == 0x2028 || ch.unicode() == 0x2029)
            return false;
    return true;
}

inline QString extraArguments(const QString &text, QStringList &out)
{
    // Do not invoke a shell. Only explicit SSH switches are accepted, with
    // arguments separated from the destination; identity/auth options have
    // dedicated fields. This also prevents a second destination or command.
    static const QSet<QString> switches{
        QStringLiteral("-4"), QStringLiteral("-6"), QStringLiteral("-A"), QStringLiteral("-a"),
        QStringLiteral("-C"), QStringLiteral("-X"), QStringLiteral("-Y"), QStringLiteral("-x"),
        QStringLiteral("-N"), QStringLiteral("-T"), QStringLiteral("-t"), QStringLiteral("-tt"),
        QStringLiteral("-v"), QStringLiteral("-vv"), QStringLiteral("-vvv")
    };
    static const QSet<QString> operands{QStringLiteral("-J"), QStringLiteral("-L"),
        QStringLiteral("-R"), QStringLiteral("-D"), QStringLiteral("-b"), QStringLiteral("-B")};
    // Keep host identity and authentication policy under the profile controls.
    static const QSet<QString> options{
        QStringLiteral("kexalgorithms"), QStringLiteral("hostkeyalgorithms"),
        QStringLiteral("pubkeyacceptedalgorithms"), QStringLiteral("pubkeyacceptedkeytypes"),
        QStringLiteral("ciphers"), QStringLiteral("macs"), QStringLiteral("connecttimeout"),
        QStringLiteral("serveraliveinterval"), QStringLiteral("serveralivecountmax"),
        QStringLiteral("tcpkeepalive"), QStringLiteral("loglevel"), QStringLiteral("compression"),
        QStringLiteral("identitiesonly"), QStringLiteral("ipqos"), QStringLiteral("addressfamily"),
        QStringLiteral("rekeylimit"), QStringLiteral("forwardx11timeout"), QStringLiteral("exitonforwardfailure")
    };
    out.clear();
    if (!clean(text))
        return QObject::tr("Invalid SSH extra arguments.");
    // QProcess uses double-quoted arguments (not a shell parser).
    const auto parts = QProcess::splitCommand(text);
    for (qsizetype i = 0; i < parts.size(); ++i) {
        const auto arg = parts.at(i);
        if (switches.contains(arg)) {
            out.append(arg);
            continue;
        }
        if (operands.contains(arg) || (arg.size() > 2 && operands.contains(arg.left(2)))) {
            const auto flag = arg.left(2);
            const auto value = arg.size() > 2 ? arg.mid(2)
                : (++i < parts.size() ? parts.at(i) : QString());
            if (value.isEmpty() || value.startsWith(QLatin1Char('-')) || !clean(value))
                return QObject::tr("Missing or invalid argument for %1.").arg(flag);
            out << flag << value;
            continue;
        }
        if (arg == QStringLiteral("-o") || arg.startsWith(QStringLiteral("-o"))) {
            const auto value = arg.size() > 2 ? arg.mid(2)
                : (++i < parts.size() ? parts.at(i) : QString());
            const auto sep = value.indexOf(QLatin1Char('='));
            if (sep <= 0 || sep == value.size() - 1
                || !options.contains(value.left(sep).toLower()) || !clean(value))
                return QObject::tr("Unsupported SSH -o option; use a dedicated field or a supported legacy/connection option.");
            out << QStringLiteral("-o") << value;
            continue;
        }
        return QObject::tr("Unsupported SSH switch. Use the profile settings or supported extra options.");
    }
    return {};
}

inline const QSet<QString> &knownKeys()
{
    static const QSet<QString> known{QStringLiteral("host"), QStringLiteral("user"), QStringLiteral("port"),
        QStringLiteral("protocol"), QStringLiteral("client"), QStringLiteral("auth"),
        QStringLiteral("key-file"), QStringLiteral("certificate-file"), QStringLiteral("terminal-profile"), QStringLiteral("extra"),
        QStringLiteral("x11"), QStringLiteral("agent-forward"), QStringLiteral("keepalive"),
        QStringLiteral("legacy-support"), QStringLiteral("display-hostname"),
        QStringLiteral("remote-titles")};
    return known;
}

inline QString parse(const SessionProfileOptions &options, Connection &out)
{
    for (auto it = options.cbegin(); it != options.cend(); ++it)
        if (!knownKeys().contains(it.key()))
            return QObject::tr("Unknown SSH profile setting.");
    Connection value;
    value.host = options.value(QStringLiteral("host")).trimmed();
    value.user = options.value(QStringLiteral("user")).trimmed();
    const auto at = value.host.indexOf(QLatin1Char('@'));
    if (at >= 0) {
        const auto embedded = value.host.left(at);
        if (embedded.isEmpty() || (!value.user.isEmpty() && value.user != embedded))
            return QObject::tr("The login and user@server login do not match.");
        value.user = embedded;
        value.host = value.host.mid(at + 1);
    }
    if (value.host.startsWith(QLatin1Char('[')) && value.host.endsWith(QLatin1Char(']')))
        value.host = value.host.mid(1, value.host.size() - 2);
    const QRegularExpression hostPattern(QStringLiteral("^[A-Za-z0-9._:%-]+$"));
    if (value.host.startsWith(QLatin1Char('-')) || value.host.size() > 255
        || !hostPattern.match(value.host).hasMatch())
        return QObject::tr("Enter a hostname, IP address or SSH configuration alias.");
    if (!clean(value.user, 255) || value.user.startsWith(QLatin1Char('-')) || value.user.contains(QLatin1Char('@'))
        || value.user.contains(QRegularExpression(QStringLiteral("\\s"))))
        return QObject::tr("Invalid SSH username.");
    const auto requestedLabel = options.value(QStringLiteral("display-hostname")).trimmed();
    value.displayHostname = SshDisplayHostname::label(requestedLabel);
    if (!requestedLabel.isEmpty() && value.displayHostname.isEmpty())
        return QObject::tr("Display hostname must be at most 64 characters without control characters.");
    bool portOk = false;
    value.port = options.value(QStringLiteral("port"), QStringLiteral("0")).toInt(&portOk);
    if (!portOk || value.port < 0 || value.port > 65535)
        return QObject::tr("SSH port must be 0 (SSH config) or between 1 and 65535.");
    value.protocol = options.value(QStringLiteral("protocol"), QStringLiteral("ssh2"));
    if (value.protocol != QStringLiteral("ssh2") && value.protocol != QStringLiteral("legacy2")
        && value.protocol != QStringLiteral("ssh1"))
        return QObject::tr("Unknown SSH protocol.");
    value.client = options.value(QStringLiteral("client")).trimmed();
    if (!clean(value.client) || (!value.client.isEmpty() && !QDir::isAbsolutePath(value.client))
        || (value.protocol == QStringLiteral("ssh1") && value.client.isEmpty()))
        return QObject::tr("SSH 1 requires an explicit absolute path to a compatible SSH client.");
    // Old auth values are accepted for compatibility but no longer force a method.
    value.keyFile = options.value(QStringLiteral("key-file")).trimmed();
    value.certificateFile = options.value(QStringLiteral("certificate-file")).trimmed();
    if (!clean(value.keyFile) || !clean(value.certificateFile))
        return QObject::tr("Invalid SSH key or certificate path.");
    if (value.protocol == QStringLiteral("ssh1") && !value.certificateFile.isEmpty())
        return QObject::tr("SSH1 does not support OpenSSH certificates.");
    value.terminalProfile = options.value(QStringLiteral("terminal-profile")).trimmed();
    if (!clean(value.terminalProfile, 256))
        return QObject::tr("Invalid terminal profile.");
    const auto flag = [&](const QString &key, bool defaultValue, bool &ok) {
        const auto value = options.value(key, defaultValue ? QStringLiteral("on") : QStringLiteral("off"));
        if (value != QStringLiteral("on") && value != QStringLiteral("off")) ok = false;
        return value == QStringLiteral("on");
    };
    bool validFlags = true;
    value.x11 = flag(QStringLiteral("x11"), false, validFlags);
    value.agent = flag(QStringLiteral("agent-forward"), false, validFlags);
    value.keepalive = flag(QStringLiteral("keepalive"), true, validFlags);
    value.legacySupport = flag(QStringLiteral("legacy-support"), false, validFlags);
    value.remoteTitles = flag(QStringLiteral("remote-titles"), false, validFlags);
    if (!validFlags)
        return QObject::tr("Invalid SSH toggle setting.");
    const auto problem = extraArguments(options.value(QStringLiteral("extra")), value.extra);
    if (!problem.isEmpty())
        return problem;
    out = value;
    return {};
}

inline QString executable(const Connection &value)
{
    if (value.client.isEmpty())
        return QStandardPaths::findExecutable(QStringLiteral("ssh"));
    const QFileInfo file(value.client);
    return file.isFile() && file.isExecutable() ? file.absoluteFilePath() : QString();
}

inline QString keyFilePath(QString path)
{
    if (path.startsWith(QStringLiteral("~/")))
        path = QDir::homePath() + path.mid(1);
    return path;
}

inline QStringList arguments(const Connection &value)
{
    QStringList args;
    // SSH2 is the default in current OpenSSH. For SSH1, only an explicitly
    // configured compatible client is ever used; do not silently downgrade.
    if (value.protocol == QStringLiteral("ssh1"))
        args << QStringLiteral("-1");
    // Explicit port supports legacy servers. A configured alias may still
    // specify HostName/ProxyJump etc. in ~/.ssh/config.
    if (value.port != 0)
        args << QStringLiteral("-p") << QString::number(value.port);
    if (!value.user.isEmpty())
        args << QStringLiteral("-l") << value.user;
    if (!value.keyFile.isEmpty())
        args << QStringLiteral("-i") << keyFilePath(value.keyFile);
    if (!value.certificateFile.isEmpty())
        args << QStringLiteral("-o") << (QStringLiteral("CertificateFile=") + keyFilePath(value.certificateFile));
    if (value.x11) args << QStringLiteral("-X");
    if (value.agent) args << QStringLiteral("-A");
    if (!value.keepalive)
        args << QStringLiteral("-o") << QStringLiteral("TCPKeepAlive=no");
    args.append(value.extra);
    if (value.legacySupport && value.protocol != QStringLiteral("ssh1")) {
        // Append compatibility algorithms to the client's defaults, never
        // change its configuration files or host-key verification. An
        // explicitly supplied -o setting always takes precedence.
        QSet<QString> explicitOptions;
        for (qsizetype i = 0; i + 1 < value.extra.size(); ++i) {
            if (value.extra.at(i) == QStringLiteral("-o"))
                explicitOptions.insert(value.extra.at(++i).section(QLatin1Char('='), 0, 0).toLower());
        }
        const auto appendUnlessExplicit = [&](const QString &key, const QString &algorithms) {
            if (!explicitOptions.contains(key.toLower()))
                args << QStringLiteral("-o") << (key + QStringLiteral("=+") + algorithms);
        };
        appendUnlessExplicit(QStringLiteral("HostKeyAlgorithms"), QStringLiteral("ssh-rsa"));
        if (!explicitOptions.contains(QStringLiteral("pubkeyacceptedalgorithms")))
            appendUnlessExplicit(QStringLiteral("PubkeyAcceptedKeyTypes"), QStringLiteral("ssh-rsa"));
        appendUnlessExplicit(QStringLiteral("KexAlgorithms"),
                            QStringLiteral("diffie-hellman-group14-sha1,diffie-hellman-group1-sha1"));
        appendUnlessExplicit(QStringLiteral("Ciphers"), QStringLiteral("aes128-cbc,3des-cbc"));
        appendUnlessExplicit(QStringLiteral("MACs"), QStringLiteral("hmac-sha1"));
    }
    args << QStringLiteral("--") << value.host;
    return args;
}

inline QString configDirectory()
{
    return QStandardPaths::writableLocation(QStandardPaths::ConfigLocation)
        + QStringLiteral("/qaketerm");
}

inline QString credentialKey(const Connection &value)
{
    const QDir dir(configDirectory());
    const QString scope = dir.canonicalPath().isEmpty() ? dir.absolutePath() : dir.canonicalPath();
    const QJsonArray fields{QStringLiteral("ssh-v1"), scope,
        value.protocol, value.host.toCaseFolded(), value.port, value.user};
    return QString::fromLatin1(QCryptographicHash::hash(
        QJsonDocument(fields).toJson(QJsonDocument::Compact), QCryptographicHash::Sha256).toHex());
}

inline QString credentialVariant(const QString &base, const QString &kind)
{
    return QString::fromLatin1(QCryptographicHash::hash(
        (base + QLatin1Char(':') + kind).toUtf8(), QCryptographicHash::Sha256).toHex());
}

inline bool validPassword(const QString &password)
{
    return !password.isEmpty() && password.toUtf8().size() <= 1024 && clean(password, 1024);
}

inline QString encode(const SessionProfileOptions &options)
{
    QJsonObject object;
    for (auto it = options.cbegin(); it != options.cend(); ++it)
        object.insert(it.key(), it.value());
    return QString::fromLatin1(QJsonDocument(object).toJson(QJsonDocument::Compact)
        .toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
}

inline bool decode(const QString &payload, SessionProfileOptions &options)
{
    if (payload.size() > 32768)
        return false;
    const auto decoded = QByteArray::fromBase64Encoding(payload.toLatin1(), QByteArray::Base64UrlEncoding
        | QByteArray::AbortOnBase64DecodingErrors);
    if (!decoded)
        return false;
    QJsonParseError error;
    const auto doc = QJsonDocument::fromJson(decoded.decoded, &error);
    if (error.error != QJsonParseError::NoError || !doc.isObject())
        return false;
    options.clear();
    const auto object = doc.object();
    for (auto it = object.begin(); it != object.end(); ++it) {
        if (!knownKeys().contains(it.key()) || !it.value().isString())
            return false;
        options.insert(it.key(), it.value().toString());
    }
    return true;
}

} // namespace SshOptions
