#pragma once

#include "SessionProfileProvider.h"
#include "SessionProfileUiProvider.h"

// Optional custom form; existing provider interfaces and generic forms are unchanged.
// If the provider also implements the credentials interface, its credential
// operations receive the custom form widget, not a second password editor.
class SessionProfileFormProvider
{
public:
    virtual ~SessionProfileFormProvider() = default;
    virtual void setTerminalProfileChoices(const QList<SessionProfileChoice> &choices) = 0;
    virtual QWidget *createProfileForm(const SessionProfileOptions &options, QWidget *parent) const = 0;
    virtual SessionProfileOptions profileFormOptions(QWidget *form) const = 0;
};

#define QAKETERM_SESSION_PROFILE_FORM_PROVIDER_IID "io.github.pitriss.qaketerm.SessionProfileFormProvider/1.0"
Q_DECLARE_INTERFACE(SessionProfileFormProvider, QAKETERM_SESSION_PROFILE_FORM_PROVIDER_IID)
