#include "GlobalShortcutManager.h"

#include <QByteArray>
#include <QDBusArgument>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusVariant>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QGuiApplication>
#include <QVariantMap>
#include <QStringList>
#include <QUuid>

#ifdef QAKETERM_HAVE_X11
#include <QSocketNotifier>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#undef None
#endif

struct PortalShortcutEntry
{
    QString id;
    QVariantMap properties;
};

Q_DECLARE_METATYPE(PortalShortcutEntry)

QDBusArgument &operator<<(QDBusArgument &argument, const PortalShortcutEntry &entry)
{
    argument.beginStructure();
    argument << entry.id;
    argument.beginMap(QMetaType::fromType<QString>(), QMetaType::fromType<QDBusVariant>());
    for (auto it = entry.properties.cbegin(); it != entry.properties.cend(); ++it) {
        argument.beginMapEntry();
        argument << it.key() << QDBusVariant(it.value());
        argument.endMapEntry();
    }
    argument.endMap();
    argument.endStructure();
    return argument;
}

const QDBusArgument &operator>>(const QDBusArgument &argument, PortalShortcutEntry &entry)
{
    argument.beginStructure();
    argument >> entry.id;
    argument.beginMap();
    entry.properties.clear();
    while (!argument.atEnd()) {
        QString key;
        QDBusVariant value;
        argument.beginMapEntry();
        argument >> key >> value;
        argument.endMapEntry();
        entry.properties.insert(key, value.variant());
    }
    argument.endMap();
    argument.endStructure();
    return argument;
}


namespace {

const QString kPortalService = QStringLiteral("org.freedesktop.portal.Desktop");
const QString kPortalPath = QStringLiteral("/org/freedesktop/portal/desktop");
const QString kGlobalShortcutsInterface =
    QStringLiteral("org.freedesktop.portal.GlobalShortcuts");
const QString kRequestInterface = QStringLiteral("org.freedesktop.portal.Request");
const QString kSessionInterface = QStringLiteral("org.freedesktop.portal.Session");

QString xkbKeyName(QString key)
{
    if (key.size() == 1 && key.at(0).isLetter() && key.at(0).unicode() <= 0x00FF) {
        return key.toLower();
    }
    if (key == QStringLiteral("Space")) return QStringLiteral("space");
    if (key == QStringLiteral("Enter")) return QStringLiteral("Return");
    if (key == QStringLiteral("Esc")) return QStringLiteral("Escape");
    if (key == QStringLiteral("Backspace")) return QStringLiteral("BackSpace");
    if (key == QStringLiteral("PgUp") || key == QStringLiteral("PageUp")) {
        return QStringLiteral("Prior");
    }
    if (key == QStringLiteral("PgDown") || key == QStringLiteral("PageDown")) {
        return QStringLiteral("Next");
    }
    if (key == QStringLiteral("Plus")) return QStringLiteral("plus");
    if (key == QStringLiteral("Minus")) return QStringLiteral("minus");
    if (key == QStringLiteral("Equal")) return QStringLiteral("equal");
    if (key == QStringLiteral("Comma")) return QStringLiteral("comma");
    if (key == QStringLiteral("Period")) return QStringLiteral("period");
    if (key == QStringLiteral("Slash")) return QStringLiteral("slash");
    if (key == QStringLiteral("Semicolon")) return QStringLiteral("semicolon");
    if (key == QStringLiteral("QuoteLeft")) return QStringLiteral("grave");
    if (key == QStringLiteral("Apostrophe")) return QStringLiteral("apostrophe");
    if (key == QStringLiteral("BracketLeft")) return QStringLiteral("bracketleft");
    if (key == QStringLiteral("BracketRight")) return QStringLiteral("bracketright");
    if (key == QStringLiteral("Backslash")) return QStringLiteral("backslash");
    return key;
}

QString xdgTrigger(const QKeySequence &sequence)
{
    QStringList parts = sequence.toString(QKeySequence::PortableText).split(QLatin1Char('+'));
    if (parts.isEmpty()) {
        return {};
    }
    for (qsizetype i = 0; i + 1 < parts.size(); ++i) {
        const QString modifier = parts.at(i).toLower();
        if (modifier == QStringLiteral("meta") || modifier == QStringLiteral("super")) {
            parts[i] = QStringLiteral("LOGO");
        } else {
            parts[i] = modifier.toUpper();
        }
    }
    parts.last() = xkbKeyName(parts.constLast());
    return parts.join(QLatin1Char('+'));
}

#ifdef QAKETERM_HAVE_X11
int lastX11Error = 0;

int captureX11Error(Display *, XErrorEvent *event)
{
    lastX11Error = event->error_code;
    return 0;
}

unsigned int x11NumLockMask(Display *display)
{
    const KeyCode numLockCode = XKeysymToKeycode(display, XK_Num_Lock);
    if (numLockCode == 0) {
        return 0;
    }
    XModifierKeymap *mapping = XGetModifierMapping(display);
    if (!mapping) {
        return 0;
    }
    unsigned int mask = 0;
    for (int modifier = 0; modifier < 8; ++modifier) {
        for (int slot = 0; slot < mapping->max_keypermod; ++slot) {
            if (mapping->modifiermap[modifier * mapping->max_keypermod + slot] == numLockCode) {
                mask = 1U << modifier;
                break;
            }
        }
    }
    XFreeModifiermap(mapping);
    return mask;
}

KeySym x11KeySym(const QString &name)
{
    const QString candidate = xkbKeyName(name);
    QByteArray bytes = candidate.toLatin1();
    KeySym symbol = XStringToKeysym(bytes.constData());
    if (symbol == NoSymbol) {
        bytes = candidate.toLower().toLatin1();
        symbol = XStringToKeysym(bytes.constData());
    }
    return symbol;
}
#endif

} // namespace

