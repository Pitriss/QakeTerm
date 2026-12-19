#include "../../session/SessionProvider.h"
#include "../../session/SessionProfileCredentialsProvider.h"
#include "../../session/SessionProfileFieldEditor.h"
#include "../../session/SessionQuickSave.h"
#include "../../session/SessionSecretStore.h"
#include "VncInput.h"
#include "VncWorker.h"

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHostInfo>
#include <QLabel>
#include <QLineEdit>
#include <QMap>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QScopeGuard>
#include <QHBoxLayout>
#include <QHideEvent>
#include <utility>
#include <cstdlib>
#include <QTimer>
#include <QVBoxLayout>
#include <memory>

namespace {

QString storageError()
{
    return VncOptions::tr("The password store did not complete the request. Start and unlock a Secret Service provider (e.g. KeePassXC). secret-tool is optional; no plaintext file fallback is used.");
}
bool savePassword(const VncOptions::Connection &c, const QString &password, QWidget *parent)
{
    return SessionSecretStore::store(VncOptions::credentialKey(c),
        QStringLiteral("QakeTerm VNC: ") + c.endpoint(), password, parent);
}

class CredentialEditor final : public QWidget
{
public:
    explicit CredentialEditor(bool profile, QWidget *parent) : QWidget(parent), profile_(profile)
    {
        auto *form = new QFormLayout(this);
        form->setContentsMargins(0, 0, 0, 0);
        password_ = new QLineEdit(this);
        password_->setObjectName("vncPassword");
        password_->setEchoMode(QLineEdit::Password);
        password_->setMaxLength(1024);
        password_->setPlaceholderText(profile ? tr("Leave empty to keep stored password")
                                              : tr("VNC password (up to 8 UTF-8 bytes)"));
        form->addRow(tr("Password:"), password_);
        password_->setToolTip(tr("Classic VNC passwords are limited to eight UTF-8 bytes."));
        remember_ = new QCheckBox(tr("Remember password"), this);
        remember_->setObjectName("vncRememberPassword");
        remember_->setToolTip(tr("Store the password in Secret Service, never in connections.json."));
        remember_->setEnabled(SessionSecretStore::available());
        form->addRow(remember_);
        if (profile) {
            forget_ = new QCheckBox(tr("Remove stored password on Save"), this);
            forget_->setObjectName("vncForgetPassword");
            forget_->setToolTip(tr("Remove the shared Secret Service credential for this host and port."));
            forget_->setEnabled(SessionSecretStore::available());
            form->addRow(forget_);
        }
        if (!SessionSecretStore::available()) {
            auto *missing = new QLabel(tr("Secret Service unavailable."), this);
            missing->setToolTip(tr("Start KeePassXC, unlock its database and enable Secret Service integration."));
            missing->setTextFormat(Qt::PlainText);
            form->addRow(missing);
        }
    }
    ~CredentialEditor() override { password_->clear(); }
    QString passwordText() const { return password_->text(); }
    QString takePassword()
    {
        auto result = password_->text();
        password_->clear();
        return result;
    }
    bool remember() const { return remember_->isChecked(); }
    bool forget() const { return forget_ && forget_->isChecked(); }
    QString validate() const
    {
        auto password = password_->text();
        const bool empty = password.isEmpty();
        const bool valid = empty || VncOptions::validPassword(password);
        SessionSecretStore::wipe(password);
        if (!valid)
            return tr("Enter a password of 1–8 UTF-8 bytes without control characters.");
        if (forget() && (!empty || remember()))
            return tr("Choose either removal or saving of the password.");
        if (remember() && empty)
            return tr("Enter a password to remember.");
        if (profile_ && !empty && !remember())
            return tr("Select Remember password to store the entered password, or clear the field.");
        if ((remember() || forget()) && !SessionSecretStore::available())
            return storageError();
        return {};
    }
private:
    bool profile_;
    QLineEdit *password_;
    QCheckBox *remember_;
    QCheckBox *forget_ = nullptr;
};

class VncCanvas final : public QWidget
{
public:
    explicit VncCanvas(bool viewOnly, bool fit, QWidget *parent = nullptr)
        : QWidget(parent), viewOnly_(viewOnly), fit_(fit)
    {
        setFocusPolicy(Qt::StrongFocus);
        setMouseTracking(true);
        setAttribute(Qt::WA_OpaquePaintEvent);
        setObjectName("vncCanvas");
    }
    void setWorker(VncWorker *worker)
    {
        releaseInput();
        worker_ = worker;
        if (!worker)
            setFrame({});
    }
    void setFrame(QImage frame)
    {
        if (frame.size() != frame_.size()) {
            releaseInput();
            frame_ = std::move(frame);
            updateMinimum();
        } else {
            frame_ = std::move(frame);
        }
        update();
    }
    void setFit(bool fit)
    {
        releaseInput();
        fit_ = fit;
        updateMinimum();
        update();
    }
protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.fillRect(rect(), Qt::black);
        if (!frame_.isNull()) {
            painter.setRenderHint(QPainter::SmoothPixmapTransform, fit_);
            painter.drawImage(target(), frame_);
        }
    }
    bool event(QEvent *event) override
    {
        if (interactive()) {
            // QWidget normally handles Tab as focus traversal before keyPressEvent.
            if (event->type() == QEvent::ShortcutOverride) {
                event->accept();
                return true;
            }
            if (event->type() == QEvent::KeyPress || event->type() == QEvent::KeyRelease) {
                auto *key = static_cast<QKeyEvent *>(event);
                handleKey(*key, event->type() == QEvent::KeyPress);
                event->accept();
                return true;
            }
        }
        return QWidget::event(event);
    }
    void focusOutEvent(QFocusEvent *event) override
    {
        releaseInput();
        QWidget::focusOutEvent(event);
    }
    void hideEvent(QHideEvent *event) override
    {
        releaseInput();
        QWidget::hideEvent(event);
    }
    void mousePressEvent(QMouseEvent *event) override
    {
        if (interactive() && target().contains(event->position().toPoint())) {
            setFocus(Qt::MouseFocusReason);
            sendPointer(event);
        }
    }
    void mouseDoubleClickEvent(QMouseEvent *event) override { mousePressEvent(event); }
    void mouseReleaseEvent(QMouseEvent *event) override
    {
        if (interactive() && (mask_ || target().contains(event->position().toPoint())))
            sendPointer(event);
    }
    void mouseMoveEvent(QMouseEvent *event) override
    {
        if (interactive() && (mask_ || target().contains(event->position().toPoint())))
            sendPointer(event);
    }
    void wheelEvent(QWheelEvent *event) override
    {
        if (!interactive() || !target().contains(event->position().toPoint())) {
            event->ignore();
            return;
        }
        lastPosition_ = VncInput::remotePoint(event->position(), target(), frame_.size());
        wheel_ += event->angleDelta();
        auto sendWheel = [&](int &delta, int positive, int negative) {
            int steps = std::clamp(delta / 120, -20, 20);
            delta %= 120;
            const int button = steps > 0 ? positive : negative;
            for (int i = 0; i < std::abs(steps); ++i) {
                worker_->pointer(lastPosition_, mask_ | button);
                worker_->pointer(lastPosition_, mask_);
            }
        };
        sendWheel(wheel_.ry(), 8, 16);
        sendWheel(wheel_.rx(), 32, 64);
        event->accept();
    }
private:
    QRect target() const { return VncInput::imageRect(size(), frame_.size(), fit_); }
    bool interactive() const { return worker_ && !viewOnly_ && !frame_.isNull(); }
    void updateMinimum()
    {
        setMinimumSize(!fit_ && !frame_.isNull() ? frame_.size() : QSize(1, 1));
        updateGeometry();
    }
    void sendPointer(QMouseEvent *event)
    {
        lastPosition_ = VncInput::remotePoint(event->position(), target(), frame_.size());
        mask_ = VncInput::mouseMask(event->buttons());
        worker_->pointer(lastPosition_, mask_);
        event->accept();
    }
    void handleKey(const QKeyEvent &event, bool down)
    {
        // Preserve the key chosen on press even if Shift/AltGr changed before release.
        const quint64 identity = event.nativeScanCode()
            ? (quint64(1) << 32) | event.nativeScanCode() : quint64(event.key());
        if (down) {
            auto key = held_.value(identity, 0);
            if (!key) {
                key = VncInput::keysym(event);
                if (key)
                    held_.insert(identity, key);
            }
            if (key)
                worker_->key(key, true);
        } else if (!event.isAutoRepeat()) {
            if (const auto key = held_.take(identity))
                worker_->key(key, false);
        }
    }
    void releaseInput()
    {
        if (worker_) {
            for (auto key : std::as_const(held_))
                worker_->key(key, false);
            if (mask_)
                worker_->pointer(lastPosition_, 0);
        }
        held_.clear();
        mask_ = 0;
        wheel_ = {};
    }

