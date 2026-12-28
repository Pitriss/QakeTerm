#include "SshOptions.h"
#include "SshRunningImport.h"
#include "SshProfileFields.h"
#include "../../session/SessionProvider.h"
#include "../../session/SessionProfileCredentialsProvider.h"
#include "../../session/SessionProfileFieldEditor.h"
#include "../../session/SessionProfileFormProvider.h"
#include "../../session/SessionQuickSave.h"
#include "../../session/SessionSecretStore.h"
#include "../../session/SessionTerminalLaunch.h"

#include <QCheckBox>
#include <QCoreApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileInfo>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QHash>
#include <QPushButton>
#include <QComboBox>
#include <QSpinBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QScrollArea>
#include <QVBoxLayout>

namespace {

QString cliPath()
{
    const auto installed = QFileInfo(QStringLiteral(QAKETERM_SSH_CLI_PATH));
    const QFileInfo alongside(QDir(QCoreApplication::applicationDirPath())
        .filePath(QStringLiteral("../bin/qts-cli")));
    for (const auto &candidate : {alongside, installed}) {
        if (candidate.isFile() && candidate.isExecutable())
            return candidate.absoluteFilePath();
    }
    return {};
}

// SSH keeps field help on hover, not in extra rows of the forms.
void setFieldHelp(QFormLayout *form, QWidget *field, const QString &help)
{
    if (help.isEmpty())
        return;
    field->setToolTip(help);
    if (auto *label = form->labelForField(field))
        label->setToolTip(help);
    for (auto *child : field->findChildren<QWidget *>())
        child->setToolTip(help);
}

class SshForm final : public QWidget
{
public:
    SshForm(const SessionProfileOptions &options, const QList<SessionProfileChoice> &choices, QWidget *parent)
        : QWidget(parent), advanced_(options)
    {
        auto *form = new QFormLayout(this);
        form->setContentsMargins(0, 0, 0, 0);
        host_ = new QLineEdit(options.value(QStringLiteral("host")), this);
        user_ = new QLineEdit(options.value(QStringLiteral("user")), this);
        host_->setMaxLength(512);
        user_->setMaxLength(255);
        form->addRow(tr("Server:"), host_);
        form->addRow(tr("Login:"), user_);
        setFieldHelp(form, host_, tr("Hostname, IP address or user@server."));
        setFieldHelp(form, user_, tr("Optional; leave empty to use SSH configuration."));
        displayHostname_ = new QLineEdit(options.value(QStringLiteral("display-hostname")), this);
        displayHostname_->setMaxLength(64);
        form->addRow(tr("Display hostname:"), displayHostname_);
        setFieldHelp(form, displayHostname_, tr("Optional short name for tab titles. Does not change the SSH destination."));
        connect(host_, &QLineEdit::editingFinished, this, [this] {
            const QString text = host_->text().trimmed();
            const auto at = text.indexOf(QLatin1Char('@'));
            if (at > 0 && at == text.lastIndexOf(QLatin1Char('@')) && at < text.size() - 1
                && (user_->text().trimmed().isEmpty() || user_->text().trimmed() == text.left(at))) {
                user_->setText(text.left(at));
                host_->setText(text.mid(at + 1));
            }
        });
        port_ = new QSpinBox(this);
        port_->setRange(0, 65535);
        port_->setSpecialValueText(tr("Auto"));
        port_->setValue(options.value(QStringLiteral("port"), QStringLiteral("0")).toInt());
        form->addRow(tr("Port:"), port_);
        setFieldHelp(form, port_, tr("Auto uses the port from SSH configuration or the SSH default (22)."));
        password_ = new QLineEdit(this);
        password_->setEchoMode(QLineEdit::Password);
        password_->setMaxLength(1024);
        form->addRow(tr("Password:"), password_);
        setFieldHelp(form, password_, tr("Leave empty to keep the saved secret or prompt when connecting."));
        remember_ = new QCheckBox(tr("Remember password"), this);
        forget_ = new QCheckBox(tr("Forget saved passwords"), this);
        form->addRow(remember_);
        form->addRow(forget_);
        remember_->setToolTip(tr("Store the password or key passphrase in the system credential store, separately from connections.json."));
        forget_->setToolTip(tr("Remove stored login passwords and private-key passphrases for this connection."));
        const bool available = SessionSecretStore::available();
        remember_->setChecked(available);
        remember_->setEnabled(available);
        forget_->setEnabled(available);
        password_->setEnabled(available);
        if (!available) {
            const auto reason = tr("Password storage unavailable; SSH will prompt.");
            setFieldHelp(form, password_, reason);
            remember_->setToolTip(reason);
            forget_->setToolTip(reason);
        }
        connect(forget_, &QCheckBox::toggled, this, [this](bool forget) {
            password_->setEnabled(!forget);
            remember_->setEnabled(!forget);
            if (forget) {
                password_->clear();
                remember_->setChecked(false);
            }
        });
        profile_ = new QComboBox(this);
        profile_->addItem(tr("Current terminal profile"), QString());
        const auto saved = options.value(QStringLiteral("terminal-profile"));
        int selected = saved.isEmpty() ? 0 : -1;
        for (const auto &choice : choices) {
            profile_->addItem(choice.label, choice.value);
            if (choice.value == saved || (selected < 0 && choice.label == saved))
                selected = profile_->count() - 1;
        }
        if (selected < 0) {
            profile_->addItem(tr("Unavailable profile: %1").arg(saved), saved);
            selected = profile_->count() - 1;
        }
        profile_->setCurrentIndex(selected);
        form->addRow(tr("Terminal profile:"), profile_);
        setFieldHelp(form, profile_, tr("Choose a terminal profile for new SSH tabs."));
        auto *advancedButton = new QPushButton(tr("Advanced SSH options..."), this);
        form->addRow(advancedButton);
        connect(advancedButton, &QPushButton::clicked, this, [this] { editAdvanced(); });
        // Do not retain obsolete forced authentication. Keep the legacy2 value
        // until edited, to preserve its existing credential lookup.
        advanced_.remove(QStringLiteral("auth"));
    }