GlobalShortcutManager::GlobalShortcutManager(QDBusConnection bus, QObject *parent)
    : QObject(parent), bus_(bus.isConnected() ? bus : QDBusConnection::sessionBus())
{
    qDBusRegisterMetaType<PortalShortcutEntry>();
    if (bus_.isConnected()) {
        bus_.connect(kPortalService, kPortalPath, kGlobalShortcutsInterface,
                     QStringLiteral("Activated"), this,
                     SLOT(handleActivated(QDBusObjectPath,QString,qulonglong,QVariantMap)));
        bus_.connect(kPortalService, kPortalPath, kGlobalShortcutsInterface,
                     QStringLiteral("ShortcutsChanged"),
                     QStringLiteral("oa(sa{sv})"), this,
                     SLOT(handleShortcutsChanged(QDBusMessage)));
    }
}

GlobalShortcutManager::~GlobalShortcutManager()
{
    unregisterShortcut();
    closeSession();
#ifdef QAKETERM_HAVE_X11
    delete x11Notifier_;
    x11Notifier_ = nullptr;
    if (x11Display_) {
        XCloseDisplay(static_cast<Display *>(x11Display_));
        x11Display_ = nullptr;
    }
#endif
}

void GlobalShortcutManager::registerShortcut(const QKeySequence &sequence)
{
    if (requestedSequence_ == sequence
        && (registered_ || pendingOperation_ != PendingOperation::None)) {
        return;
    }

    const bool bindingChanged = requestedSequence_ != sequence;
    requestedSequence_ = sequence;
    if (sequence.isEmpty()) {
        unregisterShortcut();
        return;
    }
    if (pendingOperation_ != PendingOperation::None) {
        return;
    }

    if (bindingChanged) {
        const bool wasRegistered = registered_;
        unregisterX11Shortcut();
        registered_ = false;
        portalRegistered_ = false;
        closeSession();
        if (wasRegistered) {
            emit registrationChanged(false);
        }
    }

#ifdef QAKETERM_HAVE_X11
    if (QGuiApplication::platformName().compare(QStringLiteral("xcb"),
                                                 Qt::CaseInsensitive) == 0) {
        if (registerX11Shortcut(sequence)) {
            registered_ = true;
            emit registrationChanged(true);
            return;
        }
    }
#endif

    if (!bus_.isConnected()) {
        fail(tr("No supported global-shortcut backend could register the selected key."));
        return;
    }
    if (sessionHandle_.path().isEmpty()) {
        createSession();
    }
}

