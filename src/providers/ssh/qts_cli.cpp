#include "SshOptions.h"
#include "SshRemoteTitles.h"
#include "../../session/SavedConnections.h"
#include "../../session/SavedSshPicker.h"
#include "../../session/SessionInstance.h"
#include "../../session/SessionUriRouter.h"
#include <QApplication>

#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QTextStream>
#include <cstdio>
#include <cerrno>
#include <csignal>
#include <sys/wait.h>
#include <cstring>
#include <unistd.h>
#include <vector>

namespace {
int fail(const QString &message)
{
    QTextStream(stderr) << message << Qt::endl;
    return 1;
}

int usage()
{
    QTextStream(stdout)
        << "qts-cli ssh list\n"
           "qts-cli ssh open <name|group/name|id>\n"
           "qts-cli ssh pick\n"
           "qts-cli ssh tab <name|group/name|id>\n"
           "qts-cli ssh pick-tab\n"
           "qts-cli sessions list\n"
           "qts-cli alias list\n"
           "qts-cli alias add <name>\n"
           "qts-cli alias remove <name>\n";
    return 0;
}

QString selfPath()
{
    return QFileInfo(QCoreApplication::applicationFilePath()).canonicalFilePath();
}

QString askpassPath()
{
    const QString local = QFileInfo(selfPath()).dir().filePath(QStringLiteral("qaketerm-ssh-askpass"));
    const QFileInfo localInfo(local);
    if (localInfo.isFile() && localInfo.isExecutable())
        return localInfo.absoluteFilePath();
    const QFileInfo installed(QStringLiteral(QAKETERM_SSH_ASKPASS_PATH));
    return installed.isFile() && installed.isExecutable() ? installed.absoluteFilePath() : QString();
}

int connectTo(const SessionProfileOptions &options)
{
    SshOptions::Connection connection;
    const auto problem = SshOptions::parse(options, connection);
    if (!problem.isEmpty())
        return fail(problem);
    const auto program = SshOptions::executable(connection);
    if (program.isEmpty())
        return fail(QStringLiteral("SSH client is not installed or executable."));

    // Never inherit a stale QakeTerm credential selection from an outer SSH
    // helper. The actual password is fetched by askpass, never passed in env,
    // argv, the profile JSON, or stdout of this launcher.
    qunsetenv("QAKETERM_SSH_CREDENTIAL_KEY");
    qunsetenv("QAKETERM_SSH_PASSWORD_PROMPT");
    qunsetenv("QAKETERM_SSH_ENDPOINT");
    const auto helper = askpassPath();
    const bool useAskpass = connection.protocol != QStringLiteral("ssh1")
        && !helper.isEmpty()
        && (qEnvironmentVariableIsSet("DISPLAY") || qEnvironmentVariableIsSet("WAYLAND_DISPLAY"));
    const bool interactive = ::isatty(STDIN_FILENO) && ::isatty(STDOUT_FILENO);
    const bool wantsTitles = SshRemoteTitles::enabledFor(connection, interactive);
    QString user = connection.user;
    QString host = connection.host;
    if (useAskpass) {
        qputenv("SSH_ASKPASS", QFile::encodeName(helper));
        qputenv("SSH_ASKPASS_REQUIRE", "force");
        qputenv("QAKETERM_SSH_CREDENTIAL_KEY", SshOptions::credentialKey(connection).toLatin1());
        qputenv("QAKETERM_SSH_ENDPOINT", connection.endpoint().toUtf8());
    }

    // Resolve standard OpenSSH aliases/default users and respect an existing
    // RemoteCommand, noninteractive SessionType or RequestTTY=no. If the
    // configuration cannot be inspected, do not replace the remote command.
    bool configuredRemoteCommand = wantsTitles;
    if (connection.client.isEmpty() && (useAskpass || wantsTitles)) {
        QProcess config;
        auto args = SshOptions::arguments(connection);
        args.prepend(QStringLiteral("-G"));
        config.start(program, args);
        if (config.waitForFinished(3000) && config.exitStatus() == QProcess::NormalExit && config.exitCode() == 0) {
            configuredRemoteCommand = false;
            for (const auto &line : QString::fromUtf8(config.readAllStandardOutput()).split(QLatin1Char('\n'))) {
                if (line.startsWith(QStringLiteral("user ")))
                    user = line.mid(5).trimmed();
                else if (line.startsWith(QStringLiteral("hostname ")))
                    host = line.mid(9).trimmed();
                else if (line.startsWith(QStringLiteral("remotecommand "))) {
                    const auto value = line.mid(14).trimmed();
                    if (!value.isEmpty() && value != QStringLiteral("none"))
                        configuredRemoteCommand = true;
                } else if (line.startsWith(QStringLiteral("sessiontype "))) {
                    if (line.mid(12).trimmed() != QStringLiteral("default"))
                        configuredRemoteCommand = true;
                } else if (line == QStringLiteral("requesttty no")) {
                    configuredRemoteCommand = true;
                }
            }
        } else if (config.state() != QProcess::NotRunning) {
            config.kill();
            config.waitForFinished();
        }
    }
    if (useAskpass && !user.isEmpty() && !host.isEmpty())
        qputenv("QAKETERM_SSH_PASSWORD_PROMPT", QStringLiteral("%1@%2's password:").arg(user, host).toUtf8());

    if (wantsTitles && configuredRemoteCommand)
        QTextStream(stderr) << "Remote title hook skipped because SSH configuration does not permit a normal interactive session." << Qt::endl;

    // Replacing ourselves keeps SSH in the shell's original PTY, process
    // group and job-control context. No intermediary shell interprets args.
    std::vector<QByteArray> bytes;
    bytes.push_back(QFile::encodeName(program));
    for (const auto &arg : SshRemoteTitles::arguments(connection, interactive, configuredRemoteCommand))
        bytes.push_back(arg.toLocal8Bit());
    std::vector<char *> argv;
    for (auto &arg : bytes)
        argv.push_back(arg.data());
    argv.push_back(nullptr);
    ::execv(bytes.front().constData(), argv.data());
    return fail(QStringLiteral("Cannot start SSH client: %1").arg(QString::fromLocal8Bit(std::strerror(errno))));
}


int terminalConnection(const SessionProfileOptions &options, const QStringList &shell)
{
    if (shell.isEmpty() || shell.first().isEmpty())
        return fail(QStringLiteral("Missing local terminal shell."));
    // Keep the terminal process and PTY for the local shell after SSH exits.
    const auto oldInt = std::signal(SIGINT, SIG_IGN);
    const auto oldQuit = std::signal(SIGQUIT, SIG_IGN);
    const pid_t child = ::fork();
    if (child < 0) {
        std::signal(SIGINT, oldInt);
        std::signal(SIGQUIT, oldQuit);
        return fail(QStringLiteral("Could not start SSH child."));
    }
    if (child == 0) {
        std::signal(SIGINT, oldInt);
        std::signal(SIGQUIT, oldQuit);
        ::_exit(connectTo(options));
    }
    int status = 0;
    while (::waitpid(child, &status, 0) < 0 && errno == EINTR) {}
    std::signal(SIGINT, oldInt);
    std::signal(SIGQUIT, oldQuit);
    std::vector<QByteArray> bytes;
    for (const auto &arg : shell)
        bytes.push_back(arg.toLocal8Bit());
    std::vector<char *> argv;
    for (auto &arg : bytes)
        argv.push_back(arg.data());
    argv.push_back(nullptr);
    ::execvp(bytes.front().constData(), argv.data());
    return fail(QStringLiteral("Cannot start the local shell after SSH."));
}

bool loadConnections(QList<SavedConnection> &entries)
{
    SavedConnections store(SshOptions::configDirectory() + QStringLiteral("/connections.json"));
    QString error;
    if (store.load(entries, &error))
        return true;
    fail(error);
    return false;
}

QString qualified(const SavedConnection &entry)
{
    return entry.group.isEmpty() ? entry.name : entry.group + QLatin1Char('/') + entry.name;
}

int listConnections(bool sshOnly)
{
    QList<SavedConnection> entries;
    if (!loadConnections(entries))
        return 1;
    QTextStream out(stdout);
    for (const auto &entry : entries) {
        if (sshOnly && entry.providerId != QStringLiteral("ssh"))
            continue;
        out << qualified(entry) << '\t' << entry.providerId << '\t' << entry.id;
        if (entry.providerId == QStringLiteral("ssh")) {
            SshOptions::Connection connection;
            if (SshOptions::parse(entry.options, connection).isEmpty())
                out << '\t' << connection.endpoint();
        }
        out << '\n';
    }
    out.flush();
    return 0;
}

bool resolveConnection(const QString &name, SavedConnection &resolved)
{
    QList<SavedConnection> entries;
    if (!loadConnections(entries))
        return false;
    QList<SavedConnection> matches;
    for (const auto &entry : entries) {
        if (entry.providerId != QStringLiteral("ssh"))
            continue;
        if (entry.id == name) {
            resolved = entry;
            return true;
        }
        if (entry.name == name || qualified(entry) == name)
            matches.append(entry);
    }
    if (matches.size() != 1) {
        fail(matches.isEmpty() ? QStringLiteral("No matching saved SSH connection.")
            : QStringLiteral("Connection name is ambiguous; use group/name or its ID."));
        return false;
    }
    resolved = matches.first();
    return true;
}

int openConnection(const QString &name)
{
    SavedConnection entry;
    return resolveConnection(name, entry) ? connectTo(entry.options) : 1;
}

int openConnectionTab(const QString &name)
{
    SavedConnection entry;
    if (!resolveConnection(name, entry)) return 1;
    const auto bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return fail(QStringLiteral("A working desktop session D-Bus is required to open a QakeTerm tab."));
    const auto service = sessionUriServiceName(SshOptions::configDirectory());
    if (SessionInstance::serviceOwner(bus, service).isEmpty())
        return fail(QStringLiteral("QakeTerm is not running for this configuration. Start it first."));
    const auto owner = SessionInstance::waitForReadyOwner(bus, service);
    if (owner.isEmpty())
        return fail(QStringLiteral("QakeTerm is not ready to accept new sessions."));
    // Only the saved UUID is delivered. The primary reloads the actual profile
    // and launches exactly one tab; no retry after an ambiguous D-Bus failure.
    if (!SessionInstance::call(bus, owner, QStringLiteral("OpenSavedSsh"), entry.id))
        return fail(QStringLiteral("QakeTerm did not confirm opening the SSH tab. Check the running instance, provider and connection."));
    return 0;
}

int pickConnection(int argc, char **argv, bool newTab)
{
    if (!qEnvironmentVariableIsSet("DISPLAY") && !qEnvironmentVariableIsSet("WAYLAND_DISPLAY"))
        return fail(QStringLiteral("The SSH picker needs a graphical desktop. Use qts-cli ssh list or ssh open."));
    QApplication app(argc, argv);
    QList<SavedConnection> entries;
    if (!loadConnections(entries))
        return 1;
    const auto id = SavedSshPicker::select(entries,
        newTab ? QObject::tr("Open in new tab") : QObject::tr("Connect"));
    // Re-read the selected stable ID before launching locally or routing it
    // to the running GUI.
    return id.isEmpty() ? 0 : (newTab ? openConnectionTab(id) : openConnection(id));
}

bool ownedAlias(const QFileInfo &info)
{
    return info.isSymLink() && !selfPath().isEmpty()
        && QFileInfo(info.symLinkTarget()).canonicalFilePath() == selfPath();
}

int aliases(const QStringList &args)
{
    QDir dir(QDir::homePath() + QStringLiteral("/.local/bin"));
    if (args.size() == 3 && args.at(2) == QStringLiteral("list")) {
        QTextStream out(stdout);
        for (const auto &entry : dir.entryInfoList(QDir::Files | QDir::System | QDir::NoDotAndDotDot))
            if (ownedAlias(entry)) out << entry.fileName() << '\n';
        return 0;
    }
    if (args.size() != 4)
        return fail(QStringLiteral("Usage: qts-cli alias add|remove <name>"));
    const QString name = args.at(3);
    const QRegularExpression allowed(QStringLiteral("^[A-Za-z0-9][A-Za-z0-9._-]{0,63}$"));
    if (!allowed.match(name).hasMatch())
        return fail(QStringLiteral("Invalid command alias."));
    const auto path = dir.filePath(name);
    const QFileInfo existing(path);
    if (args.at(2) == QStringLiteral("remove")) {
        if (!ownedAlias(existing))
            return fail(QStringLiteral("Refusing to remove a file that is not a QakeTerm CLI alias."));
        return QFile::remove(path) ? 0 : fail(QStringLiteral("Could not remove alias."));
    }
    if (args.at(2) != QStringLiteral("add"))
        return fail(QStringLiteral("Unknown alias command."));
    if (ownedAlias(existing))
        return 0;
    if (existing.exists() || existing.isSymLink())
        return fail(QStringLiteral("Alias path already exists; nothing overwritten."));
    const auto elsewhere = QStandardPaths::findExecutable(name);
    if (!elsewhere.isEmpty() && QFileInfo(elsewhere).canonicalFilePath() != selfPath())
        return fail(QStringLiteral("A different command with that name already exists on PATH."));
    if (!QDir().mkpath(dir.absolutePath()) || selfPath().isEmpty() || !QFile::link(selfPath(), path))
        return fail(QStringLiteral("Could not create alias in ~/.local/bin."));
    QTextStream(stdout) << path << Qt::endl;
    return 0;
}
} // namespace

