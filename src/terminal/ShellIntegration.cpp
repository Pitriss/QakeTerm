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