void GlobalShortcutManager::unregisterShortcut()
{
    requestedSequence_ = QKeySequence();
    unregisterX11Shortcut();
    const bool wasRegistered = registered_;
    registered_ = false;
    portalRegistered_ = false;
    if (wasRegistered) {
        emit registrationChanged(false);
    }
    if (pendingOperation_ == PendingOperation::None) {
        closeSession();
    }
}

bool GlobalShortcutManager::isRegistered() const
{
    return registered_;
}

void GlobalShortcutManager::createSession()
{
    const QString token = QUuid::createUuid().toString(QUuid::Id128);
    QVariantMap options;
    options.insert(QStringLiteral("handle_token"), QStringLiteral("qaketerm_create_%1").arg(token));
    options.insert(QStringLiteral("session_handle_token"),
                   QStringLiteral("qaketerm_session_%1").arg(token));

    pendingOperation_ = PendingOperation::CreateSession;
    QDBusMessage message = QDBusMessage::createMethodCall(
        kPortalService, kPortalPath, kGlobalShortcutsInterface,
        QStringLiteral("CreateSession"));
    message << options;
    auto *watcher = new QDBusPendingCallWatcher(bus_.asyncCall(message), this);
    connect(watcher, &QDBusPendingCallWatcher::finished,
            this, &GlobalShortcutManager::createSessionFinished);
}

void GlobalShortcutManager::createSessionFinished(QDBusPendingCallWatcher *watcher)
{
    QDBusPendingReply<QDBusObjectPath> reply = *watcher;
    watcher->deleteLater();
    if (reply.isError()) {
        pendingOperation_ = PendingOperation::None;
        fail(tr("Could not create a desktop global-shortcut session: %1")
                 .arg(reply.error().message()));
        return;
    }
    watchRequest(reply.value(), PendingOperation::CreateSession);
}

void GlobalShortcutManager::bindShortcut()
{
    if (requestedSequence_.isEmpty() || sessionHandle_.path().isEmpty()) {
        return;
    }

    QVariantMap properties;
    properties.insert(QStringLiteral("description"), tr("Show or hide QakeTerm"));
    properties.insert(QStringLiteral("preferred_trigger"), xdgTrigger(requestedSequence_));
    const PortalShortcutEntry entry{QStringLiteral("toggle-quake-mode"), properties};

    QDBusArgument shortcutArray;
    shortcutArray.beginArray(qMetaTypeId<PortalShortcutEntry>());
    shortcutArray << entry;
    shortcutArray.endArray();

    pendingOperation_ = PendingOperation::BindShortcuts;
    bindingSequence_ = requestedSequence_;
    QDBusMessage message = QDBusMessage::createMethodCall(
        kPortalService, kPortalPath, kGlobalShortcutsInterface,
        QStringLiteral("BindShortcuts"));
    message << QVariant::fromValue(sessionHandle_)
            << QVariant::fromValue(shortcutArray)
            << QString()
            << QVariantMap();

    auto *watcher = new QDBusPendingCallWatcher(bus_.asyncCall(message), this);
    connect(watcher, &QDBusPendingCallWatcher::finished,
            this, &GlobalShortcutManager::bindShortcutsFinished);
}

void GlobalShortcutManager::bindShortcutsFinished(QDBusPendingCallWatcher *watcher)
{
    QDBusPendingReply<QDBusObjectPath> reply = *watcher;
    watcher->deleteLater();
    if (reply.isError()) {
        pendingOperation_ = PendingOperation::None;
        fail(tr("Could not request the global shortcut: %1").arg(reply.error().message()));
        closeSession();
        return;
    }
    watchRequest(reply.value(), PendingOperation::BindShortcuts);
}

void GlobalShortcutManager::watchRequest(const QDBusObjectPath &requestPath,
                                         PendingOperation operation)
{
    requestPath_ = requestPath.path();
    pendingOperation_ = operation;
    if (!bus_.connect(kPortalService, requestPath_, kRequestInterface,
                      QStringLiteral("Response"), this,
                      SLOT(handleRequestResponse(uint,QVariantMap)))) {
        pendingOperation_ = PendingOperation::None;
        fail(tr("Could not subscribe to the desktop shortcut registration response."));
    }
}

