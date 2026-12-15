#include "ShellIntegration.h"

#include <QFileInfo>

QProcessEnvironment ShellIntegration::withAutomaticBashTitle(
    const QString &shellProgram, QProcessEnvironment environment)
{
    if (QFileInfo(shellProgram).fileName() != QStringLiteral("bash")) {
        return environment;
    }

    const QString titleCommand = QStringLiteral(
        "__qaketerm_prompt_status=$?; "
        "printf '\\033]0;%s@%s:%s\\007' "
        "\"${USER:-$(id -un)}\" \"${HOSTNAME%%.*}\" \"${PWD/#$HOME/~}\"; "
        "(exit \"$__qaketerm_prompt_status\")");
    const QString existingCommand = environment.value(QStringLiteral("PROMPT_COMMAND")).trimmed();
    if (existingCommand.contains(QStringLiteral("__qaketerm_prompt_status"))) {
        return environment;
    }

    environment.insert(QStringLiteral("PROMPT_COMMAND"),
        existingCommand.isEmpty() ? titleCommand : existingCommand + QStringLiteral("; ") + titleCommand);
    return environment;
}

bool ShellIntegration::supportsBashCloseGuard(const QString &shellProgram,
                                              const QStringList &arguments)
{
    if (QFileInfo(shellProgram).fileName() != QStringLiteral("bash")) {
        return false;
    }
    // Restrict the integration to ordinary interactive Bash launches, not
    // scripts, -c commands or other arbitrary program profiles.
    const QStringList flags{QStringLiteral("-i"), QStringLiteral("-l"),
        QStringLiteral("-il"), QStringLiteral("-li"), QStringLiteral("--login"),
        QStringLiteral("--noprofile"), QStringLiteral("--norc")};
    for (const QString &argument : arguments) {
        if (!flags.contains(argument)) {
            return false;
        }
    }
    return true;
}

QProcessEnvironment ShellIntegration::withBashCloseGuard(QProcessEnvironment environment,
                                                          const QString &lockFile)
{
    // Bash imports functions from this specially named environment entry.
    // The marker is checked at invocation time, so lock/unlock needs no
    // command injection, prompt hook or modification of the user's rc files.
    const QString function = QStringLiteral(R"qake(() { local __qaketerm_status=$? __qaketerm_lock_pid; if [[ $- == *i* && -n ${QAKETERM_CLOSE_LOCK_FILE:-} && -r $QAKETERM_CLOSE_LOCK_FILE ]] && IFS= builtin read -r __qaketerm_lock_pid < "$QAKETERM_CLOSE_LOCK_FILE" && [[ $__qaketerm_lock_pid == "$BASHPID" ]]; then builtin printf '%s\n' 'QakeTerm: terminal is locked; unlock the tab before exiting.' >&2; return 1; fi; if (( $# == 0 )); then builtin %1 "$__qaketerm_status"; else builtin %1 "$@"; fi; })qake");
    environment.insert(QStringLiteral("QAKETERM_CLOSE_LOCK_FILE"), lockFile);
    environment.insert(QStringLiteral("BASH_FUNC_exit%%"), function.arg(QStringLiteral("exit")));
    environment.insert(QStringLiteral("BASH_FUNC_logout%%"), function.arg(QStringLiteral("logout")));
    return environment;
}
