#pragma once

#include <QHash>
#include <QKeySequence>
#include <QList>
#include <QString>

class QSettings;

struct ShortcutDefinition
{
    QString id;
    QString label;
    QKeySequence defaultSequence;
    bool global = false;
};

class ShortcutSettings final
{
public:
    static QList<ShortcutDefinition> definitions();
    static QHash<QString, QKeySequence> defaults();
    static QHash<QString, QKeySequence> load(QSettings &settings);
    static bool save(QSettings &settings,
                     const QHash<QString, QKeySequence> &sequences);
    static bool validate(const QHash<QString, QKeySequence> &sequences,
                         QString *error = nullptr);
};
