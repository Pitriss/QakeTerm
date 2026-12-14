#include "app/MainWindow.h"
#include "config/ColorSchemeCatalog.h"

#include <QApplication>
#include <QGuiApplication>
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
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

    ColorSchemeCatalog::initialize();

    MainWindow window(nullptr, portalBus);
    window.show();

    return app.exec();
}
