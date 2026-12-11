#pragma once

#include <QTabWidget>

class MiddleClickTabBar;
class QTabBar;

class TerminalTabWidget final : public QTabWidget
{
public:
    enum class CloseButtonMode { Hidden = 0, OnHover = 1, Always = 2 };

    explicit TerminalTabWidget(QWidget *parent = nullptr);

    void setTabPosition(QTabWidget::TabPosition position);
    void setDocumentMode(bool enabled);
    QTabBar *nativeTabBar() const;

    void setCloseButtonMode(CloseButtonMode mode);
    CloseButtonMode closeButtonMode() const;

private:
    MiddleClickTabBar *tabBar_ = nullptr;
};
