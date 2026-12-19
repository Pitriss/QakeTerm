#pragma once

#include "../../session/SessionProfileProvider.h"
#include "../../session/SessionProfileUiProvider.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QHostAddress>
#include <QAbstractSocket>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QUrl>

namespace VncOptions {
struct Connection {
    QString host;
    int port = 5900;
    bool passwordAuth = true;
    bool viewOnly = false;
    bool clipboard = false;
    bool fit = true;

    QString endpoint() const
    {
        return (host.contains(u':') ? QStringLiteral("[") + host + u']' : host)
            + u':' + QString::number(port);
    }
};
inline QString tr(const char *text) { return QCoreApplication::translate("VncOptions", text); }

inline QList<SessionProfileField> fields()
{
    return {
        {"host", tr("Host"), {}, tr("Hostname or IP address (without port)"), true},
        {"port", tr("TCP port"), "5900", tr("Actual TCP port; display :1 normally means 5901"), true},
        {"auth", tr("Authentication"), "password", {}, true},
        {"view-only", tr("View only"), "off", {}, false},
        {"clipboard", tr("Clipboard"), "off", {}, false},
        {"scale", tr("Display"), "fit", {}, true}
    };
}
inline SessionProfileFieldHints hints()
{
    using Kind = SessionProfileFieldHint::Kind;
    return {
        {"port", {Kind::Integer, {}, 1, 65535}},
        {"auth", {Kind::Radio, {{"password", tr("VNC password")}, {"none", tr("No authentication")}}, 0, 0,
            tr("Classic VNC is unencrypted. Use a trusted network or an SSH/VPN tunnel.")}},
        {"view-only", {Kind::CheckBox}},
        {"clipboard", {Kind::CheckBox, {}, 0, 0, tr("Enable explicit text clipboard transfers; disabled in view-only mode.")}},
        {"scale", {Kind::Radio, {{"fit", tr("Fit to window")}, {"original", tr("Original size (1:1)")}}}}
    };
}
inline QString parse(const SessionProfileOptions &options, Connection &out)
{
    Connection c;
    c.host = options.value("host").trimmed();
    if (c.host.startsWith(u'[') && c.host.endsWith(u']'))
        c.host = c.host.mid(1, c.host.size() - 2);
    QHostAddress address;
    if (address.setAddress(c.host)) {
        c.host = address.toString();
    } else {
        const auto ace = QUrl::toAce(c.host);
        static const QRegularExpression hostname(
            QStringLiteral("^(?=.{1,253}$)[A-Za-z0-9](?:[A-Za-z0-9-]{0,62})(?:\\.[A-Za-z0-9](?:[A-Za-z0-9-]{0,62}))*\\.?$"));
        if (!hostname.match(QString::fromLatin1(ace)).hasMatch())
            return tr("Enter a hostname or IP address, not a URI or host:port.");
        c.host = QString::fromLatin1(ace).toLower();
    }
    bool ok = false;
    c.port = options.value("port", "5900").toInt(&ok);
    if (!ok || c.port < 1 || c.port > 65535)
        return tr("TCP port must be between 1 and 65535.");
    const auto auth = options.value("auth", "password");
    if (auth != "password" && auth != "none")
        return tr("Choose a supported authentication mode.");
    c.passwordAuth = auth == "password";
    const auto mode = options.value("scale", "fit");
    if (mode != "fit" && mode != "original")
        return tr("Choose a supported display mode.");
    c.fit = mode == "fit";
    const auto readBool = [&](const char *key, bool &value) {
        const auto s = options.value(key, "off");
        value = s == "on";
        return value || s == "off";
    };
    if (!readBool("view-only", c.viewOnly) || !readBool("clipboard", c.clipboard))
        return tr("Invalid checkbox value.");
    out = c;
    return {};
}
inline bool validPassword(const QString &password)
{
    // Classic RFB VNC authentication uses at most eight password bytes.
    auto bytes = password.toUtf8();
    bool ok = !bytes.isEmpty() && bytes.size() <= 8;
    for (const auto ch : password)
        if (ch.category() == QChar::Other_Control)
            ok = false;
    bytes.fill('\0');
    return ok;
}
inline QString configurationScope()
{
    const QDir directory(QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) + "/qaketerm");
    const auto canonical = directory.canonicalPath();
    return canonical.isEmpty() ? directory.absolutePath() : canonical;
}
inline QString credentialKey(const Connection &c, const QString &scope = configurationScope())
{
    const QJsonArray fields{QStringLiteral("vnc-v1"), scope, c.host.toCaseFolded(), c.port};
    return QString::fromLatin1(QCryptographicHash::hash(
        QJsonDocument(fields).toJson(QJsonDocument::Compact), QCryptographicHash::Sha256).toHex());
}
} // namespace VncOptions
