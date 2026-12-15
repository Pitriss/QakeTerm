#include "TerminalPage.h"
#include "TerminalResourceOverlay.h"

#include <qtermwidget.h>
#include <QApplication>
#include <QEvent>
#include <QKeyEvent>
#include <QHideEvent>
#include <QResizeEvent>
#include <QLabel>
#include <QPushButton>
#include <QVariant>
#include <QVBoxLayout>

TerminalPage::TerminalPage(QWidget *parent)
    : QFrame(parent)
{
    // StyledPanel delegates frame shape, relief, colors and metrics to the
    // currently active Qt style. Do not force a shadow or line width here.
    setFrameShape(QFrame::StyledPanel);

    auto *pageLayout = new QVBoxLayout(this);
    pageLayout->setContentsMargins(0, 0, 0, 0);
    pageLayout->setSpacing(0);
    stoppedWidget_ = new QWidget(this);
    stoppedWidget_->setObjectName(QStringLiteral("stoppedTerminalPage"));
    auto *stoppedLayout = new QVBoxLayout(stoppedWidget_);
    stoppedLayout->addStretch();
    stoppedMessage_ = new QLabel(stoppedWidget_);
    stoppedMessage_->setTextFormat(Qt::PlainText);
    stoppedMessage_->setWordWrap(true);
    stoppedMessage_->setAlignment(Qt::AlignCenter);
    stoppedLayout->addWidget(stoppedMessage_);
    restartButton_ = new QPushButton(tr("Start terminal"), stoppedWidget_);
    restartButton_->setObjectName(QStringLiteral("restartTerminalButton"));
    stoppedLayout->addWidget(restartButton_, 0, Qt::AlignHCenter);
    stoppedLayout->addStretch();
    connect(restartButton_, &QPushButton::clicked, this, &TerminalPage::restartRequested);
    pageLayout->addWidget(stoppedWidget_);
    stoppedWidget_->hide();
}

void TerminalPage::setTerminal(QTermWidget *terminal)
{
    if (terminal_ == terminal) {
        return;
    }

    auto *pageLayout = static_cast<QVBoxLayout *>(layout());
    if (terminal_) {
        disconnect(terminal_, nullptr, this, nullptr);
        pageLayout->removeWidget(terminal_);
        terminal_->hide();
        terminal_->setParent(nullptr);
    }

    terminal_ = terminal;
    stoppedWidget_->setVisible(!terminal_);
    if (terminal_) {
        terminal_->setParent(this);
        pageLayout->addWidget(terminal_);
        terminal_->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(terminal_, &QWidget::customContextMenuRequested, this,
                [this](const QPoint &position) {
            emit terminalContextMenuRequested(terminal_->mapToGlobal(position));
        });
    }
    if (resourceOverlay_) {
        resourceOverlay_->setTerminal(terminal_);
    }
}

bool TerminalPage::resourceOverlayEnabled() const
{
    return resourceOverlay_ != nullptr;
}

void TerminalPage::setResourceOverlayEnabled(bool enabled)
{
    if (enabled == resourceOverlayEnabled()) {
        return;
    }
    if (!enabled) {
        // No retained timer or sampler after explicit opt-out.
        delete resourceOverlay_;
        resourceOverlay_ = nullptr;
        return;
    }
    resourceOverlay_ = new TerminalResourceOverlay(this);
    resourceOverlay_->setPosition(resourceOverlayPosition_);
    resourceOverlay_->setTerminal(terminal_);
    resourceOverlay_->setMonitoringActive(resourceMonitoringActive_ && isVisible());
}

void TerminalPage::setResourceMonitoringActive(bool active)
{
    resourceMonitoringActive_ = active;
    if (resourceOverlay_) {
        resourceOverlay_->setMonitoringActive(active && isVisible());
    }
}

void TerminalPage::setResourceOverlayPosition(int position)
{
    resourceOverlayPosition_ = qBound(0, position, 3);
    if (resourceOverlay_) {
        resourceOverlay_->setPosition(resourceOverlayPosition_);
    }
}

void TerminalPage::resizeEvent(QResizeEvent *event)
{
    QFrame::resizeEvent(event);
    if (resourceOverlay_) {
        resourceOverlay_->reposition();
    }
}

void TerminalPage::hideEvent(QHideEvent *event)
{
    setResourceMonitoringActive(false);
    QFrame::hideEvent(event);
}

QTermWidget *TerminalPage::terminal() const
{
    return terminal_;
}

void TerminalPage::setCloseLocked(bool locked)
{
    if (closeLocked() == locked) {
        return;
    }
    setProperty("qaketermCloseLocked", locked);
    // QTermWidget routes keyboard input through an internal TerminalDisplay.
    // Filter only events delivered to this page's live terminal subtree.
    if (locked) {
        qApp->installEventFilter(this);
    } else {
        qApp->removeEventFilter(this);
    }
}

bool TerminalPage::eventFilter(QObject *watched, QEvent *event)
{
    if (closeLocked() && terminal_ && (event->type() == QEvent::ShortcutOverride
        || event->type() == QEvent::KeyPress || event->type() == QEvent::KeyRelease)) {
        auto *receiver = qobject_cast<QWidget *>(watched);
        if (receiver && (receiver == terminal_ || terminal_->isAncestorOf(receiver))) {
            auto *key = static_cast<QKeyEvent *>(event);
            if (key->key() == Qt::Key_D && key->modifiers() == Qt::ControlModifier) {
                event->accept();
                return true;
            }
        }
    }
    return QFrame::eventFilter(watched, event);
}

bool TerminalPage::closeLocked() const
{
    return property("qaketermCloseLocked").toBool();
}

void TerminalPage::showStopped(const QString &message)
{
    if (terminal_) {
        return;
    }
    stoppedMessage_->setText(message);
    stoppedWidget_->show();
}
