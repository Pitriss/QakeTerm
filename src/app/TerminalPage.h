#pragma once

#include <QFrame>

class QTermWidget;

class TerminalPage final : public QFrame
{
public:
    explicit TerminalPage(QWidget *parent = nullptr);

    void setTerminal(QTermWidget *terminal);
    QTermWidget *terminal() const;

private:
    QTermWidget *terminal_ = nullptr;
};
