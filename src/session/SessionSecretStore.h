#pragma once

#include <QByteArray>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusReply>
#include <QDBusVariant>
#include <QDialog>
#include <QDialogButtonBox>
#include <QEventLoop>
#include <QLabel>
#include <QMap>
#include <QProcess>
#include <QScopeGuard>
#include <QStandardPaths>
#include <QStringList>
#include <QTimer>
#include <QVariantMap>
#include <QVBoxLayout>
#include <utility>

// Secret Service backend. Prefer secret-tool/libsecret when installed because
// it handles encrypted transfer and service prompts. Otherwise use the standard
// org.freedesktop.secrets D-Bus API directly. Never fall back to a plaintext file.
namespace SessionSecretStore {

struct NativeSecret
{
    QDBusObjectPath session;
    QByteArray parameters;
    QByteArray value;
    QString contentType;
};

inline QDBusArgument &operator<<(QDBusArgument &argument, const NativeSecret &secret)
{
    argument.beginStructure();
    argument << secret.session << secret.parameters << secret.value << secret.contentType;
    argument.endStructure();
    return argument;
}

inline const QDBusArgument &operator>>(const QDBusArgument &argument, NativeSecret &secret)
{
    argument.beginStructure();
    argument >> secret.session >> secret.parameters >> secret.value >> secret.contentType;
    argument.endStructure();
    return argument;
}

} // namespace SessionSecretStore

Q_DECLARE_METATYPE(SessionSecretStore::NativeSecret)

namespace SessionSecretStore {

inline constexpr auto serviceName = "org.freedesktop.secrets";
inline constexpr auto servicePath = "/org/freedesktop/secrets";
inline constexpr auto serviceInterface = "org.freedesktop.Secret.Service";
inline constexpr auto collectionInterface = "org.freedesktop.Secret.Collection";
inline constexpr auto itemInterface = "org.freedesktop.Secret.Item";
inline constexpr auto sessionInterface = "org.freedesktop.Secret.Session";
inline constexpr auto promptInterface = "org.freedesktop.Secret.Prompt";
inline constexpr auto propertiesInterface = "org.freedesktop.DBus.Properties";
inline constexpr auto introspectInterface = "org.freedesktop.DBus.Introspectable";

inline QString executable()
{
    return QStandardPaths::findExecutable(QStringLiteral("secret-tool"));
}

inline void registerNativeTypes()
{
    static const bool registered = [] {
        qDBusRegisterMetaType<NativeSecret>();
        qDBusRegisterMetaType<QMap<QString, QString>>();
        qDBusRegisterMetaType<QList<QDBusObjectPath>>();
        return true;
    }();
    Q_UNUSED(registered);
}

inline bool nativeAvailable()
{
    if (qEnvironmentVariableIsSet("QAKETERM_TEST_DISABLE_SECRET_SERVICE"))
        return false;
    const auto bus = QDBusConnection::sessionBus();
    auto *interface = bus.interface();
    if (!bus.isConnected() || !interface)
        return false;
    const auto registered = interface->isServiceRegistered(QString::fromLatin1(serviceName));
    if (registered.isValid() && registered.value())
        return true;
    const auto activatable = interface->activatableServiceNames();
    return activatable.isValid() && activatable.value().contains(QString::fromLatin1(serviceName));
}

inline bool available() { return !executable().isEmpty() || nativeAvailable(); }

inline void wipe(QByteArray &value) { value.fill('\0'); value.clear(); }
inline void wipe(QString &value) { value.fill(QChar(u'\0')); value.clear(); }

struct Result
{
    bool ok = false;
    QByteArray output;
};

inline Result invoke(const QStringList &args, QByteArray input, QWidget *parent)
{
    const QString program = executable();
    if (program.isEmpty()) {
        wipe(input);
        return {};
    }
    // Run asynchronously while a modal, cancellable dialog protects the
    // owning widget from user interaction. Unlock prompts may take a while.
    QDialog progress(parent);
    progress.setWindowTitle(QObject::tr("Password storage"));
    auto *layout = new QVBoxLayout(&progress);
    auto *label = new QLabel(QObject::tr("Accessing the system password store. Unlock it or allow access if prompted."), &progress);
    label->setWordWrap(true);
    layout->addWidget(label);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, &progress);
    layout->addWidget(buttons);
    progress.resize(420, progress.sizeHint().height());

