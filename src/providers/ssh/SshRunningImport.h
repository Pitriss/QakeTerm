#pragma once

#include "SshOptions.h"
#include "../../session/SessionRunningImportProvider.h"

#include <QFile>
#include <QFileInfo>
#include <QQueue>
#include <QUrl>
#include <unistd.h>

namespace SshRunningImport {

inline QString parseCommand(const QStringList &arguments, const QString &executable,
                            const QString &cwd, SessionRunningImport &result)
{
    result = {};
    if (arguments.isEmpty() || arguments.size() > 256)
        return QObject::tr("The SSH command line is unavailable or too large.");
    const auto basename = QFileInfo(executable).fileName();
    if (basename != QStringLiteral("ssh") && basename != QStringLiteral("ssh1")
        && basename != QStringLiteral("ssh2"))
        return QObject::tr("This executable is not a supported SSH client.");
    const auto argv0 = QFileInfo(arguments.first()).fileName();
    if (argv0 != basename && argv0 != QStringLiteral("ssh")
        && argv0 != QStringLiteral("ssh1") && argv0 != QStringLiteral("ssh2"))
        return QObject::tr("The SSH process has replaced its original command line.");

    SessionProfileOptions options{{QStringLiteral("protocol"), basename == QStringLiteral("ssh1")
        ? QStringLiteral("ssh1") : QStringLiteral("ssh2")}, {QStringLiteral("port"), QStringLiteral("0")}};
    const auto standard = QFileInfo(QStandardPaths::findExecutable(QStringLiteral("ssh"))).canonicalFilePath();
    if (standard != QFileInfo(executable).canonicalFilePath() || options.value(QStringLiteral("protocol")) == QStringLiteral("ssh1"))
        options.insert(QStringLiteral("client"), executable);

    QString destination;
    QStringList extra;
    bool omitted = false;
    bool remote = false;
    bool endOptions = false;
    const auto path = [&](const QString &value) {
        if (value.startsWith(QLatin1Char('~')) && !value.startsWith(QStringLiteral("~/")))
            return QString(); // Do not guess another user's home directory.
        const auto expanded = SshOptions::keyFilePath(value);
        return QDir::isAbsolutePath(expanded) ? expanded
            : (cwd.isEmpty() ? QString() : QDir(cwd).absoluteFilePath(expanded));
    };
    const auto setIdentity = [&](const QString &key, const QString &value) {
        if (value == QStringLiteral("none")) {
            omitted = true;
            return;
        }
        const auto resolved = path(value);
        if (resolved.isEmpty() || !SshOptions::clean(resolved) || options.contains(key)) {
            omitted = true;
            return;
        }
        options.insert(key, resolved);
    };
    // Only round-trippable options supported by the ordinary launch path
    // are recorded. No unknown option value or remote command is copied.
    const auto addExtra = [&](const QStringList &tokens) {
        QStringList quoted;
        for (const auto &token : tokens) {
            if (token.contains(QLatin1Char('"')) || !SshOptions::clean(token)) {
                omitted = true;
                return;
            }
            quoted.append(QLatin1Char('"') + token + QLatin1Char('"'));
        }
        const auto encoded = quoted.join(QLatin1Char(' '));
        QStringList checked;
        if (!SshOptions::extraArguments(encoded, checked).isEmpty()) {
            omitted = true;
            return;
        }
        extra.append(encoded);
    };
    const auto setOption = [&](QString parameter) {
        // OpenSSH accepts -o Key=Value as well as -o "Key Value".
        const auto sep = parameter.indexOf(QRegularExpression(QStringLiteral("[=\\s]")));
        if (sep <= 0) { omitted = true; return; }
        const auto key = parameter.left(sep).toLower();
        QString value = parameter.mid(sep).trimmed();
        if (value.startsWith(QLatin1Char('='))) value = value.mid(1).trimmed();
        if (value.isEmpty()) { omitted = true; return; }
        if (key == QStringLiteral("user"))
            options[QStringLiteral("user")] = value;
        else if (key == QStringLiteral("port"))
            options[QStringLiteral("port")] = value;
        else if (key == QStringLiteral("identityfile"))
            setIdentity(QStringLiteral("key-file"), value);
        else if (key == QStringLiteral("certificatefile"))
            setIdentity(QStringLiteral("certificate-file"), value);
        else if (key == QStringLiteral("proxyjump"))
            addExtra({QStringLiteral("-J"), value});
        else
            addExtra({QStringLiteral("-o"), parameter.left(sep) + QLatin1Char('=') + value});
    };
    const QString operandFlags = QStringLiteral("pliJLRDbBocmFESOWwIQ");
    const QString extraSwitches = QStringLiteral("46AaCXxYNTtv");
    const QString discardedSwitches = QStringLiteral("fgKkMnqsG");
    for (qsizetype i = 1; i < arguments.size(); ++i) {
        const QString arg = arguments.at(i);
        if (endOptions || !arg.startsWith(QLatin1Char('-')) || arg == QStringLiteral("-")) {
            if (destination.isEmpty()) {
                destination = arg;
                continue;
            }
            remote = true;
            break;
        }
        if (arg == QStringLiteral("--")) {
            endOptions = true;
            continue;
        }
        for (qsizetype j = 1; j < arg.size(); ++j) {
            const auto flag = arg.at(j);
            if (operandFlags.contains(flag)) {
                QString value = arg.mid(j + 1);
                if (value.isEmpty()) {
                    if (++i >= arguments.size())
                        return QObject::tr("The SSH command line has a missing option value.");
                    value = arguments.at(i);
                }
                if (!SshOptions::clean(value))
                    return QObject::tr("An SSH option contains unsupported characters.");
                if (flag == QLatin1Char('p')) options[QStringLiteral("port")] = value;
                else if (flag == QLatin1Char('l')) options[QStringLiteral("user")] = value;
                else if (flag == QLatin1Char('i')) setIdentity(QStringLiteral("key-file"), value);
                else if (flag == QLatin1Char('o')) setOption(value);
                else if (flag == QLatin1Char('c')) addExtra({QStringLiteral("-o"), QStringLiteral("Ciphers=") + value});
                else if (flag == QLatin1Char('m')) addExtra({QStringLiteral("-o"), QStringLiteral("MACs=") + value});
                else if (QStringLiteral("JLRDbB").contains(flag))
                    addExtra({QStringLiteral("-") + flag, value});
                else omitted = true;
                break;
            }
            if (flag == QLatin1Char('1') || flag == QLatin1Char('2')) {
                options[QStringLiteral("protocol")] = flag == QLatin1Char('1')
                    ? QStringLiteral("ssh1") : QStringLiteral("ssh2");
                if (flag == QLatin1Char('1')) options[QStringLiteral("client")] = executable;
            } else if (extraSwitches.contains(flag)) {
                addExtra({QStringLiteral("-") + flag});
            } else if (discardedSwitches.contains(flag)) {
                omitted = true;
            } else {
                // With an unknown flag it is unsafe to guess whether the next
                // argument is its operand or the destination.
                return QObject::tr("The SSH command contains an unrecognized option. Create the connection manually.");
            }
        }
    }
    if (destination.isEmpty())
        return QObject::tr("Could not determine the SSH destination.");
    if (destination.startsWith(QStringLiteral("ssh://"), Qt::CaseInsensitive)) {
        const QUrl uri(destination, QUrl::StrictMode);
        if (!uri.isValid() || uri.host().isEmpty() || !uri.password().isEmpty()
            || uri.userInfo(QUrl::FullyEncoded).contains(QLatin1Char(':'))
            || !uri.query().isEmpty() || !uri.fragment().isEmpty()
            || (!uri.path().isEmpty() && uri.path() != QStringLiteral("/")))
            return QObject::tr("Unsupported SSH URI. A password in a URI is never imported.");
        destination = uri.host();
        if (!uri.userName().isEmpty()) {
            if (!options.value(QStringLiteral("user")).isEmpty() && options.value(QStringLiteral("user")) != uri.userName())
                return QObject::tr("Conflicting SSH login options.");
            options[QStringLiteral("user")] = uri.userName();
        }
        if (uri.port(-1) > 0) {
            if (options.value(QStringLiteral("port")) != QStringLiteral("0")
                && options.value(QStringLiteral("port")) != QString::number(uri.port()))
                return QObject::tr("Conflicting SSH port options.");
            options[QStringLiteral("port")] = QString::number(uri.port());
        }
    }
    options.insert(QStringLiteral("host"), destination);
    if (!extra.isEmpty())
        options.insert(QStringLiteral("extra"), extra.join(QLatin1Char(' ')));
    SshOptions::Connection connection;
    const auto error = SshOptions::parse(options, connection);
    if (!error.isEmpty())
        return error;
    options[QStringLiteral("host")] = connection.host;
    options[QStringLiteral("user")] = connection.user;
    result.options = options;
    result.name = connection.endpoint();
    result.notice = QObject::tr("Review the detected settings. Only explicitly supplied SSH options were imported; "
                                "settings from your SSH configuration remain in that configuration. "
                                "The running session will not be changed.");
    if (omitted)
        result.notice += QLatin1Char('\n') + QObject::tr("Some unsupported or repeated options were omitted. Check Advanced SSH options.");
    if (remote)
        result.notice += QLatin1Char('\n') + QObject::tr("The remote command was not imported.");
    return {};
}

struct Process
{
    int pid = 0;
    int group = 0;
    int session = 0;
    int tty = 0;
    int foreground = 0;
    QByteArray start;
    QString executable;
};

inline QByteArray readProc(int pid, const QString &file, qint64 limit)
{
    if (pid <= 0) return {};
    QFile input(QStringLiteral("/proc/%1/%2").arg(pid).arg(file));
    if (!input.open(QIODevice::ReadOnly)) return {};
    auto bytes = input.read(limit + 1);
    return input.error() == QFileDevice::NoError && bytes.size() <= limit ? bytes : QByteArray();
}

inline Process process(int pid)
{
    if (pid <= 0) return {};
    const auto directory = QStringLiteral("/proc/%1").arg(pid);
    if (QFileInfo(directory).ownerId() != ::geteuid()) return {};
    const auto stat = readProc(pid, QStringLiteral("stat"), 8192);
    const auto end = stat.lastIndexOf(')');
    if (end < 0 || end + 2 >= stat.size()) return {};
    const auto parts = stat.mid(end + 2).simplified().split(' ');
    if (parts.size() <= 19) return {};
    return {pid, parts.at(2).toInt(), parts.at(3).toInt(), parts.at(4).toInt(),
        parts.at(5).toInt(), parts.at(19), QFileInfo(directory + QStringLiteral("/exe")).symLinkTarget()};
}

inline bool sshExecutable(const QString &path)
{
    const auto name = QFileInfo(path).fileName();
    return name == QStringLiteral("ssh") || name == QStringLiteral("ssh1") || name == QStringLiteral("ssh2");
}

inline bool importForeground(int shellPid, int foregroundGroup, SessionRunningImport &result, QString *error)
{
    result = {};
    if (error) error->clear();
    const auto fail = [&](const QString &message) {
        if (error) *error = message;
        return false;
    };
    const auto shell = process(shellPid);
    if (!shell.pid || !shell.tty || foregroundGroup <= 0 || shell.foreground != foregroundGroup)
        return fail(QObject::tr("No accessible foreground terminal process."));
    // Restrict inspection to the current terminal's foreground process
    // group and controlling TTY. Inspect cmdline only on an SSH executable,
    // never on wrappers such as sshpass or arbitrary shell processes.
    QQueue<int> queue;
    queue.enqueue(foregroundGroup);
    QSet<int> seen;
    QList<Process> candidates;
    while (!queue.isEmpty() && seen.size() < 64) {
        const int pid = queue.dequeue();
        if (seen.contains(pid)) continue;
        seen.insert(pid);
        const auto current = process(pid);
        if (!current.pid || current.group != foregroundGroup || current.session != shell.session
            || current.tty != shell.tty || current.foreground != foregroundGroup)
            continue;
        if (sshExecutable(current.executable)) {
            candidates.append(current);
            // Do not inspect ProxyJump children of an actual SSH process.
            continue;
        }
        const auto children = readProc(pid, QStringLiteral("task/%1/children").arg(pid), 8192).simplified().split(' ');
        for (const auto &child : children) {
            const int childPid = child.toInt();
            if (childPid > 0 && queue.size() < 64)
                queue.enqueue(childPid);
        }
    }
    if (!queue.isEmpty() || candidates.size() != 1)
        return fail(candidates.isEmpty() ? QObject::tr("No running foreground SSH client was found in this terminal.")
            : QObject::tr("More than one SSH client was found. Import the connection manually."));
    const auto candidate = candidates.first();
    QByteArray command = readProc(candidate.pid, QStringLiteral("cmdline"), 65536);
    if (command.isEmpty() || !command.endsWith('\0'))
        return fail(QObject::tr("Could not read the SSH command line."));
    QStringList arguments;
    const auto parts = command.split('\0');
    for (qsizetype i = 0; i + 1 < parts.size(); ++i)
        arguments.append(QString::fromLocal8Bit(parts.at(i)));
    command.fill('\0');
    const auto cwd = QFileInfo(QStringLiteral("/proc/%1/cwd").arg(candidate.pid)).symLinkTarget();
    const auto again = process(candidate.pid);
    const auto currentShell = process(shellPid);
    if (!again.pid || again.start != candidate.start || again.executable != candidate.executable
        || again.group != foregroundGroup || again.session != shell.session || again.tty != shell.tty
        || again.foreground != foregroundGroup || currentShell.start != shell.start
        || currentShell.foreground != foregroundGroup)
        return fail(QObject::tr("The foreground SSH session changed during import."));
    const auto problem = parseCommand(arguments, candidate.executable, cwd, result);
    if (!problem.isEmpty())
        return fail(problem);
    return true;
}

} // namespace SshRunningImport
