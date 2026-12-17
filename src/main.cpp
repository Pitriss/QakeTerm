#include "app/MainWindow.h"
#include "config/ColorSchemeCatalog.h"
#include "config/ProfileStore.h"
#include "session/SessionUriRouter.h"

#include <QApplication>
#include <QGuiApplication>
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusReply>
#include <QMessageBox>
#include <QStringList>
#include <QTimer>
#include <QVariantMap>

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
    QGuiApplication::setDesktopFileName(kDesktopApplicationId);
    const QDBusConnection portalBus = createPortalConnection();
    registerDesktopPortalApplicationId(portalBus);
    QApplication app(argc, argv);

    QCoreApplication::setOrganizationName(QStringLiteral("Pitriss"));
    QCoreApplication::setApplicationName(QStringLiteral("QakeTerm"));
    QCoreApplication::setApplicationVersion(QStringLiteral(QAKETERM_VERSION));

    // A normal launch may still open another window. Only the first instance
    // for this configuration receives URI requests. A handler launch forwards
    // once and exits instead of creating another GUI or replaying a ticket.
    const QStringList args = app.arguments();
    QString uri;
    const bool uriRequested = args.contains(QStringLiteral("--vmrc"));
    if (uriRequested) {
        if (args.size() != 3 || args.at(1) != QStringLiteral("--vmrc")
            || !isValidVmrcUri(args.at(2))) {
            QMessageBox::critical(nullptr, QObject::tr("QakeTerm"),
                                  QObject::tr("Invalid VMRC URI."));
            return 2;
        }
        uri = args.at(2);
    }
    auto bus = QDBusConnection::sessionBus();
    const QString service = sessionUriServiceName(ProfileStore::defaultConfigDirectory());
    const QString path = QStringLiteral("/SessionRouter");
    SessionUriRouter router;
    bool ownsService = false;
    if (bus.isConnected() && bus.registerObject(path, &router, QDBusConnection::ExportScriptableSlots)) {
        ownsService = bus.registerService(service);
        if (!ownsService)
            bus.unregisterObject(path);
    }
    if (uriRequested && bus.isConnected() && !ownsService) {
        QDBusMessage message = QDBusMessage::createMethodCall(service, path,
            QStringLiteral("io.github.pitriss.qaketerm.SessionRouter1"), QStringLiteral("OpenVmrc"));
        message << uri;
        const QDBusReply<bool> reply = bus.call(message, QDBus::Block, 15000);
        if (reply.isValid() && reply.value())
            return 0;
        // Never retry after an ambiguous D-Bus failure: the recipient may
        // already have consumed the single-use ticket. Do not log reply text.
        QMessageBox::critical(nullptr, QObject::tr("QakeTerm"),
            QObject::tr("The running QakeTerm did not accept the VMRC request. "
                        "Check its status and open a fresh link if needed."));
        return 1;
    }

    ColorSchemeCatalog::initialize();

    MainWindow window(nullptr, portalBus);
    router.setHandler([&window](const QString &request) { return window.openVmrcUri(request); });
    window.show();
    if (uriRequested) {
        // Run only after the widget tree exists and the GUI event loop starts.
        QTimer::singleShot(0, &window, [&window, request = std::move(uri)] {
            window.openVmrcUri(request);
        });
    }
    const int result = app.exec();
    router.setHandler({});
    if (ownsService) {
        bus.unregisterService(service);
        bus.unregisterObject(path);
    }
    return result;
}
