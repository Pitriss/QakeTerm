#pragma once
#include <QString>

inline QString limitTabLabel(const QString &title, int limit)
{
    if (limit <= 0 || title.size() <= limit) return title;
    int left = (limit - 1) / 2;
    int right = limit - 1 - left;
    if (left > 0 && title.at(left - 1).isHighSurrogate()) --left;
    if (right > 0 && title.at(title.size() - right).isLowSurrogate()) --right;
    return title.left(left) + QChar(0x2026) + title.right(right);
}
