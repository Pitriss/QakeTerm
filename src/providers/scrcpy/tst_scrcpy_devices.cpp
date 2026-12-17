#include "ScrcpyDevices.h"

#include <QDebug>

int main()
{
    const auto devices = parseScrcpyDevices(
        "* daemon started successfully\r\nList of devices attached\r\n"
        "USB123 device product:test model:moto_g84_5G transport_id:1\r\n"
        "192.0.2.3:5555 device model:Android_Test\n"
        "NOAUTH unauthorized transport_id:2\n"
        "OFFLINE offline\n"
        "NOPERM no permissions (user is not in the plugdev group)\n\n");
    if (devices.size() != 5 || devices[0].serial != QStringLiteral("USB123")
        || devices[0].state != QStringLiteral("device")
        || devices[0].model != QStringLiteral("moto g84 5G")
        || devices[1].serial != QStringLiteral("192.0.2.3:5555")
        || devices[2].state != QStringLiteral("unauthorized")
        || devices[3].state != QStringLiteral("offline")
        || devices[4].state != QStringLiteral("no permissions")
        || !parseScrcpyDevices("List of devices attached\n\n").isEmpty()
        || !parseScrcpyDevices("adb: unexpected error\n").isEmpty()) {
        qCritical() << "Unexpected ADB device parsing result";
        return 1;
    }
    return 0;
}
