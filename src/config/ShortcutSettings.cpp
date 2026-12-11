#include "ShortcutSettings.h"

#include <QObject>
#include <QSettings>

QList<ShortcutDefinition> ShortcutSettings::definitions()
{
    return {
        {QStringLiteral("newTab"), QObject::tr("New tab"),
         QKeySequence(QStringLiteral("Ctrl+T"))},
        {QStringLiteral("closeCurrentTab"), QObject::tr("Close current tab"),
         QKeySequence(QStringLiteral("Ctrl+Shift+W"))},
        {QStringLiteral("nextTab"), QObject::tr("Next tab"),
         QKeySequence(QStringLiteral("Ctrl+Tab"))},
        {QStringLiteral("previousTab"), QObject::tr("Previous tab"),
         QKeySequence(QStringLiteral("Ctrl+Shift+Tab"))},
        {QStringLiteral("renameCurrentTab"), QObject::tr("Rename current tab"),
         QKeySequence(Qt::Key_F2)},
        {QStringLiteral("manageProfiles"), QObject::tr("Manage profiles"), QKeySequence()},
        {QStringLiteral("toggleMultilinePasteConfirmation"),
         QObject::tr("Toggle multiline paste confirmation"), QKeySequence()},
        {QStringLiteral("editTabTitleSettings"), QObject::tr("Tab title settings"), QKeySequence()},
        {QStringLiteral("editTerminalPadding"), QObject::tr("Terminal padding"), QKeySequence()},
        {QStringLiteral("editKeyboardShortcuts"), QObject::tr("Keyboard shortcuts"),
         QKeySequence()},
        {QStringLiteral("quitApplication"), QObject::tr("Quit application"),
         QKeySequence(QKeySequence::Quit)},
    };
}

QHash<QString, QKeySequence> ShortcutSettings::defaults()
{
    QHash<QString, QKeySequence> result;
    for (const ShortcutDefinition &definition : definitions()) {
        result.insert(definition.id, definition.defaultSequence);
    }
    return result;
}

QHash<QString, QKeySequence> ShortcutSettings::load(QSettings &settings)
{
    QHash<QString, QKeySequence> result = defaults();
    settings.beginGroup(QStringLiteral("shortcuts"));
    for (const ShortcutDefinition &definition : definitions()) {
        if (!settings.contains(definition.id)) {
            continue;
        }

        const QString stored = settings.value(definition.id).toString();
        if (stored.isEmpty()) {
            result.insert(definition.id, QKeySequence());
            continue;
        }

        const QKeySequence parsed = QKeySequence::fromString(
            stored, QKeySequence::PortableText);
        if (!parsed.isEmpty()) {
            result.insert(definition.id, parsed);
        }
    }
    settings.endGroup();
    return result;
}

bool ShortcutSettings::save(QSettings &settings,
                            const QHash<QString, QKeySequence> &sequences)
{
    if (!validate(sequences)) {
        return false;
    }

    settings.beginGroup(QStringLiteral("shortcuts"));
    for (const ShortcutDefinition &definition : definitions()) {
        const QKeySequence sequence = sequences.value(definition.id,
                                                        definition.defaultSequence);
        settings.setValue(definition.id,
                          sequence.toString(QKeySequence::PortableText));
    }
    settings.endGroup();
    settings.sync();
    return settings.status() == QSettings::NoError;
}

bool ShortcutSettings::validate(const QHash<QString, QKeySequence> &sequences,
                                QString *error)
{
    if (error) {
        error->clear();
    }

    const QList<ShortcutDefinition> items = definitions();
    for (qsizetype first = 0; first < items.size(); ++first) {
        const QKeySequence firstSequence = sequences.value(
            items.at(first).id, items.at(first).defaultSequence);
        if (firstSequence.isEmpty()) {
            continue;
        }

        for (qsizetype second = first + 1; second < items.size(); ++second) {
            const QKeySequence secondSequence = sequences.value(
                items.at(second).id, items.at(second).defaultSequence);
            if (secondSequence.isEmpty()) {
                continue;
            }

            if (firstSequence.matches(secondSequence) == QKeySequence::NoMatch
                && secondSequence.matches(firstSequence) == QKeySequence::NoMatch) {
                continue;
            }

            if (error) {
                *error = QObject::tr("The shortcut '%1' conflicts with '%2'.")
                             .arg(items.at(first).label, items.at(second).label);
            }
            return false;
        }
    }

    return true;
}
