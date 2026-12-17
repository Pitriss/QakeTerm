#pragma once

#include <QByteArray>
#include <QString>
#include <QUrl>

// Validate without normalizing the input: VMRC tickets may be single-use
// and contain percent-encoded credentials. Never print the original URI.
inline bool isValidVmrcUri(const QString &uri)
{
    if (uri.size() > 16384 || !uri.startsWith(QStringLiteral("vmrc://"), Qt::CaseInsensitive))
        return false;
    for (const QChar ch : uri) {
        if (ch.isSpace() || ch.category() == QChar::Other_Control)
            return false;
    }
    const QUrl parsed = QUrl::fromEncoded(uri.toUtf8(), QUrl::StrictMode);
    return parsed.isValid() && parsed.scheme().compare(QStringLiteral("vmrc"), Qt::CaseInsensitive) == 0
        && !parsed.host().isEmpty();
}