int main(int argc, char **argv)
{
    if (argc == 3 && std::strcmp(argv[1], "ssh") == 0) {
        if (std::strcmp(argv[2], "pick") == 0)
            return pickConnection(argc, argv, false);
        if (std::strcmp(argv[2], "pick-tab") == 0)
            return pickConnection(argc, argv, true);
    }
    QCoreApplication app(argc, argv);
    const auto args = app.arguments();
    if (args.size() == 1 || args.at(1) == QStringLiteral("--help") || args.at(1) == QStringLiteral("-h"))
        return usage();
    if (args.at(1) == QStringLiteral("alias"))
        return aliases(args);
    if (args.size() == 3 && args.at(1) == QStringLiteral("sessions") && args.at(2) == QStringLiteral("list"))
        return listConnections(false);
    if (args.at(1) == QStringLiteral("ssh")) {
        if (args.size() == 3 && args.at(2) == QStringLiteral("list"))
            return listConnections(true);
        if (args.size() == 4 && args.at(2) == QStringLiteral("open"))
            return openConnection(args.at(3));
        if (args.size() == 4 && args.at(2) == QStringLiteral("tab"))
            return openConnectionTab(args.at(3));
        if (args.size() >= 5 && args.at(2) == QStringLiteral("terminal")) {
            SessionProfileOptions options;
            if (!SshOptions::decode(args.at(3), options))
                return fail(QStringLiteral("Invalid SSH terminal launch request."));
            return terminalConnection(options, args.mid(4));
        }
        if (args.size() == 4 && args.at(2) == QStringLiteral("connect")) {
            SessionProfileOptions options;
            if (!SshOptions::decode(args.at(3), options))
                return fail(QStringLiteral("Invalid SSH launch request."));
            return connectTo(options);
        }
    }
    return fail(QStringLiteral("Unknown command. Run qts-cli --help."));
}