void GlobalShortcutManager::handleRequestResponse(uint response, const QVariantMap &results)
{
    if (!requestPath_.isEmpty()) {
        bus_.disconnect(kPortalService, requestPath_, kRequestInterface,
                        QStringLiteral("Response"), this,
                        SLOT(handleRequestResponse(uint,QVariantMap)));
    }
    requestPath_.clear();

    const PendingOperation operation = pendingOperation_;
    pendingOperation_ = PendingOperation::None;
    if (response != 0) {
        if (operation == PendingOperation::BindShortcuts
            && !requestedSequence_.isEmpty() && bindingSequence_ != requestedSequence_) {
            closeSession();
            createSession();
            return;
        }
        fail(response == 1 ? tr("The desktop cancelled the global shortcut request.")
                           : tr("The desktop denied or failed the global shortcut request."));
        if (operation == PendingOperation::BindShortcuts || requestedSequence_.isEmpty()) {
            closeSession();
        }
        return;
    }

    if (operation == PendingOperation::CreateSession) {
        const QVariant sessionValue = results.value(QStringLiteral("session_handle"));
        if (sessionValue.canConvert<QDBusObjectPath>()) {
            sessionHandle_ = qvariant_cast<QDBusObjectPath>(sessionValue);
        } else if (!sessionValue.toString().isEmpty()) {
            sessionHandle_ = QDBusObjectPath(sessionValue.toString());
        } else {
            sessionHandle_ = QDBusObjectPath();
        }
        if (sessionHandle_.path().isEmpty()) {
            fail(tr("The desktop returned an empty global-shortcut session."));
            return;
        }
        sessionSignalPath_ = sessionHandle_.path();
        bus_.connect(kPortalService, sessionSignalPath_, kSessionInterface,
                     QStringLiteral("Closed"), this,
                     SLOT(handleSessionClosed(QVariantMap)));
        if (requestedSequence_.isEmpty()) {
            closeSession();
        } else {
            bindShortcut();
        }
        return;
    }

    if (operation == PendingOperation::BindShortcuts) {
        if (requestedSequence_.isEmpty()) {
            closeSession();
            return;
        }
        const QVariant shortcutsValue = results.value(QStringLiteral("shortcuts"));
        if (!shortcutsValue.canConvert<QDBusArgument>()) {
            fail(tr("The desktop did not return the bound global shortcut."));
            closeSession();
            return;
        }
        QDBusArgument shortcuts = shortcutsValue.value<QDBusArgument>();
        shortcuts.beginArray();
        bool shortcutBound = false;
        while (!shortcuts.atEnd()) {
            PortalShortcutEntry entry;
            shortcuts >> entry;
            shortcutBound = shortcutBound
                || entry.id == QStringLiteral("toggle-quake-mode");
        }
        shortcuts.endArray();
        if (!shortcutBound) {
            fail(tr("The desktop did not bind the requested Quake mode shortcut."));
            closeSession();
            return;
        }
        const bool changed = !registered_;
        registered_ = true;
        portalRegistered_ = true;
        if (changed) {
            emit registrationChanged(true);
        }
        if (bindingSequence_ != requestedSequence_) {
            registered_ = false;
            portalRegistered_ = false;
            closeSession();
            emit registrationChanged(false);
            createSession();
        }
    }
}

void GlobalShortcutManager::handleActivated(const QDBusObjectPath &sessionHandle,
                                            const QString &shortcutId,
                                            qulonglong,
                                            const QVariantMap &options)
{
    if (portalRegistered_ && sessionHandle.path() == sessionHandle_.path()
        && shortcutId == QStringLiteral("toggle-quake-mode")) {
        emit activated(options.value(QStringLiteral("activation_token")).toString());
    }
}

