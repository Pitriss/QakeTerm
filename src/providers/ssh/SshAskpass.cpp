#include "SshOptions.h"
#include "../../session/SessionSecretStore.h"

#include <QApplication>
#include <QDialog>
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QVBoxLayout>
#include <cstdio>

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    if (app.arguments().size() != 2)
        return 1;
    const auto prompt = app.arguments().at(1);
    const auto hint = qEnvironmentVariable("SSH_ASKPASS_PROMPT");
    if (hint == QStringLiteral("none")) {
        QMessageBox notice;
        notice.setWindowTitle(QObject::tr("SSH"));
        notice.setTextFormat(Qt::PlainText);
        notice.setText(prompt);
        notice.exec();
        return 0;
    }
    // Never send a stored password to a yes/no verification request (host
    // key changes, agent confirmation, etc.) or an unrecognized prompt.
    if (hint == QStringLiteral("confirm")) {
        QMessageBox question;
        question.setWindowTitle(QObject::tr("SSH confirmation"));
        question.setTextFormat(Qt::PlainText);
        question.setText(prompt);
        question.setStandardButtons(QMessageBox::Yes | QMessageBox::No);
        question.setDefaultButton(QMessageBox::No);
        if (question.exec() != QMessageBox::Yes)
            return 1;
        std::fputs("yes\n", stdout);
        return std::fflush(stdout) == 0 ? 0 : 1;
    }

    QString password;
    const auto key = qEnvironmentVariable("QAKETERM_SSH_CREDENTIAL_KEY");
    const auto expected = qEnvironmentVariable("QAKETERM_SSH_PASSWORD_PROMPT");
    const QRegularExpression hash(QStringLiteral("^[0-9a-f]{64}$"));
    const bool loginPrompt = !expected.isEmpty() && prompt.trimmed() == expected.trimmed();
    const bool interactivePasswordPrompt = prompt.trimmed().compare(QStringLiteral("Password:"), Qt::CaseInsensitive) == 0;
    const QRegularExpression keyPromptPattern(QStringLiteral("^Enter passphrase for key '.+':$"));
    const bool keyPrompt = keyPromptPattern.match(prompt.trimmed()).hasMatch();
    const bool canRemember = (loginPrompt || interactivePasswordPrompt || keyPrompt) && hash.match(key).hasMatch()
        && SessionSecretStore::available();
    const auto specific = SshOptions::credentialVariant(key,
        keyPrompt ? QStringLiteral("key") : QStringLiteral("login"));
    bool generic = false;
    if (canRemember) {
        // A newly entered general secret is unclassified. Let the user
        // confirm its first use rather than blindly sending a key passphrase
        // to a server. Subsequent exact login prompts can use a classified
        // login secret. Key prompts are always confirmed: SSH_ASKPASS cannot
        // distinguish a local key prompt from a spoofed interactive prompt.
        password = SessionSecretStore::lookup(key, nullptr);
        generic = SshOptions::validPassword(password);
        if (!generic) {
            SessionSecretStore::wipe(password);
            password = SessionSecretStore::lookup(specific, nullptr);
        }
        if (!SshOptions::validPassword(password))
            SessionSecretStore::wipe(password);
    }
    if (password.isEmpty() || generic || !loginPrompt) {
        QDialog dialog;
        dialog.setWindowTitle(QObject::tr("SSH password"));
        auto *layout = new QVBoxLayout(&dialog);
        auto *label = new QLabel(prompt, &dialog);
        label->setTextFormat(Qt::PlainText);
        label->setWordWrap(true);
        layout->addWidget(label);
        auto *edit = new QLineEdit(&dialog);
        edit->setEchoMode(QLineEdit::Password);
        edit->setMaxLength(1024);
        edit->setText(password);
        SessionSecretStore::wipe(password);
        layout->addWidget(edit);
        auto *remember = new QCheckBox(QObject::tr("Remember password for this prompt"), &dialog);
        remember->setChecked(generic || !edit->text().isEmpty());
        remember->setVisible(canRemember);
        layout->addWidget(remember);
        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
        layout->addWidget(buttons);
        QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
        QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        edit->setFocus();
        edit->selectAll();
        if (dialog.exec() != QDialog::Accepted) {
            edit->clear();
            return 1;
        }
        password = edit->text();
        edit->clear();
        if (canRemember && remember->isChecked() && SshOptions::validPassword(password)) {
            const auto label = (keyPrompt ? QObject::tr("QakeTerm SSH key passphrase: ") : QObject::tr("QakeTerm SSH login: "))
                + qEnvironmentVariable("QAKETERM_SSH_ENDPOINT");
            if (SessionSecretStore::store(specific, label, password, nullptr)) {
                if (generic && !SessionSecretStore::clear(key, nullptr))
                    QMessageBox::warning(nullptr, QObject::tr("SSH password"), QObject::tr("Password remembered, but the original entry could not be removed."));
            } else {
                QMessageBox::warning(nullptr, QObject::tr("SSH password"), QObject::tr("Could not remember the password. Connecting without saving it."));
            }
        }
    }
    if (!SshOptions::validPassword(password)) {
        SessionSecretStore::wipe(password);
        return 1;
    }
    QByteArray bytes = password.toUtf8();
    SessionSecretStore::wipe(password);
    const bool ok = std::fwrite(bytes.constData(), 1, size_t(bytes.size()), stdout) == size_t(bytes.size())
        && std::fputc('\n', stdout) != EOF && std::fflush(stdout) == 0;
    SessionSecretStore::wipe(bytes);
    return ok ? 0 : 1;
}
