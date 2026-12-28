#pragma once

#include <QObject>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QKeySequence>
#include <QList>
#include <QVariantMap>

class QDBusPendingCallWatcher;
class QSocketNotifier;

class GlobalShortcutManager final : public QObject
{
    Q_OBJECT

public:
    explicit GlobalShortcutManager(QDBusConnection bus = QDBusConnection::sessionBus(),
                                   QObject *parent = nullptr);
    ~GlobalShortcutManager() override;

    void registerShortcuts(const QKeySequence &primary, const QKeySequence &secondary);
    void unregisterShortcut();
    bool isRegistered() const;
    bool isSequenceRegistered(const QKeySequence &sequence) const;
    // Valid only during synchronous handling of an X11 shortcut activation.
    quint32 x11ActivationTimestamp() const { return x11ActivationTimestamp_; }

signals:
    void activated(const QString &activationToken);
    void registrationChanged(bool registered);
    void errorOccurred(const QString &message);
    void sessionClosed();

private slots:
    void createSessionFinished(QDBusPendingCallWatcher *watcher);
    void bindShortcutsFinished(QDBusPendingCallWatcher *watcher);
    void handleRequestResponse(uint response, const QVariantMap &results);
    void handleActivated(const QDBusObjectPath &sessionHandle,
                         const QString &shortcutId,
                         qulonglong timestamp,
                         const QVariantMap &options);
    void handleShortcutsChanged(const QDBusMessage &message);
    void handleSessionClosed(const QVariantMap &details);

private:
    enum class PendingOperation { None, CreateSession, BindShortcuts };

    void createSession();
    void bindShortcut();
    void setRegisteredSequences(const QList<QKeySequence> &sequences);
    void watchRequest(const QDBusObjectPath &requestPath, PendingOperation operation);
    void closeSession();
    void fail(const QString &message);
    bool registerX11Shortcut(const QKeySequence &sequence);
    void unregisterX11Shortcut();
    void processX11Events();

    QDBusConnection bus_;
    QDBusObjectPath sessionHandle_;
    QString requestPath_;
    QString sessionSignalPath_;
    QList<QKeySequence> requestedSequences_;
    QList<QKeySequence> bindingSequences_;
    QList<QKeySequence> registeredSequences_;
    PendingOperation pendingOperation_ = PendingOperation::None;
    bool registered_ = false;
    bool portalRegistered_ = false;
    quint32 x11ActivationTimestamp_ = 0;

#ifdef QAKETERM_HAVE_X11
    void *x11Display_ = nullptr;
    unsigned long x11RootWindow_ = 0;
    struct X11Binding {
        unsigned int keycode = 0;
        unsigned int modifiers = 0;
        bool keyDown = false;
    };
    QList<X11Binding> x11Bindings_;
    unsigned int x11NumLockMask_ = 0;
    QSocketNotifier *x11Notifier_ = nullptr;
#endif
};