void GlobalShortcutManager::handleShortcutsChanged(const QDBusMessage &message)
{
    // Complex D-Bus arrays arrive as QDBusArgument values, but QDBusArgument
    // itself has no fixed wire signature and cannot be a typed slot parameter.
    if (!portalRegistered_ || message.signature() != QStringLiteral("oa(sa{sv})")) {
        return;
    }
    const auto arguments = message.arguments();
    if (arguments.size() != 2 || !arguments.at(0).canConvert<QDBusObjectPath>()
        || !arguments.at(1).canConvert<QDBusArgument>()) {
        return;
    }
    const auto sessionHandle = arguments.at(0).value<QDBusObjectPath>();
    if (sessionHandle.path() != sessionHandle_.path()) {
        return;
    }

    QDBusArgument shortcuts = arguments.at(1).value<QDBusArgument>();
    shortcuts.beginArray();
    bool shortcutBound = false;
    while (!shortcuts.atEnd()) {
        PortalShortcutEntry entry;
        shortcuts >> entry;
        shortcutBound = shortcutBound || entry.id == QStringLiteral("toggle-quake-mode");
    }
    shortcuts.endArray();
    if (shortcutBound) {
        return;
    }

    const bool wasRegistered = registered_;
    registered_ = false;
    portalRegistered_ = false;
    closeSession();
    if (wasRegistered) {
        emit registrationChanged(false);
    }
    emit sessionClosed();
    emit errorOccurred(tr("The desktop removed the Quake mode global shortcut."));
}

void GlobalShortcutManager::handleSessionClosed(const QVariantMap &)
{
    if (!sessionSignalPath_.isEmpty() && bus_.isConnected()) {
        bus_.disconnect(kPortalService, sessionSignalPath_, kSessionInterface,
                        QStringLiteral("Closed"), this,
                        SLOT(handleSessionClosed(QVariantMap)));
    }
    sessionSignalPath_.clear();
    sessionHandle_ = QDBusObjectPath();
    portalRegistered_ = false;
    if (registered_) {
        registered_ = false;
        emit registrationChanged(false);
    }
    emit sessionClosed();
    emit errorOccurred(tr("The desktop closed the global-shortcut session."));
}

void GlobalShortcutManager::closeSession()
{
    if (!sessionSignalPath_.isEmpty() && bus_.isConnected()) {
        bus_.disconnect(kPortalService, sessionSignalPath_, kSessionInterface,
                        QStringLiteral("Closed"), this,
                        SLOT(handleSessionClosed(QVariantMap)));
    }
    sessionSignalPath_.clear();
    if (sessionHandle_.path().isEmpty() || !bus_.isConnected()) {
        sessionHandle_ = QDBusObjectPath();
        portalRegistered_ = false;
        return;
    }
    QDBusMessage message = QDBusMessage::createMethodCall(
        kPortalService, sessionHandle_.path(), kSessionInterface, QStringLiteral("Close"));
    bus_.asyncCall(message);
    sessionHandle_ = QDBusObjectPath();
    portalRegistered_ = false;
}

void GlobalShortcutManager::fail(const QString &message)
{
    if (registered_) {
        registered_ = false;
        emit registrationChanged(false);
    }
    portalRegistered_ = false;
    emit errorOccurred(message);
}

