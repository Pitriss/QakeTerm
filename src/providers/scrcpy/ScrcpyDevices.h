#pragma once

#include <QByteArray>
#include <QList>
#include <QRegularExpression>
#include <QString>
#include <QStringList>

struct ScrcpyDevice
{
    QString serial;
    QString state;
    QString model;
};

inline QList<ScrcpyDevice> parseScrcpyDevices(const QByteArray &output)
{
    QList<ScrcpyDevice> devices;
    bool headerSeen = false;
    const QRegularExpression whitespace(QStringLiteral("\\s+"));
    const auto lines = QString::fromUtf8(output).split(QLatin1Char('\n'));
    for (const QString &raw : lines) {
        const QString line = raw.trimmed();
        if (line == QStringLiteral("List of devices attached")) {
            headerSeen = true;
            continue;
        }
        if (!headerSeen || line.isEmpty() || line.startsWith(QLatin1Char('*'))) {
            continue;
        }
        const QStringList fields = line.split(whitespace, Qt::SkipEmptyParts);
        if (fields.size() < 2) {
            continue;
        }
        ScrcpyDevice device{fields[0], fields[1], {}};
        if (device.state == QStringLiteral("no") && fields.size() >= 3
            && fields[2] == QStringLiteral("permissions")) {
            device.state = QStringLiteral("no permissions");
        }
        for (const QString &field : fields) {
            if (field.startsWith(QStringLiteral("model:"))) {
                device.model = field.mid(6).replace(QLatin1Char('_'), QLatin1Char(' '));
                break;
            }
        }
        devices.append(device);
    }
    return devices;
}
