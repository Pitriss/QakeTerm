#include "SavedConnections.h"

#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QUuid>
#include <cstdio>

namespace {
int failures = 0;
void check(bool condition, const char *description)
{
    std::printf("%s %s\n", condition ? "PASS" : "FAIL", description);
    if (!condition) ++failures;
}
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QTemporaryDir directory;
    if (!directory.isValid()) return 1;
    const QString path = directory.filePath(QStringLiteral("connections.json"));
    SavedConnections first(path);
    QList<SavedConnection> entries;
    QString error;
    const SavedConnection android{QUuid::createUuid().toString(QUuid::WithoutBraces),
        QStringLiteral("Phone"), QStringLiteral("Mobile"), QStringLiteral("scrcpy"),
        {{QStringLiteral("serial"), QStringLiteral("ABC123")},
         {QStringLiteral("executable"), QStringLiteral("/portable/scrcpy")}}};
    const SavedConnection vmrc{QUuid::createUuid().toString(QUuid::WithoutBraces),
        QStringLiteral("VM"), QStringLiteral("Servers"), QStringLiteral("vmrc"),
        {{QStringLiteral("console"), QStringLiteral("server01")}}};
    check(!first.save({android}, &error), "cannot write without loading");
    check(first.load(entries, &error) && entries.isEmpty(), "missing file loads as empty");
    check(first.save({android, vmrc}, &error), "save two provider profiles");
    check(!(QFileInfo(path).permissions() & (QFileDevice::ReadGroup | QFileDevice::ReadOther)),
          "private file permissions");
    SavedConnections second(path);
    check(second.load(entries, &error) && entries.size() == 2, "reload saved profiles");
    if (entries.size() != 2) return 1;
    bool changed = false;
    check(second.changedOnDisk(changed, &error) && !changed, "unchanged saved profiles detected");
    check(entries[0].id == android.id && entries[0].name == android.name
          && entries[0].group == android.group && entries[0].providerId == android.providerId
          && entries[0].options == android.options && entries[1].options == vmrc.options,
          "round-trip IDs, groups, providers and options");
    check(!first.save({android, android}, &error), "duplicate IDs rejected");
    auto modified = vmrc;
    modified.name = QStringLiteral("Renamed VM");
    check(first.save({modified}, &error), "edit and remove profiles");
    check(second.changedOnDisk(changed, &error) && changed, "external saved profile change detected");
    check(!second.save({android}, &error), "concurrent modification is not overwritten");
    check(second.load(entries, &error) && entries.size() == 1 && entries[0].name == modified.name,
          "reload after concurrent modification");
    check(second.changedOnDisk(changed, &error) && !changed, "reload refreshes external change snapshot");
    check(second.save({}, &error) && first.load(entries, &error) && entries.isEmpty(), "delete last profile");
    QFile corrupt(path);
    if (!corrupt.open(QIODevice::WriteOnly | QIODevice::Truncate)) return 1;
    const QByteArray original("{\"version\":99,\"connections\":[]}");
    if (corrupt.write(original) != original.size()) return 1;
    corrupt.close();
    check(!first.load(entries, &error) && !first.save({android}, &error), "unsupported format is not overwritten");
    if (!corrupt.open(QIODevice::ReadOnly)) return 1;
    check(corrupt.readAll() == original, "original invalid file preserved");
    return failures ? 1 : 0;
}