    QProcess process;
    process.setProcessChannelMode(QProcess::SeparateChannels);
    QTimer timeout;
    timeout.setSingleShot(true);
    bool ok = false;
    bool inputOk = true;
    bool finished = false;
    QObject::connect(buttons, &QDialogButtonBox::rejected, &progress, &QDialog::reject);
    QObject::connect(&timeout, &QTimer::timeout, &progress, &QDialog::reject);
    QObject::connect(&process, &QProcess::started, &progress, [&] {
        if (!input.isEmpty()) {
            inputOk = process.write(input) == input.size();
            wipe(input);
        }
        process.closeWriteChannel();
        if (!inputOk)
            process.kill();
    });
    QObject::connect(&process, qOverload<int, QProcess::ExitStatus>(&QProcess::finished),
        &progress, [&](int code, QProcess::ExitStatus status) {
            finished = true;
            ok = inputOk && status == QProcess::NormalExit && code == 0;
            progress.accept();
        });
    QObject::connect(&process, &QProcess::errorOccurred, &progress, [&](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            finished = true;
            progress.accept();
        } else if (error == QProcess::WriteError || error == QProcess::ReadError) {
            inputOk = false;
            progress.reject();
        }
    });
    QTimer::singleShot(0, &progress, [&] {
        timeout.start(60000);
        process.start(program, args);
    });
    const int answer = progress.exec();
    timeout.stop();
    const bool success = answer == QDialog::Accepted && finished && ok;
    QObject::disconnect(&process, nullptr, &progress, nullptr);
    if (process.state() != QProcess::NotRunning) {
        process.kill();
        process.waitForFinished(1000);
    }
    wipe(input);
    auto output = process.readAllStandardOutput();
    auto errors = process.readAllStandardError();
    wipe(errors); // Never show raw output from the credential helper.
    if (!success || output.size() > 4096) {
        wipe(output);
        return {};
    }
    return {true, std::move(output)};
}

inline QStringList attributes(const QString &key)
{
    return {QStringLiteral("application"), QStringLiteral("io.github.pitriss.qaketerm"),
        QStringLiteral("credential-key"), key};
}

inline QMap<QString, QString> nativeAttributes(const QString &key)
{
    return {{QStringLiteral("application"), QStringLiteral("io.github.pitriss.qaketerm")},
            {QStringLiteral("credential-key"), key}};
}

inline bool validReply(const QDBusMessage &reply, int arguments)
{
    return reply.type() != QDBusMessage::ErrorMessage && reply.arguments().size() == arguments;
}

inline QDBusObjectPath objectPath(const QVariant &value)
{
    return value.canConvert<QDBusObjectPath>() ? value.value<QDBusObjectPath>() : QDBusObjectPath();
}

inline QVariant unwrapVariant(const QVariant &value)
{
    return value.canConvert<QDBusVariant>() ? value.value<QDBusVariant>().variant() : value;
}

inline QList<QDBusObjectPath> objectPaths(const QVariant &input)
{
    const QVariant value = unwrapVariant(input);
    if (value.canConvert<QList<QDBusObjectPath>>())
        return value.value<QList<QDBusObjectPath>>();
    if (!value.canConvert<QDBusArgument>())
        return {};
    QList<QDBusObjectPath> result;
    auto argument = value.value<QDBusArgument>();
    argument.beginArray();
    while (!argument.atEnd()) {
        QDBusObjectPath path;
        argument >> path;
        result.append(path);
    }
    argument.endArray();
    return result;
}

inline bool nativeSecret(const QVariant &value, NativeSecret &secret)
{
    if (value.canConvert<NativeSecret>()) {
        secret = value.value<NativeSecret>();
        return true;
    }
    if (!value.canConvert<QDBusArgument>())
        return false;
    auto argument = value.value<QDBusArgument>();
    argument >> secret;
    return true;
}

inline QDBusObjectPath openNativeSession()
{
    registerNativeTypes();
    const auto bus = QDBusConnection::sessionBus();
    QDBusInterface service(QString::fromLatin1(serviceName), QString::fromLatin1(servicePath),
                           QString::fromLatin1(serviceInterface), bus);
    const auto reply = service.call(QStringLiteral("OpenSession"), QStringLiteral("plain"),
        QVariant::fromValue(QDBusVariant(QVariant(QString()))));
    if (!validReply(reply, 2))
        return {};
    return objectPath(reply.arguments().at(1));
}

