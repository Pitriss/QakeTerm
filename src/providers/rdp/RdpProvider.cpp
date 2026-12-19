#include "../../session/SessionProvider.h"
#include "../../session/SessionProfileProvider.h"
#include "../../session/SessionProfileCredentialsProvider.h"
#include "../../session/SessionQuickSave.h"
#include "RdpCredentials.h"
#include "RdpOptions.h"
#include "RdpProfileFields.h"
#include "../../session/SessionProfileFieldEditor.h"
#include "RdpX11Host.h"

#include <QApplication>
#include <QCloseEvent>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileInfo>
#include <QFormLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QProcess>
#include <QProcessEnvironment>
#include <QPushButton>
#include <QScopedValueRollback>
#include <QShowEvent>
#include <QStandardPaths>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>
#include <utility>

namespace {

QString executablePath()
{
    const QString configured = qEnvironmentVariable("QAKETERM_RDP_PATH");
    const QString path = configured.isEmpty()
        ? QStandardPaths::findExecutable(QStringLiteral("xfreerdp3")) : configured;
    const QFileInfo file(path);
    return file.isAbsolute() && file.isFile() && file.isExecutable()
        ? file.absoluteFilePath() : QString();
}

class QuickConnectionDialog final : public QDialog
{
public:
    QuickConnectionDialog(const SessionQuickSaveContext &quickSave, QWidget *parent)
        : QDialog(parent)
    {
        setWindowTitle(tr("New RDP connection"));
        auto *layout = new QVBoxLayout(this);
        auto *form = new QFormLayout;
        const auto hints = RdpProfileFields::hints();
        for (const auto &field : RdpProfileFields::fields()) {
            const auto editor = addSessionProfileFieldEditor(form, field, hints.value(field.key), field.defaultValue, this);
            edits_.insert(field.key, editor);
        }
        layout->addLayout(form);
        credentials_ = new RdpCredentials::Editor(false, this);
        layout->addWidget(credentials_);
        quickSave_ = new SessionQuickSaveControls(quickSave, this);
        layout->addWidget(quickSave_);
        auto *note = new QLabel(tr("Strict certificate verification is the default."), this);
        note->setWordWrap(true);
        layout->addWidget(note);
        error_ = new QLabel(this);
        error_->setTextFormat(Qt::PlainText);
        error_->setWordWrap(true);
        layout->addWidget(error_);
        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
        layout->addWidget(buttons);
        connect(buttons, &QDialogButtonBox::accepted, this, [this] {
            SessionProfileOptions candidate;
            for (auto it = edits_.cbegin(); it != edits_.cend(); ++it)
                candidate.insert(it.key(), it.value().value());
            RdpOptions::Connection value;
            QString problem = RdpOptions::parse(candidate, value);
            if (problem.isEmpty())
                problem = credentials_->validate();
            if (problem.isEmpty() && quickSave_->requested() && credentials_->remember()) {
                QString password = credentials_->passwordField()->text();
                const bool stored = RdpCredentials::store(value, password, this);
                SessionSecretStore::wipe(password);
                if (!stored)
                    problem = RdpCredentials::storageError();
                else
                    credentialStored_ = true;
            }
            if (!problem.isEmpty()) {
                error_->setText(problem);
                return;
            }
            options_ = candidate;
            accept();
        });
        connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
        resize(620, sizeHint().height());
        edits_.value(QStringLiteral("host")).widget->setFocus();
    }

