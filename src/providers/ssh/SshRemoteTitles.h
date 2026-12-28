#pragma once

#include "SshOptions.h"

namespace SshRemoteTitles {

inline bool enabledFor(const SshOptions::Connection &connection, bool interactive)
{
    return interactive && connection.remoteTitles
        && connection.protocol != QStringLiteral("ssh1")
        && connection.client.isEmpty()
        && !connection.extra.contains(QStringLiteral("-N"))
        && !connection.extra.contains(QStringLiteral("-T"));
}

// This is a fixed command, not a template containing profile input. Nothing
// is written to the remote home directory. The SSH login shell runs /bin/sh
// to set up a transient Bash rc stream. For other login shells, keep that
// shell instead of silently replacing it with Bash.
inline QString shellScript()
{
    return QString::fromLatin1(R"QAKETERM(
qts_shell=${SHELL:-/bin/sh}
case "$qts_shell" in
    */bash|bash) ;;
    *) exec "$qts_shell" -l ;;
esac
if [ ! -d /dev/fd ]; then
    exec "$qts_shell" -l
fi
exec "$qts_shell" --noprofile --rcfile /dev/fd/9 -i 9<<'QAKETERM_REMOTE_RC'
# Load the usual Bash login files, then attach temporary title hooks.
if [ -r /etc/profile ]; then . /etc/profile; fi
if [ -r ~/.bash_profile ]; then
    . ~/.bash_profile
elif [ -r ~/.bash_login ]; then
    . ~/.bash_login
elif [ -r ~/.profile ]; then
    . ~/.profile
fi

__qaketerm_remote_ready=0
__qaketerm_remote_prompt()
{
    local rc=$? LC_ALL=C u h p
    __qaketerm_remote_ready=0
    u=${USER:-$(id -un)}
    h=${HOSTNAME:-$(hostname)}
    p=$PWD
    u=${u//[[:cntrl:]]/?}
    h=${h//[[:cntrl:]]/?}
    p=${p//[[:cntrl:]]/?}
    printf '\033]0;%s@%s:%s\007' "$u" "$h" "$p"
    __qaketerm_remote_ready=1
    return "$rc"
}
__qaketerm_remote_preexec()
{
    [ "${__qaketerm_remote_ready:-0}" = 1 ] || return 0
    __qaketerm_remote_ready=0
    local word rest LC_ALL=C
    read -r word rest <<< "$1"
    # Report only a simple command name, never its arguments or assignments.
    case "$word" in
        ''|*[!a-zA-Z0-9_./+-]*) return 0 ;;
    esac
    word=${word##*/}
    [ -n "$word" ] && printf '\033]0;%s\007' "$word"
    return 0
}
# Preserve existing prompt hooks, scalar or array. Append our hook last.
case "$(declare -p PROMPT_COMMAND 2>/dev/null)" in
    'declare -a '*) PROMPT_COMMAND+=(__qaketerm_remote_prompt) ;;
    *) PROMPT_COMMAND="${PROMPT_COMMAND-}"$'\n''__qaketerm_remote_prompt' ;;
esac
# Never replace a user's existing DEBUG trap.
if [ -z "$(trap -p DEBUG)" ]; then
    trap '__qaketerm_remote_preexec "$BASH_COMMAND"' DEBUG
fi
QAKETERM_REMOTE_RC
)QAKETERM");
}

inline QString remoteCommand()
{
    QString quoted = shellScript();
    quoted.replace(QLatin1Char('\''), QStringLiteral("'\\''"));
    return QStringLiteral("exec /bin/sh -c '") + quoted + QLatin1Char('\'');
}

inline QStringList arguments(const SshOptions::Connection &connection, bool interactive,
                             bool configuredRemoteCommand = false)
{
    auto args = SshOptions::arguments(connection);
    if (!enabledFor(connection, interactive) || configuredRemoteCommand)
        return args;
    // The existing option list ends with "--", destination. Place -t before
    // those two tokens, and the fixed remote command after the destination.
    if (!args.contains(QStringLiteral("-t")) && !args.contains(QStringLiteral("-tt")))
        args.insert(args.size() - 2, QStringLiteral("-t"));
    args.append(remoteCommand());
    return args;
}

} // namespace SshRemoteTitles
