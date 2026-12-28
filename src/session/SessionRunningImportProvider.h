#pragma once

#include "SessionProfileProvider.h"

// Optional extension for importing a live connection. Only the current
// terminal's shell PID and foreground process group are supplied. The
// implementation must not terminate or interact with the live session.
struct SessionRunningImport
{
    SessionProfileOptions options;
    QString name;
    QString notice;
};

class SessionRunningImportProvider
{
public:
    virtual ~SessionRunningImportProvider() = default;
    virtual bool importRunning(int shellPid, int foregroundGroup, SessionRunningImport &result,
                               QString *error) const = 0;
};

#define QAKETERM_SESSION_RUNNING_IMPORT_PROVIDER_IID "io.github.pitriss.qaketerm.SessionRunningImportProvider/1.0"
Q_DECLARE_INTERFACE(SessionRunningImportProvider, QAKETERM_SESSION_RUNNING_IMPORT_PROVIDER_IID)
