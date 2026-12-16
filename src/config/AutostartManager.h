#pragma once

#include <QString>

// Manages only QakeTerm's per-user XDG autostart entry. It never writes to
// system-wide autostart locations and refuses to replace unmanaged files.
class AutostartManager final
{
public:
    static QString entryPath(const QString &configHome = {});
    static bool isEnabled(const QString &configHome = {});
    static bool setEnabled(bool enabled,
                           const QString &executablePath,
                           const QString &configHome = {},
                           QString *error = nullptr);
};
