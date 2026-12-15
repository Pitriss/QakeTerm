#pragma once

#include <QFrame>

class QTermWidget;
class QPoint;
class QLabel;
class QHideEvent;
class QResizeEvent;
class TerminalResourceOverlay;
class QPushButton;

class TerminalPage final : public QFrame
{
    Q_OBJECT

public:
    explicit TerminalPage(QWidget *parent = nullptr);

    void setTerminal(QTermWidget *terminal);
    QTermWidget *terminal() const;
    void setCloseLocked(bool locked);
    bool closeLocked() const;
    void showStopped(const QString &message);
    bool resourceOverlayEnabled() const;
    void setResourceOverlayEnabled(bool enabled);
    void setResourceMonitoringActive(bool active);
    void setResourceOverlayPosition(int position);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void hideEvent(QHideEvent *event) override;

signals:
    void restartRequested();
    void terminalContextMenuRequested(const QPoint &globalPosition);

private:
    QTermWidget *terminal_ = nullptr;
    QWidget *stoppedWidget_ = nullptr;
    QLabel *stoppedMessage_ = nullptr;
    QPushButton *restartButton_ = nullptr;
    TerminalResourceOverlay *resourceOverlay_ = nullptr;
    bool resourceMonitoringActive_ = false;
    int resourceOverlayPosition_ = 0;
};