    ~SshForm() override { password_->clear(); }

    SessionProfileOptions options() const
    {
        auto result = advanced_;
        result.insert(QStringLiteral("host"), host_->text().trimmed());
        result.insert(QStringLiteral("user"), user_->text().trimmed());
        result.insert(QStringLiteral("display-hostname"), displayHostname_->text().trimmed());
        result.insert(QStringLiteral("port"), QString::number(port_->value()));
        result.insert(QStringLiteral("terminal-profile"), profile_->currentData().toString());
        if (!result.contains(QStringLiteral("protocol")))
            result.insert(QStringLiteral("protocol"), QStringLiteral("ssh2"));
        SshOptions::Connection connection;
        if (SshOptions::parse(result, connection).isEmpty()) {
            result[QStringLiteral("host")] = connection.host;
            result[QStringLiteral("user")] = connection.user;
        }
        return result;
    }

    QString validate() const
    {
        QString value = password_->text();
        const bool empty = value.isEmpty();
        const bool valid = empty || SshOptions::validPassword(value);
        SessionSecretStore::wipe(value);
        if (!valid)
            return tr("Password contains unsupported control characters or is too long.");
        if (!empty && !remember_->isChecked())
            return tr("To enter a password without saving it, leave this field empty. SSH will prompt when connecting.");
        return {};
    }

