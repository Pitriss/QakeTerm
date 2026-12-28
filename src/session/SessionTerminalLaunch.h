#pragma once

#include <QStringList>
#include <QVariant>
#include <QWidget>

// Optional trusted-provider launch request. The core consumes the marker
// widget instead of showing it as a non-terminal session. No credentials in
// the request or on the child process command line.
namespace SessionTerminalLaunch {
inline constexpr auto marker = "qaketermTerminalLaunch";
inline void set(QWidget *widget, const QString &program, const QStringList &arguments,
                const QString &profile)
{
    widget->setProperty(marker, true);
    widget->setProperty("qaketermTerminalProgram", program);
    widget->setProperty("qaketermTerminalArguments", arguments);
    widget->setProperty("qaketermTerminalProfile", profile);
}
inline bool isRequest(const QWidget *widget)
{
    return widget && widget->property(marker).toBool();
}
}