    SessionProfileOptions options() const { return options_; }
    QString takePassword() { return credentials_->takePassword(); }
    bool rememberPassword() const { return credentials_->remember(); }
    bool credentialStored() const { return credentialStored_; }
    bool saveRequested() const { return quickSave_->requested(); }
    QString saveGroup() const { return quickSave_->group(); }

private:
    QMap<QString, SessionProfileFieldEditor> edits_;
    SessionProfileOptions options_;
    RdpCredentials::Editor *credentials_ = nullptr;
    SessionQuickSaveControls *quickSave_ = nullptr;
    QLabel *error_ = nullptr;
    bool credentialStored_ = false;
};

class PasswordDialog final : public QDialog
{
public:
    PasswordDialog(const QString &endpoint, QWidget *parent) : QDialog(parent)
    {
        setWindowTitle(tr("RDP authentication"));
        auto *layout = new QVBoxLayout(this);
        auto *label = new QLabel(tr("Enter the password for %1.").arg(endpoint), this);
        label->setTextFormat(Qt::PlainText);
        label->setWordWrap(true);
        layout->addWidget(label);
        credentials_ = new RdpCredentials::Editor(false, this, true);
        layout->addWidget(credentials_);
        auto *error = new QLabel(this);
        error->setTextFormat(Qt::PlainText);
        error->setWordWrap(true);
        layout->addWidget(error);
        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
        layout->addWidget(buttons);
        connect(buttons, &QDialogButtonBox::accepted, this, [this, error] {
            QString problem = credentials_->validate();
            if (problem.isEmpty() && credentials_->passwordField()->text().isEmpty())
                problem = tr("Enter a password.");
            if (problem.isEmpty())
                accept();
            else
                error->setText(problem);
        });
        connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
        credentials_->passwordField()->setFocus();
        resize(480, sizeHint().height());
    }
    QString takePassword() { return credentials_->takePassword(); }
    bool rememberPassword() const { return credentials_->remember(); }

private:
    RdpCredentials::Editor *credentials_ = nullptr;
};

class RdpSession final : public QWidget
{
public:
    RdpSession(QString program, RdpOptions::Connection connection, QWidget *parent,
               QString initialPassword = {}, bool initialRemember = false)
        : QWidget(parent), program_(std::move(program)), connection_(std::move(connection)),
          initialPassword_(std::move(initialPassword)), initialRemember_(initialRemember)
    {
        setWindowTitle(connection_.endpoint() + QStringLiteral(" [RDP]"));
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        auto *controls = new QHBoxLayout;
        connect_ = new QPushButton(tr("Connect"), this);
        disconnect_ = new QPushButton(tr("Disconnect"), this);
        focus_ = new QPushButton(tr("Focus desktop"), this);
        controls->addWidget(connect_);
        controls->addWidget(disconnect_);
        controls->addWidget(focus_);
        forget_ = new QPushButton(tr("Forget password"), this);
        controls->addWidget(forget_);
        controls->addStretch(1);
        layout->addLayout(controls);
        status_ = new QLabel(tr("Ready to connect."), this);
        status_->setTextFormat(Qt::PlainText);
        status_->setWordWrap(true);
        layout->addWidget(status_);
        host_ = new QWidget(this);
        host_->setObjectName(QStringLiteral("rdpNativeHost"));
        host_->setAttribute(Qt::WA_DontCreateNativeAncestors);
        host_->setAttribute(Qt::WA_NativeWindow);
        host_->setFocusPolicy(Qt::StrongFocus);
        host_->setAutoFillBackground(true);
        host_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
        host_->setMinimumSize(1, 1);
        layout->addWidget(host_, 1);
        poll_.setInterval(150);
        process_.setProcessChannelMode(QProcess::MergedChannels);
        connect(connect_, &QPushButton::clicked, this, [this] { start(); });
        connect(disconnect_, &QPushButton::clicked, this, [this] {
            if (!stop())
                status_->setText(tr("The RDP client could not be stopped. Try disconnecting again."));
        });
        connect(focus_, &QPushButton::clicked, this, [this] { focusDesktop(); });
        connect(forget_, &QPushButton::clicked, this, [this] {
            if (prompting_ || QMessageBox::question(this, tr("Forget password"),
                tr("Remove the saved password for this host, port and account? Other saved profiles using this account will also need a password."),
                QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes)
                return;
            QScopedValueRollback<bool> guard(prompting_, true);
            if (!SessionSecretStore::clear(RdpCredentials::key(connection_), this)) {
                QMessageBox::warning(this, tr("Password storage"), RdpCredentials::storageError());
            } else {
                SessionSecretStore::wipe(initialPassword_);
                initialRemember_ = false;
                forcePasswordPrompt_ = true;
                QMessageBox::information(this, tr("Password storage"), tr("Matching unlocked password-store entries were removed."));
            }
        });
        connect(&poll_, &QTimer::timeout, this, [this] { refreshWindow(); });
        connect(&process_, &QProcess::started, this, [this] {
            // No /p: argument is supplied to exec(). The only argument of the
            // process is /args-from:stdin. The credential is sent on a pipe.
            const qsizetype size = pending_.size();
            const qint64 written = process_.write(pending_);
            clearPending();
            process_.closeWriteChannel();
            if (size == 0 || written != size) {
                process_.kill();
                status_->setText(tr("Could not pass connection parameters to FreeRDP."));
            }
        });
        connect(&process_, &QProcess::readyReadStandardOutput, this, [this] { drainOutput(); });
        connect(&process_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
            if (error == QProcess::FailedToStart) {
                clearPending();
                resetWindow();
                status_->setText(tr("Could not start FreeRDP 3. Check the client executable."));
                updateButtons();
            }
        });
        connect(&process_, qOverload<int, QProcess::ExitStatus>(&QProcess::finished),
            this, [this](int code, QProcess::ExitStatus result) {
                drainOutput();
                clearPending();
                resetWindow();
                if (stopRequested_ || (result == QProcess::NormalExit && code == 0)) {
                    status_->setText(tr("Disconnected."));
                } else {
                    QString message = tr("RDP client exited (code %1). Check address, credentials and certificate policy.").arg(code);
                    if (!diagnostic_.isEmpty())
                        message += QStringLiteral("\n") + diagnostic_;
                    status_->setText(message);
                    // Do not repeatedly reuse a potentially incorrect saved
                    // password after a failed attempt. Manual retry prompts.
                    forcePasswordPrompt_ = true;
                }
                updateButtons();
            });
        updateButtons();
    }

