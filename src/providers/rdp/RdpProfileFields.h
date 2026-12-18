#pragma once

#include "../../session/SessionProfileProvider.h"
#include "../../session/SessionProfileUiProvider.h"
#include <QObject>

namespace RdpProfileFields {

inline QList<SessionProfileField> fields()
{
    return {
        {QStringLiteral("host"), QObject::tr("Host"), {}, QObject::tr("server.example.net or IP address"), true},
        {QStringLiteral("port"), QObject::tr("Port"), QStringLiteral("3389"), {}, true},
        {QStringLiteral("user"), QObject::tr("Username"), {}, QObject::tr("login, DOMAIN\\login or login@domain"), true},
        {QStringLiteral("domain"), QObject::tr("Domain (optional)"), {}, QObject::tr("Optional, for a plain username"), false},
        {QStringLiteral("keyboard"), QObject::tr("Keyboard layout"), {}, QObject::tr("Select a layout or enter a custom hexadecimal ID"), false},
        {QStringLiteral("certificate"), QObject::tr("Certificate policy"), QStringLiteral("deny"), QObject::tr("Strict verification is recommended. TOFU accepts the first certificate without verification."), false},
        {QStringLiteral("audio"), QObject::tr("Local audio"), QStringLiteral("off"), QObject::tr("Play remote audio on this computer"), false},
        {QStringLiteral("clipboard"), QObject::tr("Clipboard sharing"), QStringLiteral("off"), QObject::tr("Share the clipboard with the remote desktop"), false}
    };
}

inline SessionProfileFieldHints hints()
{
    using Kind = SessionProfileFieldHint::Kind;
    return {
        {QStringLiteral("port"), {Kind::Integer, {}, 1, 65535}},
        {QStringLiteral("domain"), {Kind::Text, {}, 0, 65535,
            QObject::tr("Use DOMAIN\\login or login@domain with Domain left empty, or enter a plain username and a separate domain.")}},
        {QStringLiteral("keyboard"), {Kind::EditableChoice, {
            {QString(), QObject::tr("Automatic")},
            {QStringLiteral("0x00000405"), QObject::tr("Czech (cs-CZ)")},
            {QStringLiteral("0x00000409"), QObject::tr("English (US)")}}}},
        {QStringLiteral("certificate"), {Kind::Radio, {
            {QStringLiteral("deny"), QObject::tr("Strict verification (recommended)")},
            {QStringLiteral("tofu"), QObject::tr("Trust on first use (TOFU)")}}}},
        {QStringLiteral("audio"), {Kind::CheckBox}},
        {QStringLiteral("clipboard"), {Kind::CheckBox}}
    };
}

} // namespace RdpProfileFields
