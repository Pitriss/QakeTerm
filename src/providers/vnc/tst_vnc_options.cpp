#include "VncOptions.h"
#include "VncInput.h"
#include "../../session/SessionProfileFieldEditor.h"
#include <QApplication>
#include <QCheckBox>
#include <QSpinBox>
#include <cstdio>

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    int failures = 0;
    auto check = [&](bool ok, const char *description) {
        if (!ok) {
            std::fprintf(stderr, "FAIL: %s\n", description);
            ++failures;
        }
    };
    using namespace VncOptions;
    Connection c;
    check(parse({{"host", "Example.COM"}}, c).isEmpty(), "default connection");
    check(c.host == "example.com" && c.port == 5900 && c.fit && c.passwordAuth
        && !c.viewOnly && !c.clipboard, "defaults");
    auto key = credentialKey(c, "/config");
    check(parse({{"host", "example.com"}, {"view-only", "on"}, {"scale", "original"}}, c).isEmpty()
        && c.viewOnly && !c.fit && key == credentialKey(c, "/config"), "nonsecret preferences don't change credential key");
    check(credentialKey(c, "/other") != key, "configuration scope separation");
    check(parse({{"host", "[::1]"}, {"port", "5901"}, {"auth", "none"}}, c).isEmpty()
        && c.endpoint() == "[::1]:5901" && !c.passwordAuth && credentialKey(c, "/config") != key, "IPv6 endpoint");
    check(!parse({{"host", "vnc://user:secret@example.com"}}, c).isEmpty(), "reject URI");
    check(!parse({{"host", "host:5901"}}, c).isEmpty(), "reject inline port");
    check(!parse({{"host", "host"}, {"port", "0"}}, c).isEmpty(), "reject invalid port");
    check(!parse({{"host", "host"}, {"auth", "tls"}}, c).isEmpty(), "reject unsupported auth");
    check(!parse({{"host", "host"}, {"clipboard", "maybe"}}, c).isEmpty(), "reject invalid boolean");
    check(validPassword("12345678") && !validPassword("123456789") && !validPassword("a\nb"), "password limits");
    check(!validPassword(QString(5, QChar(0x010d))), "UTF-8 byte limit");
    QWidget parent;
    const auto allHints = hints();
    const QRegularExpression savedKeyPattern(QStringLiteral("^[a-z][a-z0-9._-]{0,63}$"));
    for (const auto &field : fields()) {
        check(savedKeyPattern.match(field.key).hasMatch(), "profile key is valid for connections.json");
        auto editor = makeSessionProfileFieldEditor(field, allHints.value(field.key), field.defaultValue, &parent);
        check(editor.value() == field.defaultValue, "default editor roundtrip");
        check(field.key != "password", "password is not a profile field");
        if (field.key == "view-only" || field.key == "clipboard")
            check(qobject_cast<QCheckBox *>(editor.widget) != nullptr, "boolean uses checkbox");
        if (field.key == "port")
            check(qobject_cast<QSpinBox *>(editor.widget) != nullptr, "port uses spin box");
    }
    const auto area = VncInput::imageRect({100,100}, {200,100}, true);
    check(area == QRect(0,25,100,50), "aspect ratio letterboxing");
    check(VncInput::remotePoint({50,50},area,{200,100}) == QPoint(100,50), "scaled coordinates");
    check(VncInput::remotePoint({1000,-100},area,{200,100}) == QPoint(199,0), "coordinate clamping");
    check(VncInput::mouseMask(Qt::LeftButton | Qt::RightButton) == 5, "mouse mask");
    check(VncInput::keysym(QKeyEvent(QEvent::KeyPress, Qt::Key_A, Qt::ControlModifier, QString(QChar(1)))) == 'a', "Ctrl+A");
    check(VncInput::keysym(QKeyEvent(QEvent::KeyPress, Qt::Key_unknown, Qt::NoModifier, QString(QChar(0x010d)))) == 0x0100010d, "Unicode Czech keysym");
    check(VncInput::keysym(QKeyEvent(QEvent::KeyPress, Qt::Key_F12, Qt::NoModifier)) == XK_F12, "function key");
    return failures ? 1 : 0;
}