inline void closeNativeSession(const QDBusObjectPath &session)
{
    if (session.path().isEmpty() || session.path() == QStringLiteral("/"))
        return;
    QDBusInterface object(QString::fromLatin1(serviceName), session.path(),
                          QString::fromLatin1(sessionInterface), QDBusConnection::sessionBus());
    object.call(QDBus::NoBlock, QStringLiteral("Close"));
}

struct SearchResult
{
    QList<QDBusObjectPath> unlocked;
    QList<QDBusObjectPath> locked;
    bool ok = false;
};

inline SearchResult searchNative(const QString &key)
{
    registerNativeTypes();
    QDBusInterface service(QString::fromLatin1(serviceName), QString::fromLatin1(servicePath),
                           QString::fromLatin1(serviceInterface), QDBusConnection::sessionBus());
    const auto reply = service.call(QStringLiteral("SearchItems"), QVariant::fromValue(nativeAttributes(key)));
    if (!validReply(reply, 2))
        return {};
    return {objectPaths(reply.arguments().at(0)), objectPaths(reply.arguments().at(1)), true};
}

inline int nativeLocked(const QDBusObjectPath &path, const char *interfaceName)
{
    QDBusInterface properties(QString::fromLatin1(serviceName), path.path(),
                              QString::fromLatin1(propertiesInterface), QDBusConnection::sessionBus());
    const auto reply = properties.call(QStringLiteral("Get"), QString::fromLatin1(interfaceName),
                                       QStringLiteral("Locked"));
    if (!validReply(reply, 1))
        return -1;
    const auto value = unwrapVariant(reply.arguments().at(0));
    return value.canConvert<bool>() ? (value.toBool() ? 1 : 0) : -1;
}

inline bool nativePromptExists(const QDBusObjectPath &prompt)
{
    QDBusInterface object(QString::fromLatin1(serviceName), prompt.path(),
                          QString::fromLatin1(introspectInterface), QDBusConnection::sessionBus());
    const auto reply = object.call(QStringLiteral("Introspect"));
    return reply.type() != QDBusMessage::ErrorMessage;
}

template <typename Predicate>
inline bool runNativePrompt(const QDBusObjectPath &prompt, Predicate done)
{
    if (prompt.path().isEmpty() || prompt.path() == QStringLiteral("/"))
        return done();
    QDBusInterface object(QString::fromLatin1(serviceName), prompt.path(),
                          QString::fromLatin1(promptInterface), QDBusConnection::sessionBus());
    const auto reply = object.call(QStringLiteral("Prompt"), QString());
    if (reply.type() == QDBusMessage::ErrorMessage)
        return false;

    bool success = done();
    if (success)
        return true;
    QEventLoop loop;
    QTimer poll;
    QTimer timeout;
    poll.setInterval(100);
    timeout.setSingleShot(true);
    QObject::connect(&poll, &QTimer::timeout, &loop, [&] {
        if (done()) {
            success = true;
            loop.quit();
        } else if (!nativePromptExists(prompt)) {
            // Prompt objects become invalid after Completed. Check once more
            // after the operation has settled before treating it as dismissed.
            success = done();
            loop.quit();
        }
    });
    QObject::connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
    poll.start();
    timeout.start(60000);
    loop.exec();
    if (!success)
        object.call(QDBus::NoBlock, QStringLiteral("Dismiss"));
    return success || done();
}

inline bool unlockNative(QList<QDBusObjectPath> &unlocked, const QList<QDBusObjectPath> &locked,
                         const char *interfaceName = itemInterface)
{
    if (locked.isEmpty())
        return true;
    QDBusInterface service(QString::fromLatin1(serviceName), QString::fromLatin1(servicePath),
                           QString::fromLatin1(serviceInterface), QDBusConnection::sessionBus());
    const auto reply = service.call(QStringLiteral("Unlock"), QVariant::fromValue(locked));
    if (!validReply(reply, 2))
        return false;
    const auto newlyUnlocked = objectPaths(reply.arguments().at(0));
    for (const auto &path : newlyUnlocked) {
        if (!unlocked.contains(path))
            unlocked.append(path);
    }
    QList<QDBusObjectPath> remaining;
    for (const auto &path : locked) {
        if (!newlyUnlocked.contains(path))
            remaining.append(path);
    }
    if (remaining.isEmpty())
        return true;
    const auto prompt = objectPath(reply.arguments().at(1));
    const bool ok = runNativePrompt(prompt, [&] {
        for (const auto &path : remaining) {
            if (nativeLocked(path, interfaceName) != 0)
                return false;
        }
        return true;
    });
    if (ok) {
        for (const auto &path : remaining) {
            if (!unlocked.contains(path))
                unlocked.append(path);
        }
    }
    return ok;
}