    bool viewOnly_;
    bool fit_;
    VncWorker *worker_ = nullptr;
    QImage frame_;
    QMap<quint64, uint32_t> held_;
    QPoint lastPosition_;
    QPoint wheel_;
    int mask_ = 0;
};

class VncSession final : public QWidget
{
public:
    VncSession(VncOptions::Connection connection, QString password, bool remember, QWidget *parent)
        : QWidget(parent), connection_(std::move(connection)),
          initialPassword_(std::move(password)), initialRemember_(remember)
    {
        setWindowTitle(connection_.endpoint());
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        auto *bar = new QHBoxLayout;
        status_ = new QLabel(tr("Disconnected"), this);
        status_->setTextFormat(Qt::PlainText);
        status_->setWordWrap(true);
        button_ = new QPushButton(tr("Connect"), this);
        auto *fit = new QCheckBox(tr("Fit to window"), this);
        fit->setChecked(connection_.fit);
        bar->addWidget(button_);
        bar->addWidget(fit);
        if (connection_.viewOnly)
            bar->addWidget(new QLabel(tr("View only"), this));
        if (connection_.clipboard && !connection_.viewOnly) {
            send_ = new QPushButton(tr("Send clipboard"), this);
            receive_ = new QPushButton(tr("Copy remote clipboard"), this);
            send_->setEnabled(false);
            receive_->setEnabled(false);
            bar->addWidget(send_);
            bar->addWidget(receive_);
            connect(send_, &QPushButton::clicked, this, [this] {
                if (!worker_)
                    return;
                const auto text = QApplication::clipboard()->text();
                if (text.toUtf8().size() > 256 * 1024) {
                    status_->setText(tr("Clipboard text exceeds 256 KiB."));
                    return;
                }
                worker_->clipboard(text);
            });
            connect(receive_, &QPushButton::clicked, this, [this] {
                QApplication::clipboard()->setText(remoteClipboard_);
            });
        }
        bar->addStretch();
        bar->addWidget(new QLabel(tr("Unencrypted VNC"), this));
        layout->addLayout(bar);
        layout->addWidget(status_);
        auto *scroll = new QScrollArea(this);
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setWidgetResizable(true);
        canvas_ = new VncCanvas(connection_.viewOnly, connection_.fit);
        scroll->setWidget(canvas_);
        layout->addWidget(scroll, 1);
        connect(fit, &QCheckBox::toggled, canvas_, &VncCanvas::setFit);
        connect(button_, &QPushButton::clicked, this, [this] {
            if (worker_ || lookup_ >= 0)
                disconnectSession();
            else
                start({}, false);
        });
        timer_.setInterval(33);
        connect(&timer_, &QTimer::timeout, this, &VncSession::poll);
        timer_.start();
        QTimer::singleShot(0, this, [this] {
            auto password = std::move(initialPassword_);
            start(std::move(password), initialRemember_);
        });
    }
    ~VncSession() override
    {
        if (lookup_ >= 0)
            QHostInfo::abortHostLookup(lookup_);
        canvas_->setWorker(nullptr);
        worker_.reset();
        SessionSecretStore::wipe(initialPassword_);
        SessionSecretStore::wipe(pendingPassword_);
    }
private:
    void start(QString password, bool remember)
    {
        auto wipe = qScopeGuard([&] { SessionSecretStore::wipe(password); });
        // Dialogs are modal. The Connect button cannot initiate another attempt.
        button_->setEnabled(false);
        auto enable = qScopeGuard([&] { button_->setEnabled(true); });
        if (connection_.passwordAuth) {
            if (password.isEmpty() && !forcePrompt_ && SessionSecretStore::available())
                password = SessionSecretStore::lookup(VncOptions::credentialKey(connection_), this);
            if (!VncOptions::validPassword(password)) {
                SessionSecretStore::wipe(password);
                QDialog dialog(this);
                dialog.setWindowTitle(tr("VNC password"));
                auto *layout = new QVBoxLayout(&dialog);
                auto *editor = new CredentialEditor(false, &dialog);
                layout->addWidget(editor);
                auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
                layout->addWidget(buttons);
                connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
                connect(buttons, &QDialogButtonBox::accepted, &dialog, [&] {
                    auto problem = editor->validate();
                    auto entered = editor->takePassword();
                    if (problem.isEmpty() && entered.isEmpty())
                        problem = tr("Enter a VNC password.");
                    if (!problem.isEmpty()) {
                        SessionSecretStore::wipe(entered);
                        QMessageBox::warning(&dialog, tr("VNC password"), problem);
                        return;
                    }
                    password = std::move(entered);
                    remember = editor->remember();
                    dialog.accept();
                });
                if (dialog.exec() != QDialog::Accepted) {
                    status_->setText(tr("Connection cancelled."));
                    return;
                }
            }
        } else {
            SessionSecretStore::wipe(password);
            remember = false;
        }
        if (remember && !savePassword(connection_, password, this))
            QMessageBox::warning(this, tr("VNC password"), storageError());
        pendingPassword_ = password.toUtf8();
        button_->setText(tr("Disconnect"));
        status_->setText(tr("Resolving host…"));
        QHostAddress numeric;
        if (numeric.setAddress(connection_.host)) {
            beginWorker({numeric});
        } else {
            lookup_ = QHostInfo::lookupHost(connection_.host, this, [this](const QHostInfo &info) {
                if (lookup_ < 0 || info.lookupId() != lookup_)
                    return;
                lookup_ = -1;
                if (info.error() != QHostInfo::NoError || info.addresses().isEmpty()) {
                    SessionSecretStore::wipe(pendingPassword_);
                    button_->setText(tr("Connect"));
                    status_->setText(tr("Could not resolve VNC hostname."));
                    return;
                }
                beginWorker(info.addresses());
            });
        }
    }
    void beginWorker(const QList<QHostAddress> &addresses)
    {
        status_->setText(tr("Connecting…"));
        // QByteArray move transfers the transient credential to the worker.
        worker_ = std::make_unique<VncWorker>(connection_, addresses, std::move(pendingPassword_));
        canvas_->setWorker(worker_.get());
    }
    void disconnectSession()
    {
        if (lookup_ >= 0) {
            QHostInfo::abortHostLookup(lookup_);
            lookup_ = -1;
        }
        SessionSecretStore::wipe(pendingPassword_);
        canvas_->setWorker(nullptr);
        if (worker_)
            worker_->stop();
        if (worker_) {
            status_->setText(tr("Disconnecting…"));
            button_->setEnabled(false);
        } else {
            status_->setText(tr("Disconnected"));
            button_->setText(tr("Connect"));
        }
        clearClipboard();
    }
    void clearClipboard()
    {
        remoteClipboard_.clear();
        if (send_)
            send_->setEnabled(false);
        if (receive_)
            receive_->setEnabled(false);
    }
    void poll()
    {
        if (!worker_)
            return;
        auto update = worker_->takeSnapshot();
        if (update.state == VncWorker::State::Finished) {
            canvas_->setWorker(nullptr);
            worker_.reset();
            button_->setText(tr("Connect"));
            button_->setEnabled(true);
            status_->setText(update.error.isEmpty() ? tr("Disconnected") : update.error);
            forcePrompt_ = !update.error.isEmpty();
            clearClipboard();
        } else if (update.state == VncWorker::State::Connected && button_->isEnabled()) {
            status_->setText(tr("Connected: %1").arg(connection_.endpoint()));
            if (!update.frame.isNull())
                canvas_->setFrame(std::move(update.frame));
            if (send_)
                send_->setEnabled(true);
            if (update.hasClipboard && receive_) {
                remoteClipboard_ = std::move(update.clipboard);
                receive_->setEnabled(true);
            }
        }
    }
    VncOptions::Connection connection_;
    QString initialPassword_;
    bool initialRemember_;
    QByteArray pendingPassword_;
    int lookup_ = -1;
    bool forcePrompt_ = false;
    QString remoteClipboard_;
    std::unique_ptr<VncWorker> worker_;
    QTimer timer_;
    VncCanvas *canvas_;
    QLabel *status_;
    QPushButton *button_;
    QPushButton *send_ = nullptr;
    QPushButton *receive_ = nullptr;
};

} // namespace

