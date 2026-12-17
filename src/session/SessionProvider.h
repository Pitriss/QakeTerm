#pragma once

#include <QString>
#include <QtPlugin>

class QWidget;

// ABI v1. A provider is an optional, trusted Qt plugin. The core owns each
// returned session widget; the plugin remains loaded for the process lifetime.
class SessionProvider
{
public:
    virtual ~SessionProvider() = default;
    virtual QString id() const = 0;
    virtual QString displayName() const = 0;

    // Return a new ordinary QWidget on the GUI thread. Set its windowTitle to
    // the automatic tab title (never include credentials or session tickets).
    // A null return with an empty error denotes user cancellation. The widget
    // must not delete itself or its parent. Its closeEvent may refuse closure;
    // its destructor must also clean up owned resources on forced shutdown.
    virtual QWidget *createSession(QWidget *parent, QString *error) = 0;
};

#define QAKETERM_SESSION_PROVIDER_IID "io.github.pitriss.qaketerm.SessionProvider/1.0"
Q_DECLARE_INTERFACE(SessionProvider, QAKETERM_SESSION_PROVIDER_IID)
