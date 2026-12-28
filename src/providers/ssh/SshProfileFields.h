#pragma once

#include "../../session/SessionProfileUiProvider.h"
#include "SshOptions.h"

namespace SshProfileFields {
inline QList<SessionProfileField> fields()
{
    return {
        {QStringLiteral("host"), QObject::tr("Server"), {}, QObject::tr("server.example.com"), true},
        {QStringLiteral("user"), QObject::tr("Login"), {}, QObject::tr("Optional with SSH config"), false},
        {QStringLiteral("display-hostname"), QObject::tr("Display hostname"), {}, QObject::tr("Optional short hostname for tabs"), false},
        {QStringLiteral("port"), QObject::tr("Port"), QStringLiteral("0"), {}, true},
        {QStringLiteral("protocol"), QObject::tr("Protocol"), QStringLiteral("ssh2"), {}, true},
        {QStringLiteral("client"), QObject::tr("Custom SSH executable"), {}, QStringLiteral("/opt/openssh-legacy/bin/ssh"), false},
        {QStringLiteral("auth"), QObject::tr("Authentication"), QStringLiteral("default"), {}, false},
        {QStringLiteral("key-file"), QObject::tr("Private key path"), {}, QStringLiteral("~/.ssh/id_ed25519"), false},
        {QStringLiteral("certificate-file"), QObject::tr("SSH certificate"), {}, {}, false},
        {QStringLiteral("terminal-profile"), QObject::tr("Terminal profile"), {}, QObject::tr("Profile name or ID; blank = current default"), false},
        {QStringLiteral("extra"), QObject::tr("Additional SSH arguments"), {}, QStringLiteral("-o ConnectTimeout=10 -J jump-host"), false},
        {QStringLiteral("x11"), QObject::tr("X11 forwarding"), QStringLiteral("off"), {}, false},
        {QStringLiteral("agent-forward"), QObject::tr("Agent forwarding"), QStringLiteral("off"), {}, false},
        {QStringLiteral("keepalive"), QObject::tr("TCP keepalive"), QStringLiteral("on"), {}, false},
        {QStringLiteral("legacy-support"), QObject::tr("Legacy support (SSH 2)"), QStringLiteral("off"), {}, false},
        {QStringLiteral("remote-titles"), QObject::tr("Automatic remote titles (Bash)"), QStringLiteral("off"), {}, false}
    };
}
inline SessionProfileFieldHints hints()
{
    using Kind = SessionProfileFieldHint::Kind;
    SessionProfileFieldHints h;
    h.insert(QStringLiteral("port"), {Kind::Integer, {}, 0, 65535, QObject::tr("0 uses the port from SSH config or the SSH default.")});
    h.insert(QStringLiteral("protocol"), {Kind::Radio,
        {{QStringLiteral("ssh2"), QObject::tr("SSH 2")},
         {QStringLiteral("ssh1"), QObject::tr("SSH 1")}},
        0, 0, QObject::tr("SSH 1 requires a compatible custom SSH executable.")});
    h.insert(QStringLiteral("legacy-support"), {Kind::CheckBox, {}, 0, 0,
        QObject::tr("Append older SSH 2 algorithms for this connection. Additional SSH arguments override the preset.")});
    h.insert(QStringLiteral("remote-titles"), {Kind::CheckBox, {}, 0, 0,
        QObject::tr("Report remote directory and command in this SSH session without editing remote startup files. Uses a temporary Bash startup hook.")});
    h.insert(QStringLiteral("client"), {Kind::Text, {}, 0, 0, QObject::tr("Optional absolute path to the SSH client executable. Leave empty to use ssh from PATH.")});
    h.insert(QStringLiteral("key-file"), {Kind::Text, {}, 0, 0, QObject::tr("Optional private key path, for example ~/.ssh/id_ed25519.")});
    h.insert(QStringLiteral("certificate-file"), {Kind::Text, {}, 0, 0, QObject::tr("Optional OpenSSH certificate file.")});
    h.insert(QStringLiteral("extra"), {Kind::Text, {}, 0, 0, QObject::tr("Additional arguments, for example -o ConnectTimeout=10 -J jump-host.")});
    h.insert(QStringLiteral("x11"), {Kind::CheckBox, {}, 0, 0, QObject::tr("Enable X11 forwarding.")});
    h.insert(QStringLiteral("agent-forward"), {Kind::CheckBox, {}, 0, 0, QObject::tr("Forward the local SSH agent to the remote host.")});
    h.insert(QStringLiteral("keepalive"), {Kind::CheckBox, {}, 0, 0, QObject::tr("Enable TCP keepalive probes.")});
    return h;
}
}
