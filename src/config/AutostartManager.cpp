#include "AutostartManager.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStandardPaths>

namespace {
const QString ManagedMarker = QStringLiteral("X-QakeTerm-Managed=true");
const QString EntryName = QStringLiteral("io.github.pitriss.qaketerm.desktop");

bool fail(QString *error, const QString &message)
{
    if (error) {
        *error = message;
    }
    return false;
}

QString configRoot(const QString &requested)
{
    return requested.isEmpty()
        ? QStandardPaths::writableLocation(QStandardPaths::ConfigLocation)
        : requested;
}

QString desktopExecArgument(const QString &argument)
{
    QString escaped;
    escaped.reserve(argument.size() + 2);
    for (const QChar character : argument) {
        if (character == QLatin1Char('\\')) {
            escaped += QStringLiteral("\\\\");
        } else if (character == QLatin1Char('"')) {
            escaped += QStringLiteral("\\\"");
        } else if (character == QLatin1Char('%')) {
            // Desktop Entry field codes must not be expanded inside a path.
            escaped += QStringLiteral("%%");
        } else {
            escaped += character;
        }
    }
    return QLatin1Char('"') + escaped + QLatin1Char('"');
}

bool isManagedEntry(const QString &path, QString *error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return fail(error, file.errorString());
    }
    if (file.size() > 64 * 1024) {
        return fail(error, QStringLiteral("Existing autostart entry is unexpectedly large."));
    }
    const QList<QByteArray> lines = file.readAll().split('\n');
    return lines.contains(ManagedMarker.toUtf8());
}
} // namespace

QString AutostartManager::entryPath(const QString &configHome)
{
    const QString root = configRoot(configHome);
    if (root.isEmpty()) {
        return {};
    }
    return QDir(root).filePath(QStringLiteral("autostart/") + EntryName);
}

bool AutostartManager::isEnabled(const QString &configHome)
{
    const QString path = entryPath(configHome);
    if (path.isEmpty() || !QFileInfo::exists(path)) {
        return false;
    }
    return isManagedEntry(path, nullptr);
}

bool AutostartManager::setEnabled(bool enabled,
                                  const QString &executablePath,
                                  const QString &configHome,
                                  QString *error)
{
    if (error) {
        error->clear();
    }
    const QString path = entryPath(configHome);
    if (path.isEmpty()) {
        return fail(error, QStringLiteral("Cannot determine the user configuration directory."));
    }

    if (!enabled) {
        if (!QFileInfo::exists(path)) {
            return true;
        }
        QString inspectError;
        if (!isManagedEntry(path, &inspectError)) {
            return fail(error, inspectError.isEmpty()
                ? QStringLiteral("Refusing to remove an autostart entry not managed by QakeTerm.")
                : inspectError);
        }
        if (!QFile::remove(path)) {
            return fail(error, QStringLiteral("Cannot remove the QakeTerm autostart entry."));
        }
        return true;
    }

    QFileInfo executableInfo(executablePath);
    QString executable = executableInfo.canonicalFilePath();
    if (executable.isEmpty()) {
        executable = executableInfo.absoluteFilePath();
    }
    if (executablePath.isEmpty() || !QDir::isAbsolutePath(executable)
        || !QFileInfo(executable).isFile() || !QFileInfo(executable).isExecutable()) {
        return fail(error, QStringLiteral("The current QakeTerm executable is not an executable file."));
    }

    if (QFileInfo::exists(path)) {
        QString inspectError;
        if (!isManagedEntry(path, &inspectError)) {
            return fail(error, inspectError.isEmpty()
                ? QStringLiteral("Refusing to overwrite an autostart entry not managed by QakeTerm.")
                : inspectError);
        }
    }

    const QString directory = QFileInfo(path).absolutePath();
    if (!QDir().mkpath(directory)) {
        return fail(error, QStringLiteral("Cannot create the user autostart directory."));
    }

    const QString contents = QStringLiteral(
        "[Desktop Entry]\n"
        "Type=Application\n"
        "Name=QakeTerm\n"
        "Comment=Start QakeTerm when the user logs in\n"
        "Exec=%1\n"
        "Icon=utilities-terminal\n"
        "Terminal=false\n"
        "StartupNotify=false\n"
        "NoDisplay=true\n"
        "X-GNOME-Autostart-enabled=true\n"
        "%2\n").arg(desktopExecArgument(executable), ManagedMarker);

    QSaveFile file(path);
    file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly)) {
        return fail(error, file.errorString());
    }
    if (!file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner)
        || file.write(contents.toUtf8()) != contents.toUtf8().size()
        || !file.commit()) {
        return fail(error, file.errorString());
    }
    return true;
}