inline QList<QDBusObjectPath> nativeCollections()
{
    registerNativeTypes();
    QDBusInterface properties(QString::fromLatin1(serviceName), QString::fromLatin1(servicePath),
                              QString::fromLatin1(propertiesInterface), QDBusConnection::sessionBus());
    const auto reply = properties.call(QStringLiteral("Get"), QString::fromLatin1(serviceInterface),
                                       QStringLiteral("Collections"));
    return validReply(reply, 1) ? objectPaths(reply.arguments().at(0)) : QList<QDBusObjectPath>{};
}

inline QDBusObjectPath nativeStoreCollection()
{
    QDBusInterface service(QString::fromLatin1(serviceName), QString::fromLatin1(servicePath),
                           QString::fromLatin1(serviceInterface), QDBusConnection::sessionBus());
    const auto aliasReply = service.call(QStringLiteral("ReadAlias"), QStringLiteral("default"));
    if (validReply(aliasReply, 1)) {
        const auto alias = objectPath(aliasReply.arguments().at(0));
        if (!alias.path().isEmpty() && alias.path() != QStringLiteral("/"))
            return alias;
    }

    // KeePassXC can expose a perfectly usable Secret Service collection while
    // the default alias is temporarily absent. If there is exactly one usable
    // collection, selecting it is unambiguous. Never guess between databases.
    const auto collections = nativeCollections();
    if (collections.size() == 1)
        return collections.constFirst();
    QList<QDBusObjectPath> unlocked;
    for (const auto &path : collections) {
        if (nativeLocked(path, collectionInterface) == 0)
            unlocked.append(path);
    }
    return unlocked.size() == 1 ? unlocked.constFirst() : QDBusObjectPath();
}

inline bool nativeSecretValue(const QDBusObjectPath &itemPath, const QDBusObjectPath &session,
                              QByteArray &value)
{
    QDBusInterface item(QString::fromLatin1(serviceName), itemPath.path(),
                        QString::fromLatin1(itemInterface), QDBusConnection::sessionBus());
    const auto reply = item.call(QStringLiteral("GetSecret"), QVariant::fromValue(session));
    if (!validReply(reply, 1))
        return false;
    NativeSecret secret;
    if (!nativeSecret(reply.arguments().at(0), secret) || secret.session.path() != session.path()
        || secret.value.size() > 4096) {
        wipe(secret.value);
        return false;
    }
    value = std::move(secret.value);
    return true;
}

inline bool nativeStoredValueMatches(const QString &key, const QDBusObjectPath &session,
                                     const QByteArray &expected)
{
    auto found = searchNative(key);
    if (!found.ok || !unlockNative(found.unlocked, found.locked) || found.unlocked.isEmpty())
        return false;
    for (const auto &path : std::as_const(found.unlocked)) {
        QByteArray value;
        if (nativeSecretValue(path, session, value)) {
            const bool match = value == expected;
            wipe(value);
            if (match)
                return true;
        }
    }
    return false;
}

