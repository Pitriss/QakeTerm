#pragma once

#include "SessionProfileProvider.h"

// Optional extension for a transient credential editor. The widget is owned
// by the dialog and must never return credentials as SessionProfileOptions.
// First validate locally; after the profile file has been saved successfully,
// apply the explicitly requested credential-store changes. A failure is
// reported separately and does not roll back the already saved profile.
class SessionProfileCredentialsProvider
{
public:
    virtual ~SessionProfileCredentialsProvider() = default;
    virtual QWidget *createCredentialEditor(QWidget *parent) const = 0;
    virtual QString validateCredentialEditor(QWidget *editor) const = 0;
    virtual QString saveCredentialEditor(QWidget *editor,
        const SessionProfileOptions &options, QWidget *dialogParent) const = 0;
};

#define QAKETERM_SESSION_PROFILE_CREDENTIALS_PROVIDER_IID "io.github.pitriss.qaketerm.SessionProfileCredentialsProvider/1.0"
Q_DECLARE_INTERFACE(SessionProfileCredentialsProvider, QAKETERM_SESSION_PROFILE_CREDENTIALS_PROVIDER_IID)
