#pragma once

#include "RdpOptions.h"
#include "../../session/SessionSecretStore.h"

#include <QCheckBox>
#include <QCryptographicHash>
#include <QDir>
#include <QFormLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLineEdit>

namespace RdpCredentials {

inline QString configurationScope()
{
    const QDir directory(QStandardPaths::writableLocation(QStandardPaths::ConfigLocation)
                         + QStringLiteral("/qaketerm"));
    const auto canonical = directory.canonicalPath();
    return canonical.isEmpty() ? directory.absolutePath() : canonical;
}

inline QString key(const RdpOptions::Connection &connection, const QString &scope)
{
    // The existing non-secret profile identity is the reference. Scope it to
    // the configuration directory; normalize domain-qualified logins via parse().
    const QJsonArray fields{QStringLiteral("rdp-v1"), scope,
        connection.host.toCaseFolded(), connection.port,
        connection.domain.toCaseFolded(), connection.user};
    return QString::fromLatin1(QCryptographicHash::hash(
        QJsonDocument(fields).toJson(QJsonDocument::Compact), QCryptographicHash::Sha256).toHex());
}

inline QString key(const RdpOptions::Connection &connection)
{
    return key(connection, configurationScope());
}

inline bool store(const RdpOptions::Connection &connection, const QString &password, QWidget *parent)
{
    if (!RdpOptions::validPassword(password))
        return false;
    const QString login = connection.domain.isEmpty() ? connection.user
        : connection.domain + QLatin1Char('\\') + connection.user;
    return SessionSecretStore::store(key(connection),
        QStringLiteral("QakeTerm RDP: ") + login + QStringLiteral(" @ ") + connection.endpoint(),
        password, parent);
}

inline QString lookup(const RdpOptions::Connection &connection, QWidget *parent)
{
    QString password = SessionSecretStore::lookup(key(connection), parent);
    if (!RdpOptions::validPassword(password))
        SessionSecretStore::wipe(password);
    return password;
}

inline QString storageError()
{
    return QObject::tr("The password store did not complete the request. Start and unlock a Secret Service provider (for example KeePassXC). secret-tool is optional; no plaintext file fallback is used.");
}

// Transient controls only: no password field is declared in RdpProfileFields.
class Editor final : public QWidget
{
public:
    Editor(bool profile, QWidget *parent, bool passwordRequired = false) : QWidget(parent), profile_(profile)
    {
        auto *form = new QFormLayout(this);
        form->setContentsMargins(0, 0, 0, 0);
        password_ = new QLineEdit(this);
        password_->setObjectName(QStringLiteral("rdpPassword"));
        password_->setEchoMode(QLineEdit::Password);
        password_->setMaxLength(1024);
        password_->setPlaceholderText(profile ? tr("Leave empty to keep stored password")
            : (passwordRequired ? tr("Password required") : tr("Leave empty to use a stored password")));
        form->addRow(tr("Password:"), password_);
        remember_ = new QCheckBox(tr("Remember password"), this);
        remember_->setObjectName(QStringLiteral("rdpRememberPassword"));
        remember_->setToolTip(tr("Store the entered password using Secret Service, never in the profile."));
        form->addRow(QString(), remember_);
        if (profile_) {
            forget_ = new QCheckBox(tr("Remove stored password on Save"), this);
            forget_->setObjectName(QStringLiteral("rdpForgetPassword"));
            form->addRow(QString(), forget_);
        }
        auto *note = new QLabel(profile_
            ? tr("A blank password keeps the existing credential. To save a new one, enter it and select Remember password. The credential is shared by profiles for the same host, port and account.")
            : (passwordRequired
                ? tr("Remember password saves the entered password for future connections.")
                : tr("Leave the password empty to try the password store or be prompted. Remember password saves a newly entered password in the system password store.")), this);
        note->setWordWrap(true);
        note->setTextFormat(Qt::PlainText);
        form->addRow(note);
        if (!SessionSecretStore::available()) {
            remember_->setEnabled(false);
            if (forget_)
                forget_->setEnabled(false);
            auto *missing = new QLabel(tr("Secret Service is unavailable. Start KeePassXC and enable its Secret Service integration."), this);
            missing->setWordWrap(true);
            form->addRow(missing);
        }
    }

    ~Editor() override { password_->clear(); }
    QLineEdit *passwordField() const { return password_; }
    bool remember() const { return remember_->isChecked(); }
    bool forget() const { return forget_ && forget_->isChecked(); }
    QString takePassword()
    {
        QString result = password_->text();
        password_->clear();
        return result;
    }
    QString validate() const
    {
        QString password = password_->text();
        const bool empty = password.isEmpty();
        const bool valid = empty || RdpOptions::validPassword(password);
        SessionSecretStore::wipe(password);
        if (!valid)
            return tr("The password must not contain line breaks or control characters and must be at most 1024 UTF-8 bytes.");
        if (forget() && (!empty || remember()))
            return tr("Choose either to remove the stored password or to save a new password.");
        if (remember() && empty)
            return tr("Enter a password to remember, or uncheck Remember password to keep any existing credential.");
        if (profile_ && !empty && !remember())
            return tr("Enable Remember password to store the entered password, or clear the password field.");
        if ((forget() || (!empty && remember())) && !SessionSecretStore::available())
            return tr("Start and unlock a Secret Service provider such as KeePassXC.");
        return {};
    }

private:
    bool profile_;
    QLineEdit *password_ = nullptr;
    QCheckBox *remember_ = nullptr;
    QCheckBox *forget_ = nullptr;
};

} // namespace RdpCredentials