bool GlobalShortcutManager::registerX11Shortcut(const QKeySequence &sequence)
{
#ifdef QAKETERM_HAVE_X11
    if (!x11Display_) {
        Display *display = XOpenDisplay(nullptr);
        if (!display) {
            return false;
        }
        x11Display_ = display;
        x11RootWindow_ = DefaultRootWindow(display);
        x11NumLockMask_ = x11NumLockMask(display);
        x11Notifier_ = new QSocketNotifier(ConnectionNumber(display), QSocketNotifier::Read, this);
        connect(x11Notifier_, &QSocketNotifier::activated, this,
                [this] { processX11Events(); });
    }

    const QStringList parts = sequence.toString(QKeySequence::PortableText).split(QLatin1Char('+'));
    if (parts.isEmpty()) {
        return false;
    }
    const KeySym symbol = x11KeySym(parts.constLast());
    if (symbol == NoSymbol) {
        return false;
    }

    const QKeyCombination combination = sequence[0];
    const Qt::KeyboardModifiers modifiers = combination.keyboardModifiers();
    unsigned int xModifiers = 0;
    if (modifiers.testFlag(Qt::ControlModifier)) xModifiers |= ControlMask;
    if (modifiers.testFlag(Qt::ShiftModifier)) xModifiers |= ShiftMask;
    if (modifiers.testFlag(Qt::AltModifier)) xModifiers |= Mod1Mask;
    if (modifiers.testFlag(Qt::MetaModifier)) xModifiers |= Mod4Mask;

    Display *display = static_cast<Display *>(x11Display_);
    const KeyCode keycode = XKeysymToKeycode(display, symbol);
    if (keycode == 0) {
        return false;
    }

    const unsigned int lockMasks[] = {0, LockMask, x11NumLockMask_,
                                      LockMask | x11NumLockMask_};
    XSync(display, False);
    lastX11Error = 0;
    XErrorHandler previousHandler = XSetErrorHandler(captureX11Error);
    for (int i = 0; i < 4; ++i) {
        bool duplicate = false;
        for (int previous = 0; previous < i; ++previous) {
            duplicate = duplicate || lockMasks[previous] == lockMasks[i];
        }
        if (!duplicate) {
            XGrabKey(display, keycode, xModifiers | lockMasks[i],
                     static_cast<Window>(x11RootWindow_), False, GrabModeAsync, GrabModeAsync);
        }
    }
    XSync(display, False);
    XSetErrorHandler(previousHandler);
    if (lastX11Error != 0) {
        for (int i = 0; i < 4; ++i) {
            bool duplicate = false;
            for (int previous = 0; previous < i; ++previous) {
                duplicate = duplicate || lockMasks[previous] == lockMasks[i];
            }
            if (!duplicate) {
                XUngrabKey(display, keycode, xModifiers | lockMasks[i],
                           static_cast<Window>(x11RootWindow_));
            }
        }
        XSync(display, False);
        return false;
    }

    x11Keycode_ = keycode;
    x11Modifiers_ = xModifiers;
    x11Registered_ = true;
    return true;
#else
    Q_UNUSED(sequence)
    return false;
#endif
}

void GlobalShortcutManager::unregisterX11Shortcut()
{
#ifdef QAKETERM_HAVE_X11
    if (!x11Display_ || !x11Registered_) {
        return;
    }
    Display *display = static_cast<Display *>(x11Display_);
    const unsigned int lockMasks[] = {0, LockMask, x11NumLockMask_,
                                      LockMask | x11NumLockMask_};
    for (int i = 0; i < 4; ++i) {
        bool duplicate = false;
        for (int previous = 0; previous < i; ++previous) {
            duplicate = duplicate || lockMasks[previous] == lockMasks[i];
        }
        if (!duplicate) {
            XUngrabKey(display, x11Keycode_, x11Modifiers_ | lockMasks[i],
                       static_cast<Window>(x11RootWindow_));
        }
    }
    XSync(display, False);
    x11Registered_ = false;
    x11KeyDown_ = false;
    x11Keycode_ = 0;
    x11Modifiers_ = 0;
#endif
}

void GlobalShortcutManager::processX11Events()
{
#ifdef QAKETERM_HAVE_X11
    if (!x11Display_) {
        return;
    }
    Display *display = static_cast<Display *>(x11Display_);
    while (XPending(display) > 0) {
        XEvent event;
        XNextEvent(display, &event);
        if (!x11Registered_ || event.xkey.keycode != x11Keycode_) {
            continue;
        }
        if (event.type == KeyRelease) {
            if (XPending(display) > 0) {
                XEvent nextEvent;
                XPeekEvent(display, &nextEvent);
                if (nextEvent.type == KeyPress
                    && nextEvent.xkey.keycode == event.xkey.keycode
                    && nextEvent.xkey.time == event.xkey.time) {
                    XNextEvent(display, &nextEvent);
                    continue;
                }
            }
            x11KeyDown_ = false;
        } else if (event.type == KeyPress && !x11KeyDown_) {
            x11KeyDown_ = true;
            emit activated(QString());
        }
    }
#endif
}