    ~RdpSession() override
    {
        // The native parent must outlive the client. Never terminate unrelated
        // clients, even if they have the same executable name.
        process_.disconnect(this);
        poll_.stop();
        stop();
        clearPending();
        SessionSecretStore::wipe(initialPassword_);
    }

    bool available() const { return x11_.valid(); }

protected:
    void showEvent(QShowEvent *event) override
    {
        QWidget::showEvent(event);
        if (!initialPrompt_) {
            initialPrompt_ = true;
            QTimer::singleShot(0, this, [this] {
                if (isVisible())
                    start();
                else
                    initialPrompt_ = false;
            });
        }
    }

    void closeEvent(QCloseEvent *event) override
    {
        if (prompting_ || !stop()) {
            event->ignore();
            return;
        }
        event->accept();
    }

private:
    void updateButtons()
    {
        const bool running = process_.state() != QProcess::NotRunning;
        connect_->setEnabled(!running && !prompting_);
        disconnect_->setEnabled(running);
        focus_->setEnabled(running && child_ != XCB_WINDOW_NONE);
        forget_->setEnabled(!prompting_ && SessionSecretStore::available());
    }

    void clearPending()
    {
        pending_.fill('\0');
        pending_.clear();
    }

    void start()
    {
        if (prompting_ || !isVisible() || process_.state() != QProcess::NotRunning)
            return;
        QScopedValueRollback<bool> guard(prompting_, true);
        if (!x11_.valid()) {
            status_->setText(tr("An X11 session is required for RDP embedding."));
            return;
        }
        QString password = std::exchange(initialPassword_, QString{});
        bool remember = std::exchange(initialRemember_, false) && !password.isEmpty();
        if (connection_.certificate == QStringLiteral("tofu")) {
            if (QMessageBox::warning(this, tr("Trust on first use"),
                tr("FreeRDP will accept the first certificate without verifying its identity and reject later changes. Continue only on a trusted network or after verifying the server separately."),
                QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes) {
                SessionSecretStore::wipe(password);
                return;
            }
        }
        if (password.isEmpty() && !forcePasswordPrompt_ && SessionSecretStore::available())
            password = RdpCredentials::lookup(connection_, this);
        if (password.isEmpty()) {
            PasswordDialog dialog(connection_.endpoint(), this);
            if (dialog.exec() != QDialog::Accepted)
                return;
            remember = dialog.rememberPassword();
            password = dialog.takePassword();
        }
        if (!RdpOptions::validPassword(password)) {
            SessionSecretStore::wipe(password);
            status_->setText(tr("A non-empty password without line breaks or control characters is required."));
            return;
        }
        if (remember && !RdpCredentials::store(connection_, password, this)) {
            const QString message = RdpCredentials::storageError()
                + QStringLiteral("\n\n") + tr("Connect without confirmed password storage?");
            if (QMessageBox::warning(this, tr("Password storage"), message,
                QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes) {
                SessionSecretStore::wipe(password);
                return;
            }
        }
        // The tab and host have already been shown, so use the real native
        // pixel dimensions rather than Qt's device-independent size.
        parent_ = static_cast<xcb_window_t>(host_->winId());
        QGuiApplication::sync();
        const auto size = x11_.geometry(parent_);
        if (!size.width || !size.height || !isVisible()) {
            password.fill(QChar(u'\0'));
            status_->setText(tr("The RDP host window is not ready. Select Connect to retry."));
            return;
        }
        pending_ = RdpOptions::arguments(connection_, parent_, size.width, size.height, password);
        password.fill(QChar(u'\0'));
        if (pending_.isEmpty()) {
            status_->setText(tr("Invalid RDP connection parameters."));
            return;
        }
        diagnostic_.clear();
        forcePasswordPrompt_ = false;
        stopRequested_ = false;
        waitingMs_ = 0;
        status_->setText(tr("Connecting to %1...").arg(connection_.endpoint()));
        auto environment = QProcessEnvironment::systemEnvironment();
        environment.remove(QStringLiteral("FREERDP_ASKPASS"));
        environment.insert(QStringLiteral("WLOG_APPENDER"), QStringLiteral("CONSOLE"));
        process_.setProcessEnvironment(environment);
        process_.setProgram(program_);
        process_.setArguments({QStringLiteral("/args-from:stdin")});
        process_.start();
        poll_.start();
        // The scoped guard will reset prompting_ when this call returns.
        QTimer::singleShot(0, this, [this] { updateButtons(); });
    }

    void drainOutput()
    {
        // Do not display or persist raw FreeRDP output: it may contain user
        // data or client arguments. Retain only fixed, known diagnostic codes.
        QByteArray data = process_.readAllStandardOutput();
        static constexpr const char *codes[] = {
            "ERRCONNECT_CONNECT_FAILED", "ERRCONNECT_TLS_CONNECT_FAILED",
            "ERRCONNECT_AUTHENTICATION_FAILED", "ERRCONNECT_LOGON_FAILURE",
            "ERRCONNECT_PASSWORD_EXPIRED", "ERRCONNECT_ACCOUNT_LOCKED_OUT",
            "ERRCONNECT_SECURITY_NEGO_CONNECT_FAILED", "ERRCONNECT_DNS_NAME_NOT_FOUND",
            "ERRCONNECT_CERTIFICATE_NAME_MISMATCH", "ERRCONNECT_CONNECT_TRANSPORT_FAILED"
        };
        for (const char *code : codes) {
            if (data.contains(code))
                diagnostic_ = QString::fromLatin1(code);
        }
        data.fill('\0');
    }

    void resetWindow()
    {
        poll_.stop();
        x11_.watch(XCB_WINDOW_NONE);
        x11_.entered(XCB_WINDOW_NONE);
        child_ = XCB_WINDOW_NONE;
        parent_ = XCB_WINDOW_NONE;
        waitingMs_ = 0;
    }

    bool stop()
    {
        stopRequested_ = true;
        if (process_.state() != QProcess::NotRunning) {
            process_.terminate();
            if (!process_.waitForFinished(1500) && process_.state() != QProcess::NotRunning) {
                process_.kill();
                if (!process_.waitForFinished(1500) && process_.state() != QProcess::NotRunning)
                    return false;
            }
        }
        resetWindow();
        clearPending();
        updateButtons();
        return true;
    }

    void focusDesktop()
    {
        if (!isVisible() || !isActiveWindow() || QApplication::activeModalWidget()
            || process_.state() != QProcess::Running || !child_)
            return;
        const auto pid = static_cast<std::uint32_t>(process_.processId());
        if (x11_.ownedChild(parent_, pid) == child_) {
            host_->setFocus(Qt::OtherFocusReason);
            x11_.focus(child_);
        }
    }

    void refreshWindow()
    {
        if (process_.state() == QProcess::NotRunning) {
            resetWindow();
            updateButtons();
            return;
        }
        if (!isVisible() || !host_->isVisible()) {
            x11_.entered(XCB_WINDOW_NONE);
            return; // Hidden Quake windows must not steal focus or time out.
        }
        if (process_.state() != QProcess::Running)
            return;
        if (parent_ != static_cast<xcb_window_t>(host_->winId())) {
            if (stop())
                status_->setText(tr("The native host changed. Select Connect to reconnect."));
            return;
        }
        const auto current = x11_.ownedChild(parent_, static_cast<std::uint32_t>(process_.processId()));
        if (current != child_) {
            child_ = current;
            x11_.watch(child_);
            waitingMs_ = 0;
            if (child_)
                status_->setText(tr("Connected: %1").arg(connection_.endpoint()));
            else
                status_->setText(tr("Waiting for the RDP desktop window..."));
            updateButtons();
        }
        if (child_) {
            x11_.fit(parent_, child_);
            if (x11_.entered(child_))
                focusDesktop();
            return;
        }
        x11_.entered(XCB_WINDOW_NONE);
        waitingMs_ += poll_.interval();
        if (waitingMs_ >= 45000) {
            poll_.stop();
            if (stop())
                status_->setText(tr("No owned RDP desktop appeared within 45 visible seconds. Select Connect to retry."));
            else
                status_->setText(tr("The RDP client did not embed and could not be stopped."));
        }
    }

    QString program_;
    RdpOptions::Connection connection_;
    RdpX11Host x11_;
    QProcess process_;
    QTimer poll_;
    QWidget *host_ = nullptr;
    QPushButton *connect_ = nullptr;
    QPushButton *disconnect_ = nullptr;
    QPushButton *focus_ = nullptr;
    QPushButton *forget_ = nullptr;
    QLabel *status_ = nullptr;
    QByteArray pending_;
    QString diagnostic_;
    xcb_window_t parent_ = XCB_WINDOW_NONE;
    xcb_window_t child_ = XCB_WINDOW_NONE;
    int waitingMs_ = 0;
    bool initialPrompt_ = false;
    bool prompting_ = false;
    bool stopRequested_ = false;
    QString initialPassword_;
    bool initialRemember_ = false;
    bool forcePasswordPrompt_ = false;
};

} // namespace

class RdpProvider final : public QObject, public SessionProvider, public SessionProfileProvider,
                          public SessionProfileUiProvider, public SessionProfileCredentialsProvider
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID QAKETERM_SESSION_PROVIDER_IID)
    Q_INTERFACES(SessionProvider SessionProfileProvider SessionProfileUiProvider SessionProfileCredentialsProvider)

public:
    QString id() const override { return QStringLiteral("rdp"); }
    QString displayName() const override { return tr("Remote Desktop (RDP)"); }
    QList<SessionProfileField> profileFields() const override { return RdpProfileFields::fields(); }
    SessionProfileFieldHints profileFieldHints() const override { return RdpProfileFields::hints(); }
    QString validateProfile(const SessionProfileOptions &options) const override
    {
        RdpOptions::Connection value;
        return RdpOptions::parse(options, value);
    }
    QWidget *createCredentialEditor(QWidget *parent) const override
    {
        return new RdpCredentials::Editor(true, parent);
    }
    QString validateCredentialEditor(QWidget *editor) const override
    {
        const auto *credentials = dynamic_cast<RdpCredentials::Editor *>(editor);
        return credentials ? credentials->validate() : tr("Invalid password editor.");
    }
    QString saveCredentialEditor(QWidget *editor, const SessionProfileOptions &options,
                                 QWidget *dialogParent) const override
    {
        auto *credentials = dynamic_cast<RdpCredentials::Editor *>(editor);
        if (!credentials)
            return tr("Invalid password editor.");
        QString problem = credentials->validate();
        RdpOptions::Connection value;
        if (problem.isEmpty())
            problem = RdpOptions::parse(options, value);
        if (!problem.isEmpty())
            return problem;
        if (credentials->forget()) {
            if (!SessionSecretStore::clear(RdpCredentials::key(value), dialogParent))
                return RdpCredentials::storageError();
            return {};
        }
        QString password = credentials->takePassword();
        const bool ok = password.isEmpty() || RdpCredentials::store(value, password, dialogParent);
        SessionSecretStore::wipe(password);
        return ok ? QString() : RdpCredentials::storageError();
    }
    QWidget *createSession(QWidget *parent, QString *error) override
    {
        if (error)
            error->clear();
        if (!checkEnvironment(error))
            return nullptr;
        QuickConnectionDialog dialog(SessionQuickSave::context(this), parent);
        if (dialog.exec() != QDialog::Accepted)
            return nullptr;
        const SessionProfileOptions options = dialog.options();
        QString password = dialog.takePassword();
        const bool rememberInSession = dialog.rememberPassword() && !dialog.credentialStored();
        QWidget *session = create(options, parent, error, std::move(password), rememberInSession);
        if (session && dialog.saveRequested()) {
            RdpOptions::Connection connection;
            if (RdpOptions::parse(options, connection).isEmpty())
                SessionQuickSave::setRequest(session, dialog.saveGroup(), connection.endpoint(), options);
        }
        return session;
    }
    QWidget *createSessionFromProfile(const SessionProfileOptions &options, QWidget *parent, QString *error) override
    {
        return create(options, parent, error);
    }

private:
    QWidget *create(const SessionProfileOptions &options, QWidget *parent, QString *error,
                    QString password = {}, bool remember = false)
    {
        if (error)
            error->clear();
        if (!checkEnvironment(error)) {
            SessionSecretStore::wipe(password);
            return nullptr;
        }
        RdpOptions::Connection value;
        const QString problem = RdpOptions::parse(options, value);
        if (!problem.isEmpty()) {
            SessionSecretStore::wipe(password);
            if (error)
                *error = problem;
            return nullptr;
        }
        auto *session = new RdpSession(executablePath(), value, parent, std::move(password), remember);
        if (!session->available()) {
            delete session;
            if (error)
                *error = tr("Could not connect to the X11 display.");
            return nullptr;
        }
        return session;
    }

    static bool checkEnvironment(QString *error)
    {
        if (QGuiApplication::platformName() != QStringLiteral("xcb")) {
            if (error)
                *error = tr("This RDP provider requires an X11 Qt session.");
            return false;
        }
        if (executablePath().isEmpty()) {
            if (error)
                *error = tr("FreeRDP 3 not found. Install freerdp3-x11 or configure QAKETERM_RDP_PATH.");
            return false;
        }
        return true;
    }
};

#include "RdpProvider.moc"
