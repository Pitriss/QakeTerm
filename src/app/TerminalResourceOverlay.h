#pragma once

#include "../terminal/ProcessTreeSampler.h"

#include <QLabel>
#include <QPointer>
#include <QTimer>

class QTermWidget;

// Created only after explicit opt-in. The MainWindow gates sampling on the
// active tab and visible, non-minimized window; the label is not in a layout.
class TerminalResourceOverlay final : public QLabel
{
public:
    explicit TerminalResourceOverlay(QWidget *parent);
    void setTerminal(QTermWidget *terminal);
    void setMonitoringActive(bool active);
    void setPosition(int position);
    void reposition();
    bool samplingActive() const;

protected:
    void changeEvent(QEvent *event) override;

private:
    void updatePalette();
    void synchronize();
    void refresh();

    QPointer<QTermWidget> terminal_;
    QTimer timer_;
    QakeTerm::ProcessTreeSampler sampler_;
    bool monitoringActive_ = false;
    int position_ = 0; // top right, top left, bottom right, bottom left
};
