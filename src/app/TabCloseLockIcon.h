#pragma once

#include <QApplication>
#include <QColor>
#include <QIcon>
#include <QImage>
#include <QPainter>
#include <QPalette>
#include <QPen>
#include <QPixmap>
#include <QStyle>

// Prefer the actual colour of the themed close icon. Some icon themes use
// monochrome glyphs; in that case keep the lock visibly red on either palette.
inline QColor tabCloseLockColor(const QPalette &palette)
{
    const auto iconColor = [](const QIcon &icon) -> QColor {
        for (const auto mode : {QIcon::Normal, QIcon::Active}) {
            const QImage image = icon.pixmap(QSize(24, 24), mode).toImage();
            int red = 0, green = 0, blue = 0, count = 0;
            for (int y = 0; y < image.height(); ++y) {
                for (int x = 0; x < image.width(); ++x) {
                    const QColor color = image.pixelColor(x, y);
                    if (color.alpha() < 192 || color.saturation() < 80
                        || color.value() < 80) {
                        continue;
                    }
                    red += color.red();
                    green += color.green();
                    blue += color.blue();
                    ++count;
                }
            }
            if (count > 0) {
                const QColor color(red / count, green / count, blue / count);
                if (color.saturation() >= 80) {
                    return color;
                }
            }
        }
        return {};
    };
    if (QApplication::style()) {
        const QColor color = iconColor(QApplication::style()->standardIcon(QStyle::SP_TabCloseButton));
        if (color.isValid()) {
            return color;
        }
    }
    const QColor themed = iconColor(QIcon::fromTheme(QStringLiteral("window-close")));
    if (themed.isValid()) {
        return themed;
    }
    const QColor background = palette.color(QPalette::Active, QPalette::Button);
    return qGray(background.rgb()) < 128 ? QColor(255, 113, 113) : QColor(188, 43, 43);
}

// Shared colour glyph for both close-button presentations. Supply an explicit
// Disabled pixmap so a protected tab does not lose its colour through Qt's
// automatic disabled-icon conversion.
inline QIcon tabCloseLockIcon(const QPalette &palette)
{
    const QColor color = tabCloseLockColor(palette);
    const QColor keyhole = qGray(color.rgb()) < 145 ? Qt::white : Qt::black;
    QIcon icon;
    for (const int extent : {16, 24, 32, 48, 64}) {
        QPixmap pixmap(extent, extent);
        pixmap.fill(Qt::transparent);
        QPainter painter(&pixmap);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.scale(extent / 24.0, extent / 24.0);
        painter.setPen(QPen(color, 2.5, Qt::SolidLine, Qt::RoundCap));
        painter.setBrush(Qt::NoBrush);
        painter.drawArc(QRectF(7, 3, 10, 14), 0, 180 * 16);
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        painter.drawRoundedRect(QRectF(4, 10, 16, 11), 2, 2);
        painter.setBrush(keyhole);
        painter.drawEllipse(QPointF(12, 14), 1.4, 1.4);
        painter.setPen(QPen(keyhole, 1.7, Qt::SolidLine, Qt::RoundCap));
        painter.drawLine(QPointF(12, 14), QPointF(12, 17.5));
        painter.end();
        for (const auto mode : {QIcon::Normal, QIcon::Disabled, QIcon::Active, QIcon::Selected}) {
            icon.addPixmap(pixmap, mode, QIcon::Off);
        }
    }
    return icon;
}
