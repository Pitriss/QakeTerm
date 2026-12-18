#include "RdpProfileFields.h"
#include "RdpOptions.h"
#include "../../session/SessionProfileFieldEditor.h"

#include <QApplication>
#include <QMap>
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
    QWidget parent;
    auto *form = new QFormLayout(&parent);
    QMap<QString, SessionProfileFieldEditor> editors;
    const auto hints = RdpProfileFields::hints();
    SessionProfileOptions saved{{QStringLiteral("host"), QStringLiteral("server.example.net")},
                                {QStringLiteral("user"), QStringLiteral("DOMAIN\\login")},
                                {QStringLiteral("port"), QStringLiteral("3390")},
                                {QStringLiteral("audio"), QStringLiteral("on")},
                                {QStringLiteral("certificate"), QStringLiteral("tofu")},
                                {QStringLiteral("keyboard"), QStringLiteral("0x00000405")}};
    for (const auto &field : RdpProfileFields::fields())
        editors.insert(field.key, addSessionProfileFieldEditor(form, field, hints.value(field.key),
            saved.value(field.key, field.defaultValue), &parent, true));
    auto *audio = qobject_cast<QCheckBox *>(editors.value(QStringLiteral("audio")).widget);
    auto *clipboard = qobject_cast<QCheckBox *>(editors.value(QStringLiteral("clipboard")).widget);
    auto *port = qobject_cast<QSpinBox *>(editors.value(QStringLiteral("port")).widget);
    auto *keyboard = qobject_cast<QComboBox *>(editors.value(QStringLiteral("keyboard")).widget);
    auto *group = editors.value(QStringLiteral("certificate")).widget->findChild<QButtonGroup *>();
    auto *user = qobject_cast<QLineEdit *>(editors.value(QStringLiteral("user")).widget);
    check(audio && audio->isChecked(), "saved audio checkbox");
    check(clipboard && !clipboard->isChecked(), "default clipboard checkbox");
    check(port && port->minimum() == 1 && port->maximum() == 65535 && port->value() == 3390, "port spinbox");
    check(keyboard && keyboard->isEditable() && keyboard->currentData().toString() == QStringLiteral("0x00000405"), "saved keyboard selection");
    check(group && group->buttons().size() == 2 && group->checkedId() == 1, "saved certificate radio choice");
    check(user && user->text() == QStringLiteral("DOMAIN\\login"), "qualified username retained in form");
    if (!audio || !clipboard || !port || !keyboard || !group || !user)
        return 1;
    audio->setChecked(false);
    clipboard->setChecked(true);
    group->button(0)->click();
    keyboard->setEditText(QStringLiteral("0x00000407"));
    port->setValue(3389);
    SessionProfileOptions options;
    for (auto it = editors.cbegin(); it != editors.cend(); ++it)
        options.insert(it.key(), it.value().value());
    RdpOptions::Connection connection;
    check(RdpOptions::parse(options, connection).isEmpty(), "form values pass RDP validation");
    check(!connection.audio && connection.clipboard && connection.port == 3389
        && connection.certificate == QStringLiteral("deny")
        && connection.keyboard == QStringLiteral("0x00000407")
        && connection.user == QStringLiteral("login") && connection.domain == QStringLiteral("DOMAIN"), "edited controls and normalized login round trip");
    keyboard->setCurrentIndex(0);
    check(editors.value(QStringLiteral("keyboard")).value().isEmpty(), "automatic keyboard selection serializes empty value");
    // Existing providers without the optional UI extension still get a plain text editor.
    const SessionProfileField legacy{QStringLiteral("serial"), QStringLiteral("ADB serial"), {}, {}, true};
    const auto fallback = makeSessionProfileFieldEditor(legacy, {}, QStringLiteral("ABC123"), &parent);
    check(qobject_cast<QLineEdit *>(fallback.widget) && fallback.value() == QStringLiteral("ABC123"), "legacy provider editor unchanged");
    return failures ? 1 : 0;
}
