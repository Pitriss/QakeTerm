#include "SessionInstance.h"
#include "SessionUriRouter.h"

#include <QCoreApplication>
#include <QFile>
#include <QProcess>
#include <QTemporaryDir>
#include <QTimer>
#include <cstdio>

namespace {
int failures = 0;
void check(bool condition, const char *description)
{
    std::printf("%s %s\n", condition ? "PASS" : "FAIL", description);
    if (!condition) ++failures;
}

bool record(const QString &path, const QByteArray &line)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly | QIODevice::Append)
        && file.write(line + '\n') == line.size() + 1 && file.flush();
}

int serve(QCoreApplication &app, const QString &service, const QString &log)
{
    auto bus = QDBusConnection::sessionBus();
    SessionUriRouter router;
    if (!bus.isConnected()
        || !bus.registerObject(SessionInstance::routerPath(), &router,
                               QDBusConnection::ExportScriptableSlots)
        || !bus.registerService(service))
        return 2;
    // Simulate a primary whose window is still being initialized. Ready
    // must not acknowledge or dispatch either request in this interval.
    QTimer::singleShot(500, &router, [&router, log] {
        router.setHandlers([log](const QString &uri) {
            return record(log, QByteArray("uri:") + uri.toUtf8());
        }, [log] { return record(log, "activate"); },
        [log](const QString &id) { return record(log, QByteArray("ssh:") + id.toUtf8()); });
    });
    QTimer::singleShot(15000, &app, &QCoreApplication::quit);
    const int result = app.exec();
    bus.unregisterService(service);
    bus.unregisterObject(SessionInstance::routerPath());
    return result;
}
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    const auto args = app.arguments();
    if (args.size() == 4 && args.at(1) == QStringLiteral("--server"))
        return serve(app, args.at(2), args.at(3));

    auto bus = QDBusConnection::sessionBus();
    QTemporaryDir directory;
    if (!directory.isValid() || !bus.isConnected()) return 1;
    const QString service = sessionUriServiceName(directory.path());
    const QString log = directory.filePath(QStringLiteral("requests"));
    const QString uri = QStringLiteral("vmrc://example.invalid/?moid=vm-123&x=%26");
    check(service == sessionUriServiceName(directory.path() + QStringLiteral("/./")),
          "equivalent config path gives the same service name");
    check(service != sessionUriServiceName(directory.filePath(QStringLiteral("isolated"))),
          "isolated configuration gets a different name");
    check(SessionInstance::serviceOwner(bus, service).isEmpty(), "no owner before startup");

    const QString id = QStringLiteral("f8e21647-8c0c-4c36-ab79-56cfbcfda188");
    SessionUriRouter unready;
    check(!unready.Ready() && !unready.Activate() && !unready.OpenVmrc(uri)
          && !unready.OpenSavedSsh(id),
          "unready router rejects activation and URI");
    unready.setHandlers([](const QString &) { return true; }, [] { return true; },
                        [](const QString &) { return true; });
    check(unready.Ready() && unready.Activate() && unready.OpenVmrc(uri)
          && !unready.OpenVmrc(QStringLiteral("https://example.invalid"))
          && unready.OpenSavedSsh(id) && !unready.OpenSavedSsh(QStringLiteral("not-an-id")),
          "ready router validates requests");
    unready.setHandlers({}, {});
    check(!unready.Ready() && !unready.Activate() && !unready.OpenVmrc(uri)
          && !unready.OpenSavedSsh(id), "cleared handlers reject requests");

    QProcess server;
    // The test primary gets only the service name and temporary log path,
    // not the test URI, which must be delivered over D-Bus.
    server.start(QCoreApplication::applicationFilePath(),
                 {QStringLiteral("--server"), service, log});
    if (!server.waitForStarted(5000)) return 1;
    const QString owner = SessionInstance::waitForReadyOwner(bus, service, 5000);
    check(!owner.isEmpty(), "wait until the primary is ready");
    if (!owner.isEmpty()) {
        check(SessionInstance::call(bus, owner, QStringLiteral("Activate"), {}, 2000),
              "second launch activates the primary");
        check(SessionInstance::call(bus, owner, QStringLiteral("OpenVmrc"), uri, 2000),
              "send URI to the resolved primary owner");
        check(!SessionInstance::call(bus, owner, QStringLiteral("OpenVmrc"),
                                      QStringLiteral("https://example.invalid"), 2000),
              "reject invalid URI over D-Bus");
        check(SessionInstance::call(bus, owner, QStringLiteral("OpenSavedSsh"), id, 2000),
              "send exactly one saved SSH ID over D-Bus");
        check(!SessionInstance::call(bus, owner, QStringLiteral("OpenSavedSsh"),
                                      QStringLiteral("not-an-id"), 2000), "reject invalid saved SSH ID");
        QFile file(log);
        check(file.open(QIODevice::ReadOnly)
              && file.readAll() == QByteArray("activate\nuri:") + uri.toUtf8()
                    + "\nssh:" + id.toUtf8() + '\n',
              "exactly one activation, one unmodified URI and one saved SSH ID");
    }
    server.terminate();
    if (!server.waitForFinished(2000)) {
        server.kill();
        server.waitForFinished(2000);
    }
    check(!SessionInstance::call(bus, owner, QStringLiteral("Activate"), {}, 1000),
          "departed unique owner cannot receive a request");
    return failures ? 1 : 0;
}
