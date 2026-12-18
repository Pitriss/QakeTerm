#pragma once

#include <QList>
#include <QMap>
#include <QString>
#include <QtPlugin>

struct SessionProfileChoice
{
    QString value;
    QString label;
};

struct SessionProfileFieldHint
{
    enum class Kind { Text, CheckBox, Radio, Integer, EditableChoice };
    Kind kind = Kind::Text;
    QList<SessionProfileChoice> choices;
    int minimum = 0;
    int maximum = 65535;
    QString helpText;
};

using SessionProfileFieldHints = QMap<QString, SessionProfileFieldHint>;

// Optional UI extension. Keep SessionProfileProvider/1.0 and its field
// structure unchanged so that existing binary modules remain usable.
class SessionProfileUiProvider
{
public:
    virtual ~SessionProfileUiProvider() = default;
    virtual SessionProfileFieldHints profileFieldHints() const = 0;
};

#define QAKETERM_SESSION_PROFILE_UI_PROVIDER_IID "io.github.pitriss.qaketerm.SessionProfileUiProvider/1.0"
Q_DECLARE_INTERFACE(SessionProfileUiProvider, QAKETERM_SESSION_PROFILE_UI_PROVIDER_IID)