    QString save(const SessionProfileOptions &options, QWidget *parent)
    {
        const auto invalid = validate();
        if (!invalid.isEmpty())
            return invalid;
        SshOptions::Connection connection;
        const auto problem = SshOptions::parse(options, connection);
        if (!problem.isEmpty())
            return problem;
        const auto key = SshOptions::credentialKey(connection);
        auto clearIfPresent = [parent](const QString &scope) {
            // Native deletion is idempotent and can distinguish an absent
            // item from a failed Secret Service request.
            return SessionSecretStore::nativeAvailable()
                ? SessionSecretStore::nativeClear(scope)
                : SessionSecretStore::clear(scope, parent);
        };
        auto clearVariants = [&] {
            const bool login = clearIfPresent(SshOptions::credentialVariant(key, QStringLiteral("login")));
            const bool passphrase = clearIfPresent(SshOptions::credentialVariant(key, QStringLiteral("key")));
            return login && passphrase;
        };
        if (forget_->isChecked()) {
            const bool base = clearIfPresent(key);
            const bool variants = clearVariants();
            return base && variants ? QString() : tr("Could not remove all saved SSH credentials.");
        }
        if (password_->text().isEmpty())
            return {};
        QString value = password_->text();
        const bool ok = SessionSecretStore::store(key, QStringLiteral("QakeTerm SSH: ") + connection.endpoint(), value, parent);
        SessionSecretStore::wipe(value);
        if (!ok)
            return tr("Could not store the SSH password.");
        password_->clear();
        // An explicitly replaced general password takes precedence over old
        // prompt-specific credentials. Leave an empty edit unchanged.
        if (!clearVariants())
            return tr("Password saved, but old prompt-specific credentials could not be removed.");
        return {};
    }

private:
    void editAdvanced()
    {
        QDialog dialog(this);
        dialog.setWindowTitle(tr("Advanced SSH options"));
        dialog.setMinimumWidth(480);
        auto *layout = new QVBoxLayout(&dialog);
        auto *form = new QFormLayout;
        layout->addLayout(form);
        QHash<QString, SessionProfileFieldEditor> editors;
        const auto hints = SshProfileFields::hints();
        for (const auto &field : SshProfileFields::fields()) {
            if (field.key == QStringLiteral("host") || field.key == QStringLiteral("user")
                || field.key == QStringLiteral("port") || field.key == QStringLiteral("auth")
                || field.key == QStringLiteral("terminal-profile")
                || field.key == QStringLiteral("display-hostname"))
                continue;
            const auto hint = hints.value(field.key);
            const auto help = hint.helpText.isEmpty() ? field.placeholder : hint.helpText;
            QString value = advanced_.value(field.key, field.defaultValue);
            if (field.key == QStringLiteral("protocol") && value == QStringLiteral("legacy2"))
                value = QStringLiteral("ssh2");
            if (field.key == QStringLiteral("client") || field.key == QStringLiteral("key-file")
                || field.key == QStringLiteral("certificate-file")) {
                auto *panel = new QWidget(&dialog);
                auto *row = new QHBoxLayout(panel);
                row->setContentsMargins(0, 0, 0, 0);
                auto *edit = new QLineEdit(value, panel);
                auto *browse = new QPushButton(tr("Browse..."), panel);
                row->addWidget(edit, 1);
                row->addWidget(browse);
                connect(browse, &QPushButton::clicked, &dialog, [edit, &dialog] {
                    const auto path = QFileDialog::getOpenFileName(&dialog, QObject::tr("Choose file"),
                        edit->text().isEmpty() ? QDir::homePath() + QStringLiteral("/.ssh")
                                               : SshOptions::keyFilePath(edit->text()));
                    if (!path.isEmpty()) edit->setText(path);
                });
                form->addRow(field.label + QStringLiteral(":"), panel);
                setFieldHelp(form, panel, help);
                editors.insert(field.key, {panel, [edit] { return edit->text().trimmed(); }});
            } else {
                auto compactField = field;
                compactField.placeholder.clear();
                const auto editor = makeSessionProfileFieldEditor(compactField, hint, value, &dialog);
                form->addRow(field.label + QStringLiteral(":"), editor.widget);
                setFieldHelp(form, editor.widget, help);
                editors.insert(field.key, editor);
            }
        }
        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
        layout->addWidget(buttons);
        connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
        connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        dialog.adjustSize();
        if (dialog.exec() != QDialog::Accepted)
            return;
        for (auto it = editors.cbegin(); it != editors.cend(); ++it) {
            // Keep the old credential scope for existing legacy2 entries.
            if (it.key() == QStringLiteral("protocol") && advanced_.value(it.key()) == QStringLiteral("legacy2")
                && it.value().value() == QStringLiteral("ssh2"))
                continue;
            advanced_.insert(it.key(), it.value().value());
        }
    }

    SessionProfileOptions advanced_;
    QLineEdit *host_ = nullptr;
    QLineEdit *user_ = nullptr;
    QLineEdit *displayHostname_ = nullptr;
    QSpinBox *port_ = nullptr;
    QLineEdit *password_ = nullptr;
    QCheckBox *remember_ = nullptr;
    QCheckBox *forget_ = nullptr;
    QComboBox *profile_ = nullptr;
};

class QuickDialog final : public QDialog
{
public:
    QuickDialog(const SessionQuickSaveContext &context, const QList<SessionProfileChoice> &choices, QWidget *parent)
        : QDialog(parent)
    {
        setWindowTitle(tr("New SSH connection"));
        resize(480, 340);
        auto *layout = new QVBoxLayout(this);
        auto *form = new SshForm({}, choices, this);
        layout->addWidget(form);
        quickSave = new SessionQuickSaveControls(context, this);
        layout->addWidget(quickSave);
        auto *error = new QLabel(this);
        error->setWordWrap(true);
        error->setTextFormat(Qt::PlainText);
        layout->addWidget(error);
        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
        buttons->button(QDialogButtonBox::Ok)->setText(tr("Connect"));
        layout->addWidget(buttons);
        connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
        connect(buttons, &QDialogButtonBox::accepted, this, [this, form, error] {
            const auto candidate = form->options();
            SshOptions::Connection connection;
            QString problem = SshOptions::parse(candidate, connection);
            if (problem.isEmpty())
                problem = form->save(candidate, this);
            if (!problem.isEmpty()) {
                error->setText(problem);
                return;
            }
            options = candidate;
            accept();
        });
    }

