#include "TerminalResourceOverlay.h"

#include <QEvent>
#include <QPalette>
#include <qtermwidget.h>

TerminalResourceOverlay::TerminalResourceOverlay(QWidget *parent)
    : QLabel(parent)
{
    setObjectName(QStringLiteral("terminalResourceOverlay"));
    setTextFormat(Qt::PlainText);
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setFocusPolicy(Qt::NoFocus);
    setFrameStyle(QFrame::StyledPanel | QFrame::Plain);
    setMargin(4);
    setAutoFillBackground(true);
    setAccessibleName(tr("Terminal process tree CPU and approximate RSS"));
    updatePalette();
    timer_.setObjectName(QStringLiteral("terminalResourceSampleTimer"));
    timer_.setInterval(2000);
    timer_.setTimerType(Qt::CoarseTimer);
    connect(&timer_, &QTimer::timeout, this, &TerminalResourceOverlay::refresh);
    hide();
}

void TerminalResourceOverlay::setTerminal(QTermWidget *terminal)
{
    if (terminal_ == terminal) {
        reposition();
        return;
    }
    timer_.stop();
    sampler_.reset();
    terminal_ = terminal;
    synchronize();
}

void TerminalResourceOverlay::setMonitoringActive(bool active)
{
    if (monitoringActive_ == active) {
        return;
    }
    monitoringActive_ = active;
    synchronize();
}

void TerminalResourceOverlay::setPosition(int position)
{
    position_ = qBound(0, position, 3);
    reposition();
}

bool TerminalResourceOverlay::samplingActive() const
{
    return timer_.isActive();
}

void TerminalResourceOverlay::synchronize()
{
    if (!monitoringActive_ || !terminal_) {
        timer_.stop();
        sampler_.reset();
        hide();
        return;
    }
    if (!timer_.isActive()) {
        show();
        refresh();
        timer_.start();
    }
}

void TerminalResourceOverlay::refresh()
{
    // Also guard a terminal destroyed between lifecycle notifications.
    if (!monitoringActive_ || !terminal_) {
        synchronize();
        return;
    }
    const auto usage = sampler_.sample(terminal_->getShellPID());
    QString cpu = QStringLiteral("--");
    QString ram = QStringLiteral("--");
    if (usage) {
        if (usage->cpuPercent) {
            cpu = QString::number(*usage->cpuPercent, 'f', 1) + QLatin1Char('%');
        }
        const double mib = static_cast<double>(usage->rssBytes) / (1024.0 * 1024.0);
        ram = QString::number(mib, 'f', mib < 100.0 ? 1 : 0) + QStringLiteral(" MiB");
    }
    const QString text = tr("CPU %1 | RAM ~%2").arg(cpu, ram);
    if (this->text() != text) {
        setText(text);
    }
    reposition();
}

void TerminalResourceOverlay::reposition()
{
    if (!parentWidget()) {
        return;
    }
    const QRect bounds = parentWidget()->contentsRect();
    constexpr int margin = 6;
    const QSize desired = sizeHint();
    // Keep the label inside the terminal page even at very small geometries.
    const int width = qMin(desired.width(), qMax(0, bounds.width() - 2 * margin));
    const int height = qMin(desired.height(), qMax(0, bounds.height() - 2 * margin));
    const bool left = position_ == 1 || position_ == 3;
    const bool bottom = position_ == 2 || position_ == 3;
    const int x = left ? bounds.left() + margin : bounds.right() - margin - width + 1;
    const int y = bottom ? bounds.bottom() - margin - height + 1 : bounds.top() + margin;
    setGeometry(x, y, width, height);
    raise();
}

void TerminalResourceOverlay::updatePalette()
{
    // Use the active theme's tooltip colors, without fixed colors or a global
    // stylesheet. Both dark and light application palettes remain legible.
    const QPalette source = parentWidget() ? parentWidget()->palette() : palette();
    QPalette p = source;
    p.setColor(QPalette::Window, source.color(QPalette::ToolTipBase));
    p.setColor(QPalette::WindowText, source.color(QPalette::ToolTipText));
    if (p != palette()) {
        setPalette(p);
    }
}

void TerminalResourceOverlay::changeEvent(QEvent *event)
{
    QLabel::changeEvent(event);
    if (event->type() == QEvent::ApplicationPaletteChange || event->type() == QEvent::StyleChange) {
        updatePalette();
    }
    if (event->type() == QEvent::FontChange || event->type() == QEvent::StyleChange
        || event->type() == QEvent::ApplicationFontChange) {
        reposition();
    }
}
