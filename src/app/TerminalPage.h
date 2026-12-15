#pragma once

#include <QFrame>

class QTermWidget;
class QPoint;

class TerminalPage final : public QFrame
{
    Q_OBJECT

public:
    explicit TerminalPage(QWidget *parent = nullptr);

    void setTerminal(QTermWidget *terminal);
    QTermWidget *terminal() const;

signals:
    void terminalContextMenuRequested(const QPoint &globalPosition);

private:
    QTermWidget *terminal_ = nullptr;
};