inline bool nativeStore(const QString &key, const QString &label, const QString &password)
{
    if (!nativeAvailable())
        return false;
    const auto collectionPath = nativeStoreCollection();
    if (collectionPath.path().isEmpty() || collectionPath.path() == QStringLiteral("/"))
        return false;
    QList<QDBusObjectPath> unlockedCollections;
    if (!unlockNative(unlockedCollections, {collectionPath}, collectionInterface))
        return false;

    const auto session = openNativeSession();
    if (session.path().isEmpty() || session.path() == QStringLiteral("/"))
        return false;
    auto close = qScopeGuard([&] { closeNativeSession(session); });
    QVariantMap properties;
    properties.insert(QStringLiteral("org.freedesktop.Secret.Item.Label"), label);
    properties.insert(QStringLiteral("org.freedesktop.Secret.Item.Attributes"),
                      QVariant::fromValue(nativeAttributes(key)));
    NativeSecret secret{session, {}, password.toUtf8(), QStringLiteral("text/plain; charset=utf8")};
    QByteArray expected = secret.value;
    auto wipeExpected = qScopeGuard([&] { wipe(expected); });
    QDBusInterface collection(QString::fromLatin1(serviceName), collectionPath.path(),
                              QString::fromLatin1(collectionInterface), QDBusConnection::sessionBus());
    const auto reply = collection.call(QStringLiteral("CreateItem"), properties,
        QVariant::fromValue(secret), true);
    wipe(secret.value);
    if (!validReply(reply, 2))
        return false;
    const auto item = objectPath(reply.arguments().at(0));
    const auto prompt = objectPath(reply.arguments().at(1));
    if (!item.path().isEmpty() && item.path() != QStringLiteral("/")
        && prompt.path() == QStringLiteral("/"))
        return true;
    if (prompt.path().isEmpty() || prompt.path() == QStringLiteral("/"))
        return false;
    return runNativePrompt(prompt, [&] { return nativeStoredValueMatches(key, session, expected); });
}

inline QString nativeLookup(const QString &key)
{
    if (!nativeAvailable())
        return {};
    const auto session = openNativeSession();
    if (session.path().isEmpty() || session.path() == QStringLiteral("/"))
        return {};
    auto close = qScopeGuard([&] { closeNativeSession(session); });
    auto found = searchNative(key);
    if (!found.ok || !unlockNative(found.unlocked, found.locked) || found.unlocked.isEmpty())
        return {};
    QByteArray value;
    if (!nativeSecretValue(found.unlocked.constFirst(), session, value))
        return {};
    QString password = QString::fromUtf8(value);
    auto roundTrip = password.toUtf8();
    if (roundTrip != value)
        wipe(password);
    wipe(roundTrip);
    wipe(value);
    return password;
}

inline bool nativeClear(const QString &key)
{
    if (!nativeAvailable())
        return false;
    auto found = searchNative(key);
    if (!found.ok || !unlockNative(found.unlocked, found.locked))
        return false;
    for (const auto &path : std::as_const(found.unlocked)) {
        QDBusInterface item(QString::fromLatin1(serviceName), path.path(),
                            QString::fromLatin1(itemInterface), QDBusConnection::sessionBus());
        const auto reply = item.call(QStringLiteral("Delete"));
        if (!validReply(reply, 1))
            return false;
        const auto prompt = objectPath(reply.arguments().at(0));
        if (prompt.path() != QStringLiteral("/")) {
            const bool removed = runNativePrompt(prompt, [&] {
                const auto current = searchNative(key);
                return current.ok && !current.unlocked.contains(path) && !current.locked.contains(path);
            });
            if (!removed)
                return false;
        }
    }
    return true;
}

inline bool store(const QString &key, const QString &label, const QString &password, QWidget *parent)
{
    if (executable().isEmpty())
        return nativeStore(key, label, password);
    // Piped input is stored verbatim by secret-tool; do not append a newline.
    QStringList args{QStringLiteral("store"), QStringLiteral("--label=") + label};
    args.append(attributes(key));
    auto result = invoke(args, password.toUtf8(), parent);
    wipe(result.output);
    return result.ok;
}

inline QString lookup(const QString &key, QWidget *parent)
{
    if (executable().isEmpty())
        return nativeLookup(key);
    QStringList args{QStringLiteral("lookup")};
    args.append(attributes(key));
    auto result = invoke(args, {}, parent);
    QString password;
    if (result.ok) {
        // secret-tool adds a newline only for a TTY, not for QProcess pipes.
        password = QString::fromUtf8(result.output);
        auto bytes = password.toUtf8();
        if (bytes != result.output)
            wipe(password);
        wipe(bytes);
    }
    wipe(result.output);
    return password;
}

inline bool clear(const QString &key, QWidget *parent)
{
    if (executable().isEmpty())
        return nativeClear(key);
    QStringList args{QStringLiteral("clear")};
    args.append(attributes(key));
    auto result = invoke(args, {}, parent);
    wipe(result.output);
    return result.ok;
}

} // namespace SessionSecretStore
