#pragma once

#include <QString>
#include <QStringList>

// The guest name is taken from the console's title, not from a connection
// URL (whose host can be the vCenter server). Never use a URI as a tab title.
inline QString vmrcTabTitle(QString title)
{
    const QString fallback = QStringLiteral("VMRC");
    title = title.simplified();
    if (title.contains(QStringLiteral("://"))
        || title.contains(QStringLiteral("ticket="), Qt::CaseInsensitive)
        || title.contains(QStringLiteral("clone:"), Qt::CaseInsensitive)) {
        return fallback;
    }
    const QStringList products{QStringLiteral("VMware Remote Console"),
                               QStringLiteral("VMRC")};
    const QStringList separators{QStringLiteral(" - "), QStringLiteral(" | "),
                                 QStringLiteral(" \u2013 "), QStringLiteral(" \u2014 ")};
    for (const QString &product : products) {
        if (title.compare(product, Qt::CaseInsensitive) == 0)
            return fallback;
        for (const QString &separator : separators) {
            const QString suffix = separator + product;
            const QString prefix = product + separator;
            if (title.endsWith(suffix, Qt::CaseInsensitive))
                title = title.chopped(suffix.size()).trimmed();
            else if (title.startsWith(prefix, Qt::CaseInsensitive))
                title = title.mid(prefix.size()).trimmed();
        }
    }
    if (title.isEmpty() || products.contains(title, Qt::CaseInsensitive))
        return fallback;
    const QString marker = QStringLiteral(" [VMRC]");
    if (title.endsWith(marker, Qt::CaseInsensitive))
        title = title.chopped(marker.size()).trimmed();
    return title.isEmpty() ? fallback : title + marker;
}
