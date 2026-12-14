#pragma once

#include <QObject>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusObjectPath>
#include <QKeySequence>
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

    void registerShortcut(const QKeySequence &sequence);
    void unregisterShortcut();
    bool isRegistered() const;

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
    void handleShortcutsChanged(const QDBusObjectPath &sessionHandle,
                                const QDBusArgument &shortcuts);
    void handleSessionClosed(const QVariantMap &details);

private:
    enum class PendingOperation { None, CreateSession, BindShortcuts };

    void createSession();
    void bindShortcut();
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
    QKeySequence requestedSequence_;
    QKeySequence bindingSequence_;
    PendingOperation pendingOperation_ = PendingOperation::None;
    bool registered_ = false;
    bool portalRegistered_ = false;

#ifdef QAKETERM_HAVE_X11
    void *x11Display_ = nullptr;
    unsigned long x11RootWindow_ = 0;
    unsigned int x11Keycode_ = 0;
    unsigned int x11Modifiers_ = 0;
    unsigned int x11NumLockMask_ = 0;
    QSocketNotifier *x11Notifier_ = nullptr;
    bool x11Registered_ = false;
    bool x11KeyDown_ = false;
#endif
};
