#include "ScrcpyApps.h"
#include "ScrcpyConnection.h"

#include <QDebug>

int main()
{
    const auto apps = parseScrcpyApps(
        "scrcpy 5.1 <https://github.com/Genymobile/scrcpy>\n"
        "[server] List of apps:\n"
        " * Android System UI              com.android.systemui\n"
        " - Firefox                        org.mozilla.firefox\n"
        " - An application name that is definitely longer than thirty characters\n"
        "                                  com.example.longname\n");

    if (apps.size() != 3
        || apps[0].name != QStringLiteral("Android System UI")
        || apps[0].packageName != QStringLiteral("com.android.systemui")
        || !apps[0].system
        || apps[1].name != QStringLiteral("Firefox")
        || apps[1].packageName != QStringLiteral("org.mozilla.firefox")
        || apps[1].system
        || apps[2].name != QStringLiteral("An application name that is definitely longer than thirty characters")
        || apps[2].packageName != QStringLiteral("com.example.longname")
        || !isScrcpyWirelessSerial(QStringLiteral("192.0.2.10:5555"))
        || !isScrcpyWirelessSerial(QStringLiteral("[2001:db8::1]:5555"))
        || !isScrcpyWirelessSerial(QStringLiteral("adb-ABC123-xyz._adb-tls-connect._tcp"))
        || isScrcpyWirelessSerial(QStringLiteral("USB123"))
        || isScrcpyWirelessSerial(QStringLiteral("emulator-5554"))
        || isScrcpyWirelessSerial(QStringLiteral("host:99999"))) {
        qCritical() << "Unexpected scrcpy app parsing or connection classification";
        return 1;
    }
    return 0;
}
