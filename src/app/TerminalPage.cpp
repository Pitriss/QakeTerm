#include "TerminalPage.h"

#include <qtermwidget.h>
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
        terminal_->setParent(nullptr);
    }

    terminal_ = terminal;
    if (terminal_) {
        terminal_->setParent(this);
        pageLayout->addWidget(terminal_);
        terminal_->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(terminal_, &QWidget::customContextMenuRequested, this,
                [this](const QPoint &position) {
            emit terminalContextMenuRequested(terminal_->mapToGlobal(position));
        });
    }
}

QTermWidget *TerminalPage::terminal() const
{
    return terminal_;
}
