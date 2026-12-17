#pragma once

#include <QList>
#include <QMap>
#include <QString>
#include <QtPlugin>

class QWidget;

struct SessionProfileField
{
    QString key;
    QString label;
    QString defaultValue;
    QString placeholder;
    bool required = false;
};

// Optional extension: only durable, non-secret settings belong in profiles.
// Passwords, private keys, live window IDs and short-lived URI tickets must
// not be returned as fields or included in saved settings. Credential-store
// references may be introduced separately by providers in a later version.
using SessionProfileOptions = QMap<QString, QString>;

class SessionProfileProvider
{
public:
    virtual ~SessionProfileProvider() = default;
    virtual QList<SessionProfileField> profileFields() const = 0;
    virtual QString validateProfile(const SessionProfileOptions &options) const = 0;
    virtual QWidget *createSessionFromProfile(const SessionProfileOptions &options,
                                              QWidget *parent, QString *error) = 0;
};

#define QAKETERM_SESSION_PROFILE_PROVIDER_IID "io.github.pitriss.qaketerm.SessionProfileProvider/1.0"
Q_DECLARE_INTERFACE(SessionProfileProvider, QAKETERM_SESSION_PROFILE_PROVIDER_IID)
