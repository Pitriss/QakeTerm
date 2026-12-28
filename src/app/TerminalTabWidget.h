#pragma once

#include <QTabWidget>
#include <QKeySequence>

class QAction;
class MiddleClickTabBar;
class QKeyEvent;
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
    void refreshCloseButtons();
    void setTitleCharacterLimit(int limit);
    void setNavigationShortcuts(const QKeySequence &next, const QKeySequence &previous);

protected:
    void keyPressEvent(QKeyEvent *event) override;

private:
    MiddleClickTabBar *tabBar_ = nullptr;
    QAction *nextTabAction_ = nullptr;
    QAction *previousTabAction_ = nullptr;
    bool restoringPinnedPage_ = false;
};