    SessionProfileOptions options;
    SessionQuickSaveControls *quickSave = nullptr;
};

} // namespace

class SshProvider final : public QObject, public SessionProvider, public SessionProfileProvider,
                          public SessionProfileUiProvider, public SessionProfileCredentialsProvider, public SessionProfileFormProvider, public SessionRunningImportProvider
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID QAKETERM_SESSION_PROVIDER_IID)
    Q_INTERFACES(SessionProvider SessionProfileProvider SessionProfileUiProvider SessionProfileCredentialsProvider SessionProfileFormProvider SessionRunningImportProvider)
public:
    QString id() const override { return QStringLiteral("ssh"); }
    QString displayName() const override { return tr("Secure Shell (SSH)"); }
    QList<SessionProfileField> profileFields() const override { return SshProfileFields::fields(); }
    SessionProfileFieldHints profileFieldHints() const override { return SshProfileFields::hints(); }
    QString validateProfile(const SessionProfileOptions &options) const override
    {
        SshOptions::Connection connection;
        return SshOptions::parse(options, connection);
    }

    bool importRunning(int shellPid, int foregroundGroup, SessionRunningImport &result,
                       QString *error) const override
    {
        return SshRunningImport::importForeground(shellPid, foregroundGroup, result, error);
    }

    void setTerminalProfileChoices(const QList<SessionProfileChoice> &choices) override
    {
        choices_ = choices;
    }
    QWidget *createProfileForm(const SessionProfileOptions &options, QWidget *parent) const override
    {
        return new SshForm(options, choices_, parent);
    }
    SessionProfileOptions profileFormOptions(QWidget *form) const override
    {
        auto *sshForm = dynamic_cast<SshForm *>(form);
        return sshForm ? sshForm->options() : SessionProfileOptions{};
    }
    QWidget *createCredentialEditor(QWidget *) const override
    {
        // Credentials are part of the custom profile form.
        return nullptr;
    }
    QString validateCredentialEditor(QWidget *editor) const override
    {
        auto *credentials = dynamic_cast<SshForm *>(editor);
        return credentials ? credentials->validate() : tr("Invalid SSH credential editor.");
    }
    QString saveCredentialEditor(QWidget *editor, const SessionProfileOptions &options,
                                 QWidget *parent) const override
    {
        auto *credentials = dynamic_cast<SshForm *>(editor);
        return credentials ? credentials->save(options, parent) : tr("Invalid SSH credential editor.");
    }

    QWidget *createSession(QWidget *parent, QString *error) override
    {
        QuickDialog dialog(SessionQuickSave::context(this), choices_, parent);
        if (error) error->clear();
        if (dialog.exec() != QDialog::Accepted)
            return nullptr;
        auto *request = createSessionFromProfile(dialog.options, parent, error);
        if (request && dialog.quickSave->requested())
            SessionQuickSave::setRequest(request, dialog.quickSave->group(), request->windowTitle(), dialog.options);
        return request;
    }

    QWidget *createSessionFromProfile(const SessionProfileOptions &options,
                                      QWidget *parent, QString *error) override
    {
        if (error) error->clear();
        SshOptions::Connection connection;
        QString problem = SshOptions::parse(options, connection);
        const QString cli = cliPath();
        if (problem.isEmpty() && cli.isEmpty())
            problem = tr("qts-cli is missing. Install the SSH provider package or build its CLI.");
        if (problem.isEmpty() && SshOptions::executable(connection).isEmpty())
            problem = tr("The selected SSH client is not installed or executable.");
        if (!problem.isEmpty()) {
            if (error) *error = problem;
            return nullptr;
        }
        auto *request = new QWidget(parent);
        request->setWindowTitle(connection.endpoint());
        SessionTerminalLaunch::set(request, cli,
            {QStringLiteral("ssh"), QStringLiteral("connect"), SshOptions::encode(options)},
            connection.terminalProfile);
        request->setProperty(SshDisplayHostname::launchHostnameProperty, connection.displayHostname);
        request->setProperty(SshDisplayHostname::launchEndpointProperty, SshDisplayHostname::endpoint(options));
        return request;
    }
private:
    QList<SessionProfileChoice> choices_;
};

#include "SshProvider.moc"
