#include "ColorSchemePreview.h"

#include <QPainter>
#include <QPaintEvent>

ColorSchemePreview::ColorSchemePreview(QWidget *parent)
    : QFrame(parent)
    , preview_(ColorSchemeCatalog::defaultPreview())
{
    setFrameShape(QFrame::StyledPanel);
    setMinimumHeight(72);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

void ColorSchemePreview::setPreview(const ColorSchemePreviewData &preview)
{
    preview_ = preview;
    available_ = true;
    unavailableMessage_.clear();
    update();
}

void ColorSchemePreview::setUnavailable(const QString &message)
{
    available_ = false;
    unavailableMessage_ = message;
    update();
}

void ColorSchemePreview::paintEvent(QPaintEvent *event)
{
    QFrame::paintEvent(event);

    QPainter painter(this);
    const QRect area = contentsRect().adjusted(1, 1, -1, -1);
    if (!available_) {
        painter.fillRect(area, palette().base());
        painter.setPen(palette().text().color());
        painter.drawText(area.adjusted(8, 4, -8, -4),
                         Qt::AlignLeft | Qt::AlignVCenter,
                         unavailableMessage_);
        return;
    }

    painter.fillRect(area, preview_.background);
    painter.setPen(preview_.foreground);
    painter.drawText(area.adjusted(10, 4, -10, -26),
                     Qt::AlignLeft | Qt::AlignVCenter,
                     QStringLiteral("QakeTerm  $ echo \"Terminal color preview 0123456789\""));

    if (preview_.colors.isEmpty()) {
        return;
    }

    constexpr int horizontalMargin = 10;
    constexpr int gap = 3;
    constexpr int swatchHeight = 12;
    const int count = preview_.colors.size();
    const int availableWidth = qMax(0, area.width() - 2 * horizontalMargin - gap * (count - 1));
    const int swatchWidth = count > 0 ? availableWidth / count : 0;
    const int y = area.bottom() - swatchHeight - 5;

    for (int i = 0; i < count; ++i) {
        const int x = area.left() + horizontalMargin + i * (swatchWidth + gap);
        painter.fillRect(QRect(x, y, swatchWidth, swatchHeight), preview_.colors.at(i));
    }
}