class VncProvider final : public QObject, public SessionProvider, public SessionProfileProvider,
                          public SessionProfileUiProvider, public SessionProfileCredentialsProvider
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID QAKETERM_SESSION_PROVIDER_IID)
    Q_INTERFACES(SessionProvider SessionProfileProvider SessionProfileUiProvider SessionProfileCredentialsProvider)
public:
    QString id() const override { return QStringLiteral("vnc"); }
    QString displayName() const override { return tr("Remote Desktop (VNC)"); }
    QList<SessionProfileField> profileFields() const override { return VncOptions::fields(); }
    SessionProfileFieldHints profileFieldHints() const override { return VncOptions::hints(); }
    QString validateProfile(const SessionProfileOptions &options) const override
    {
        VncOptions::Connection value;
        return VncOptions::parse(options, value);
    }
    QWidget *createCredentialEditor(QWidget *parent) const override
    {
        return new CredentialEditor(true, parent);
    }
    QString validateCredentialEditor(QWidget *editor) const override
    {
        auto *credential = dynamic_cast<CredentialEditor *>(editor);
        return credential ? credential->validate() : tr("Invalid password editor.");
    }
    QString saveCredentialEditor(QWidget *editor, const SessionProfileOptions &options,
                                 QWidget *parent) const override
    {
        auto *credential = dynamic_cast<CredentialEditor *>(editor);
        if (!credential)
            return tr("Invalid password editor.");
        auto problem = credential->validate();
        VncOptions::Connection value;
        if (problem.isEmpty())
            problem = VncOptions::parse(options, value);
        if (!problem.isEmpty())
            return problem;
        if (credential->forget())
            return SessionSecretStore::clear(VncOptions::credentialKey(value), parent) ? QString() : storageError();
        auto password = credential->takePassword();
        auto wipe = qScopeGuard([&] { SessionSecretStore::wipe(password); });
        if (password.isEmpty())
            return {};
        if (!value.passwordAuth)
            return tr("No authentication is selected; the password was not saved.");
        return savePassword(value, password, parent) ? QString() : storageError();
    }
    QWidget *createSessionFromProfile(const SessionProfileOptions &options, QWidget *parent, QString *error) override
    {
        return create(options, {}, false, parent, error);
    }
    QWidget *createSession(QWidget *parent, QString *error) override
    {
        if (error)
            error->clear();
        QDialog dialog(parent);
        dialog.setWindowTitle(tr("New VNC connection"));
        auto *layout = new QVBoxLayout(&dialog);
        auto *form = new QFormLayout;
        layout->addLayout(form);
        QMap<QString, SessionProfileFieldEditor> editors;
        const auto hints = profileFieldHints();
        for (const auto &field : profileFields())
            editors.insert(field.key, addSessionProfileFieldEditor(form, field, hints.value(field.key),
                                                                  field.defaultValue, &dialog, true));
        auto *credential = new CredentialEditor(false, &dialog);
        layout->addWidget(credential);
        auto *quickSave = new SessionQuickSaveControls(SessionQuickSave::context(this), &dialog);
        layout->addWidget(quickSave);
        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
        layout->addWidget(buttons);
        SessionProfileOptions options;
        bool credentialStored = false;
        connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        connect(buttons, &QDialogButtonBox::accepted, &dialog, [&] {
            for (auto i = editors.cbegin(); i != editors.cend(); ++i)
                options[i.key()] = i.value().value();
            auto problem = validateProfile(options);
            if (problem.isEmpty())
                problem = credential->validate();
            if (options.value("auth") == "none" && credential->remember())
                problem = tr("No authentication is selected; uncheck Remember password.");
            if (problem.isEmpty() && quickSave->requested() && credential->remember()) {
                VncOptions::Connection connection;
                problem = VncOptions::parse(options, connection);
                if (problem.isEmpty()) {
                    QString password = credential->passwordText();
                    const bool stored = savePassword(connection, password, &dialog);
                    SessionSecretStore::wipe(password);
                    if (!stored)
                        problem = storageError();
                    else
                        credentialStored = true;
                }
            }
            if (!problem.isEmpty()) {
                QMessageBox::warning(&dialog, tr("VNC connection"), problem);
                return;
            }
            dialog.accept();
        });
        if (dialog.exec() != QDialog::Accepted)
            return nullptr;
        QString password = credential->takePassword();
        const bool rememberInSession = credential->remember() && !credentialStored;
        QWidget *session = create(options, std::move(password), rememberInSession, parent, error);
        if (session && quickSave->requested()) {
            VncOptions::Connection connection;
            if (VncOptions::parse(options, connection).isEmpty())
                SessionQuickSave::setRequest(session, quickSave->group(), connection.endpoint(), options);
        }
        return session;
    }
private:
    QWidget *create(const SessionProfileOptions &options, QString password, bool remember,
                    QWidget *parent, QString *error)
    {
        VncOptions::Connection connection;
        const auto problem = VncOptions::parse(options, connection);
        if (error)
            *error = problem;
        if (!problem.isEmpty()) {
            SessionSecretStore::wipe(password);
            return nullptr;
        }
        return new VncSession(std::move(connection), std::move(password), remember, parent);
    }
};

#include "VncProvider.moc"
