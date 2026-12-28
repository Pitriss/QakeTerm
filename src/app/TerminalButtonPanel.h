#pragma once

#include "TerminalTabWidget.h"

#include <QFrame>
#include <QList>
#include <QPoint>
#include <QPointer>

class QButtonGroup;
class QEvent;
class QScrollArea;
class QVBoxLayout;
class QWidget;

class TerminalButtonPanel final : public QFrame
{
    Q_OBJECT

public:
    explicit TerminalButtonPanel(QWidget *parent = nullptr);

    void setTabWidget(TerminalTabWidget *tabs);
    void setCloseButtonMode(TerminalTabWidget::CloseButtonMode mode);
    TerminalTabWidget::CloseButtonMode closeButtonMode() const;
    void refresh();
    void setTitleCharacterLimit(int limit);
    void refreshCurrentTab();

signals:
    void activateTabRequested(int index);
    void closeTabRequested(int index);
    void renameTabRequested(int index);
    void contextMenuRequested(int index, const QPoint &globalPosition);

protected:
    void changeEvent(QEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    class Row;

    void rebuildRows();
    void updateRows();
    void reorderTab(int from, int to);
    int dropTargetIndex(int y) const;

    QButtonGroup *buttonGroup_ = nullptr;
    QScrollArea *scrollArea_ = nullptr;
    QWidget *rowsWidget_ = nullptr;
    QVBoxLayout *rowsLayout_ = nullptr;
    QPointer<TerminalTabWidget> tabs_;
    QList<Row *> rows_;
    int titleCharacterLimit_ = 0;
    TerminalTabWidget::CloseButtonMode closeButtonMode_ =
        TerminalTabWidget::CloseButtonMode::OnHover;
};
