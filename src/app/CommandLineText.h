#pragma once

#include <QString>
#include <QStringList>

namespace CommandLineText
{
inline QStringList parse(const QString &text)
{
    QStringList arguments;
    QString argument;
    bool inSingleQuotes = false;
    bool inDoubleQuotes = false;
    bool escaped = false;
    bool argumentStarted = false;

    for (const QChar character : text) {
        if (escaped) {
            argument.append(character);
            escaped = false;
            argumentStarted = true;
            continue;
        }

        if (character == QLatin1Char('\\') && !inSingleQuotes) {
            escaped = true;
            argumentStarted = true;
            continue;
        }

        if (character == QLatin1Char('"') && !inSingleQuotes) {
            inDoubleQuotes = !inDoubleQuotes;
            argumentStarted = true;
            continue;
        }

        if (character == QLatin1Char('\'') && !inDoubleQuotes) {
            inSingleQuotes = !inSingleQuotes;
            argumentStarted = true;
            continue;
        }

        if (character.isSpace() && !inSingleQuotes && !inDoubleQuotes) {
            if (argumentStarted) {
                arguments.append(argument);
                argument.clear();
                argumentStarted = false;
            }
            continue;
        }

        argument.append(character);
        argumentStarted = true;
    }

    if (escaped) {
        argument.append(QLatin1Char('\\'));
    }
    if (argumentStarted) {
        arguments.append(argument);
    }

    return arguments;
}

inline QString format(const QStringList &arguments)
{
    QStringList formatted;
    formatted.reserve(arguments.size());

    for (const QString &argument : arguments) {
        bool needsQuotes = argument.isEmpty();
        for (const QChar character : argument) {
            if (character.isSpace() || character == QLatin1Char('"')
                || character == QLatin1Char('\'') || character == QLatin1Char('\\')) {
                needsQuotes = true;
                break;
            }
        }

        if (!needsQuotes) {
            formatted.append(argument);
            continue;
        }

        QString escaped;
        escaped.reserve(argument.size());
        for (const QChar character : argument) {
            if (character == QLatin1Char('"') || character == QLatin1Char('\\')) {
                escaped.append(QLatin1Char('\\'));
            }
            escaped.append(character);
        }

        formatted.append(QLatin1Char('"') + escaped + QLatin1Char('"'));
    }

    return formatted.join(QLatin1Char(' '));
}
} // namespace CommandLineText
