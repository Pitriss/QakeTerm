#pragma once

#include <QRegularExpression>
#include <QString>

inline bool isScrcpyWirelessSerial(const QString &serial)
{
    if (serial.contains(QStringLiteral("._adb-tls-connect._tcp"), Qt::CaseInsensitive))
        return true;

    static const QRegularExpression hostPort(
        QStringLiteral("^(?:\\[[0-9A-Fa-f:]+\\]|[^:[:space:]]+):([0-9]{1,5})$"));
    const auto match = hostPort.match(serial.trimmed());
    if (!match.hasMatch())
        return false;
    bool ok = false;
    const int port = match.captured(1).toInt(&ok);
    return ok && port > 0 && port <= 65535;
}
