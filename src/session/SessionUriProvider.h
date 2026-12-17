#pragma once

#include <QString>
#include <QStringList>
#include <QtPlugin>

class QWidget;

// Optional extension to the existing provider ABI. Old providers do not
// need to be rebuilt merely to support URI dispatch in the core.
class SessionUriProvider
{
public:
    virtual ~SessionUriProvider() = default;
    virtual QStringList uriSchemes() const = 0;
    virtual QWidget *createSessionFromUri(const QString &uri, QWidget *parent,
                                          QString *error) = 0;
};

#define QAKETERM_SESSION_URI_PROVIDER_IID "io.github.pitriss.qaketerm.SessionUriProvider/1.0"
Q_DECLARE_INTERFACE(SessionUriProvider, QAKETERM_SESSION_URI_PROVIDER_IID)
