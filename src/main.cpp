#include "app/MainWindow.h"
#include "config/ColorSchemeCatalog.h"
#include "config/ProfileStore.h"
#include "session/SessionUriRouter.h"
#include "session/SessionInstance.h"
#include "session/SessionInstanceLock.h"
#include "session/SessionProvider.h"
#include "session/SessionProviderRegistry.h"

#include <QApplication>
#include <QGuiApplication>
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QMessageBox>
#include <QStringList>
#include <QTextStream>
#include <QVariantMap>
#include <cstdio>
#include <cstring>

namespace {

const QString kDesktopApplicationId = QStringLiteral("io.github.pitriss.qaketerm");

QDBusConnection createPortalConnection()
{
    return QDBusConnection::connectToBus(QDBusConnection::SessionBus,
                                         QStringLiteral("qaketerm-global-shortcuts"));
}

void registerDesktopPortalApplicationId(const QDBusConnection &bus)
{
    if (!bus.isConnected()) {
        return;
    }

    QDBusMessage message = QDBusMessage::createMethodCall(
        QStringLiteral("org.freedesktop.portal.Desktop"),
        QStringLiteral("/org/freedesktop/portal/desktop"),
        QStringLiteral("org.freedesktop.host.portal.Registry"),
        QStringLiteral("Register"));
    message << kDesktopApplicationId << QVariantMap();
    // Registry is optional on older portals. The later GlobalShortcuts request
    // reports a useful error if the portal requires an identity but rejects it.
    bus.call(message, QDBus::Block, 5000);
}

} // namespace

int main(int argc, char *argv[])
{
    // The URI launcher is deliberately separate from the long-lived GUI.
    // Copy and erase the original URI argument before Qt can cache argv or
    // publish it in an X11 property. Linux exposes argv via /proc/PID/cmdline.
    bool uriRequested = false;
    bool validInvocation = false;
    QString uri;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--vmrc") != 0)
            continue;
        uriRequested = true;
        validInvocation = argc == 3 && i == 1;
        if (i + 1 < argc) {
            if (validInvocation)
                uri = QString::fromLocal8Bit(argv[i + 1]);
            std::memset(argv[i + 1], 0, std::strlen(argv[i + 1]));
        }
        break;
    }
    if (uriRequested) {
        argc = 1;
        argv[1] = nullptr;
    }

    QGuiApplication::setDesktopFileName(kDesktopApplicationId);
    QApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("Pitriss"));
    QCoreApplication::setApplicationName(QStringLiteral("QakeTerm"));
    QCoreApplication::setApplicationVersion(QStringLiteral(QAKETERM_VERSION));

    if (app.arguments().contains(QStringLiteral("--list-session-providers"))) {
        if (app.arguments().size() != 2)
            return 2;
        SessionProviderRegistry registry;
        const QString overridePath = qEnvironmentVariable("QAKETERM_PROVIDER_PATH");
        registry.loadDirectory(overridePath.isEmpty()
            ? QStringLiteral(QAKETERM_SESSION_PROVIDER_DIR) : overridePath);
        QTextStream output(stdout, QIODevice::WriteOnly);
        for (SessionProvider *provider : registry.providers())
            output << provider->id() << QLatin1Char('\t') << provider->displayName() << QLatin1Char('\n');
        output.flush();
        return 0;
    }

    const QString configDirectory = ProfileStore::defaultConfigDirectory();
    const QString service = sessionUriServiceName(configDirectory);
    auto bus = QDBusConnection::sessionBus();
    const auto fail = [](const QString &message) {
        QMessageBox::critical(nullptr, QObject::tr("QakeTerm"), message);
        return 1;
    };
    const auto forward = [&](const QString &method, const QString &request = QString()) {
        const QString owner = SessionInstance::waitForReadyOwner(bus, service);
        return !owner.isEmpty() && SessionInstance::call(bus, owner, method, request);
    };

    if (uriRequested) {
        if (!validInvocation || !isValidVmrcUri(uri)) {
            fail(QObject::tr("Invalid VMRC URI."));
            return 2;
        }
        if (!bus.isConnected())
            return fail(QObject::tr("VMRC links require a working session D-Bus."));
        if (SessionInstance::serviceOwner(bus, service).isEmpty()) {
            // No URI in the child's arguments, environment, or files. It
            // inherits the caller's config/provider paths, just as before.
            // Concurrent launchers can start children, but only one can hold
            // the instance lock and register the service.
            if (!QProcess::startDetached(QCoreApplication::applicationFilePath(),
                                        {QStringLiteral("--session-router-start")}))
                return fail(QObject::tr("Could not start QakeTerm."));
        }
        if (forward(QStringLiteral("OpenVmrc"), uri))
            return 0;
        // No retry after an ambiguous error: the single-use ticket may
        // already have been consumed. Never print the original URI.
        return fail(QObject::tr("QakeTerm did not accept the VMRC request. "
                                "Check its status and open a fresh link if needed."));
    }

    const bool routerStart = app.arguments().contains(QStringLiteral("--session-router-start"));
    const auto activatePrimary = [&]() {
        // A redundant child of a URI launcher need not activate the window:
        // the launcher will send the URI to the actual primary itself.
        if (routerStart || forward(QStringLiteral("Activate")))
            return 0;
        return fail(QObject::tr("QakeTerm is already running but could not be activated. "
                                "Check the other instance and the session D-Bus."));
    };

    // A kernel lifetime lock protects profiles even without session D-Bus.
    // Use a new inode name: legacy instance.lock files contain machine/boot
    // metadata and may have been copied from another system. Never delete them.
    if (!QDir().mkpath(configDirectory))
        return fail(QObject::tr("Could not create the QakeTerm configuration directory."));
    SessionInstanceLock instanceLock;
    const QByteArray lockPath = QFile::encodeName(configDirectory + QStringLiteral("/instance.flock"));
    const auto lockResult = instanceLock.tryLock(lockPath.constData());
    if (lockResult == SessionInstanceLock::Result::Busy)
        return activatePrimary();
    if (lockResult != SessionInstanceLock::Result::Acquired)
        return fail(QObject::tr("Could not acquire the QakeTerm instance lock."));

    SessionUriRouter router;
    bool ownsService = false;
    if (bus.isConnected()) {
        if (!bus.registerObject(SessionInstance::routerPath(), &router,
                                QDBusConnection::ExportScriptableSlots))
            return fail(QObject::tr("Could not register the QakeTerm session router."));
        ownsService = bus.registerService(service);
        if (!ownsService) {
            bus.unregisterObject(SessionInstance::routerPath());
            instanceLock.unlock();
            // Covers an older, still-running QakeTerm without the new lock.
            return activatePrimary();
        }
    }

    // Do not make secondary invocations register a global shortcut portal
    // connection or instantiate any terminal widgets.
    const QDBusConnection portalBus = createPortalConnection();
    registerDesktopPortalApplicationId(portalBus);
    ColorSchemeCatalog::initialize();

    MainWindow window(nullptr, portalBus);
    window.startInitialWindow();
    router.setHandlers([&window](const QString &request) { return window.openVmrcUri(request); },
                       [&window] { return window.activateExistingInstance(); },
                       [&window](const QString &id) { return window.openSavedSshById(id); });
    const int result = app.exec();
    router.setHandlers({}, {});
    if (ownsService) {
        bus.unregisterService(service);
        bus.unregisterObject(SessionInstance::routerPath());
    }
    return result;
}
