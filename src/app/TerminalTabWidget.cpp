#include "TerminalTabWidget.h"
#include "TabLabelDisplay.h"
#include "TabCloseLockIcon.h"

#include <QAction>
#include <QAbstractButton>
#include <QApplication>
#include <QCursor>
#include <QEnterEvent>
#include <QFontMetrics>
#include <QHoverEvent>
#include <QKeySequence>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QStyle>
#include <QStyleOption>
#include <QStyleOptionTab>
#include <QStyleOptionTabWidgetFrame>
#include <QTabBar>
#include <QTimer>
#include <QVector>

#include <functional>
#include <utility>

namespace {

int maximumTabLabelExtent(const QFontMetrics &metrics)
{
    return qBound(160, metrics.averageCharWidth() * 28, 260);
}

class TabCloseButton final : public QAbstractButton
{
public:
    explicit TabCloseButton(QWidget *parent)
        : QAbstractButton(parent)
    {
        setFocusPolicy(Qt::NoFocus);
        setCursor(Qt::ArrowCursor);
        setMouseTracking(true);
        setToolTip(tr("Close tab"));
        setAccessibleName(tr("Close tab"));
        setFixedSize(sizeHint());
        hide();
    }

    QSize sizeHint() const override
    {
        QStyle *activeStyle = parentWidget() ? parentWidget()->style() : style();
        QStyleOption option;
        option.initFrom(this);
        const QWidget *styleWidget = parentWidget() ? parentWidget() : this;
        const int width = activeStyle->pixelMetric(QStyle::PM_TabCloseIndicatorWidth,
                                                   &option, styleWidget);
        const int height = activeStyle->pixelMetric(QStyle::PM_TabCloseIndicatorHeight,
                                                    &option, styleWidget);
        const int iconExtent = qMax(1, activeStyle->pixelMetric(QStyle::PM_SmallIconSize,
                                                               &option, styleWidget));
        return QSize(qMax(iconExtent, width), qMax(iconExtent, height));
    }

    void setCloseLocked(bool locked)
    {
        if (property("qaketermCloseLockIndicator").toBool() == locked) {
            return;
        }
        setProperty("qaketermCloseLockIndicator", locked);
        const QString label = locked ? tr("Locked tab; unlock in the context menu") : tr("Close tab");
        setToolTip(label);
        setAccessibleName(label);
        setEnabled(!locked);
        update();
    }

    void setGlyphVisible(bool visible)
    {
        if (isHidden() == !visible) {
            return;
        }
        setVisible(visible);
        update();
    }

protected:
    void changeEvent(QEvent *event) override
    {
        QAbstractButton::changeEvent(event);
        if (event->type() == QEvent::StyleChange) {
            setFixedSize(sizeHint());
            updateGeometry();
        }
        if (event->type() == QEvent::StyleChange
            || event->type() == QEvent::PaletteChange
            || event->type() == QEvent::ApplicationPaletteChange) {
            update();
        }
    }

    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        if (property("qaketermCloseLockIndicator").toBool()) {
            const int extent = qMax(1, style()->pixelMetric(QStyle::PM_SmallIconSize));
            QRect glyph(0, 0, qMin(extent, width()), qMin(extent, height()));
            glyph.moveCenter(rect().center());
            tabCloseLockIcon(palette()).paint(&painter, glyph, Qt::AlignCenter, QIcon::Normal);
            return;
        }
        QStyleOption option;
        option.initFrom(this);
        option.state |= QStyle::State_AutoRaise;
        if ((underMouse() || property("qaketermAlwaysVisible").toBool()
             || property("qaketermHoverVisible").toBool()) && !isDown()) {
            option.state |= QStyle::State_Raised;
        }
        if (isDown()) {
            option.state |= QStyle::State_Sunken;
        }
        if (property("qaketermTabSelected").toBool()) {
            option.state |= QStyle::State_Selected;
        }
        QStyle *activeStyle = parentWidget() ? parentWidget()->style() : style();
        activeStyle->drawPrimitive(QStyle::PE_IndicatorTabClose, &option, &painter,
                                   parentWidget() ? parentWidget() : this);
    }
};

} // namespace

class MiddleClickTabBar final : public QTabBar
{
public:
    explicit MiddleClickTabBar(std::function<void(int)> callback, QWidget *parent = nullptr)
        : QTabBar(parent)
        , callback_(std::move(callback))
    {
        setMouseTracking(true);
        setAttribute(Qt::WA_Hover, true);

        connect(this, &QTabBar::currentChanged, this, [this] {
            syncCloseButtons();
        });
        connect(this, &QTabBar::tabMoved, this, [this](int from, int to) {
            if (from >= 0 && from < closeButtons_.size()
                && to >= 0 && to < closeButtons_.size()) {
                const QPointer<TabCloseButton> button = closeButtons_.takeAt(from);
                closeButtons_.insert(to, button);
                syncCloseButtons();
            }
        });
    }

    void setTitleCharacterLimit(int limit)
    {
        if (titleLimit_ == limit) return;
        titleLimit_ = limit;
        const auto previous = elideMode();
        setElideMode(previous == Qt::ElideMiddle ? Qt::ElideRight : Qt::ElideMiddle);
        setElideMode(previous);
        updateGeometry();
        update();
    }

    void setCloseButtonMode(TerminalTabWidget::CloseButtonMode mode)
    {
        if (closeButtonMode_ == mode) {
            return;
        }
        closeButtonMode_ = mode;
        syncCloseButtons();
    }

    TerminalTabWidget::CloseButtonMode closeButtonMode() const
    {
        return closeButtonMode_;
    }

    void refreshTabLayout()
    {
        refreshTabGeometry();
    }

    void refreshCloseButtons()
    {
        syncCloseButtons();
    }

protected:
    void tabInserted(int index) override
    {
        QTabBar::tabInserted(index);

        auto *button = new TabCloseButton(this);
        button->setProperty("qaketermCloseButton", true);
        button->installEventFilter(this);
        connect(button, &QAbstractButton::clicked, this, [this, button] {
            const int index = indexForButton(button);
            if (index >= 0 && !isTabCloseLocked(index) && callback_) {
                callback_(index);
            }
        });
        closeButtons_.insert(index, button);

        // The tab was laid out before tabInserted() was called. Re-setting its
        // unchanged text invalidates QTabBar's cached size hint now that the
        // style-sized close-button slot is available.
        QTabBar::setTabText(index, QTabBar::tabText(index));
        updateTabLayoutConstraints();
        syncCloseButtons();
        // QTabBar may not have assigned the inserted tab's final rectangle yet.
        // Re-run placement after its layout pass without delaying Always-mode
        // visibility for the newly created close button.
        QTimer::singleShot(0, this, [this] { syncCloseButtons(); });
    }

    void tabRemoved(int index) override
    {
        QTabBar::tabRemoved(index);
        if (index >= 0 && index < closeButtons_.size()) {
            if (closeButtons_.at(index)) {
                closeButtons_.at(index)->deleteLater();
            }
            closeButtons_.removeAt(index);
        }
        updateTabLayoutConstraints();
        syncCloseButtons();
    }

    void tabLayoutChange() override
    {
        QTabBar::tabLayoutChange();
        updateTabLayoutConstraints();
        syncCloseButtons();
    }

    bool event(QEvent *event) override
    {
        switch (event->type()) {
        case QEvent::HoverEnter:
        case QEvent::HoverMove:
            hoverPosition_ = static_cast<QHoverEvent *>(event)->position().toPoint();
            break;
        case QEvent::Enter:
            hoverPosition_ = static_cast<QEnterEvent *>(event)->position().toPoint();
            break;
        case QEvent::HoverLeave:
        case QEvent::Leave: {
            // Keep the hover target only when the pointer entered one of the
            // tab bar's close buttons. A synthetic Leave while the cursor is
            // still over the tab bar must clear the hover state.
            QWidget *underMouse = QApplication::widgetAt(QCursor::pos());
            auto *closeButton = dynamic_cast<TabCloseButton *>(underMouse);
            if (closeButton && closeButton->parentWidget() == this) {
                hoverPosition_ = closeButton->mapTo(this,
                    closeButton->rect().center());
            } else {
                hoverPosition_ = QPoint(-1, -1);
            }
            break;
        }
        case QEvent::MouseButtonPress: {
            auto *mouse = static_cast<QMouseEvent *>(event);
            if (mouse->button() == Qt::LeftButton) {
                leftPressPosition_ = mouse->position().toPoint();
                leftPressActive_ = isMovable() && tabAt(leftPressPosition_) >= 0;
                draggingTabs_ = false;
            }
            break;
        }
        case QEvent::MouseMove: {
            auto *mouse = static_cast<QMouseEvent *>(event);
            hoverPosition_ = mouse->position().toPoint();
            if (!mouse->buttons().testFlag(Qt::LeftButton)) {
                leftPressActive_ = false;
                draggingTabs_ = false;
            } else if (leftPressActive_
                       && (hoverPosition_ - leftPressPosition_).manhattanLength()
                           > QApplication::startDragDistance()) {
                draggingTabs_ = true;
            }
            break;
        }
        case QEvent::MouseButtonRelease:
            if (static_cast<QMouseEvent *>(event)->button() == Qt::LeftButton) {
                leftPressActive_ = false;
                draggingTabs_ = false;
            }
            break;
        case QEvent::UngrabMouse:
            leftPressActive_ = false;
            draggingTabs_ = false;
            break;
        default:
            break;
        }

        const bool handled = QTabBar::event(event);
        switch (event->type()) {
        case QEvent::HoverEnter:
        case QEvent::HoverMove:
        case QEvent::HoverLeave:
        case QEvent::Enter:
        case QEvent::Leave:
        case QEvent::MouseMove:
        case QEvent::MouseButtonPress:
        case QEvent::MouseButtonRelease:
        case QEvent::UngrabMouse:
        case QEvent::Resize:
        case QEvent::Show:
        case QEvent::LayoutRequest:
        case QEvent::StyleChange:
        case QEvent::FontChange:
        case QEvent::ApplicationFontChange:
        case QEvent::Wheel:
            if (event->type() == QEvent::StyleChange
                || event->type() == QEvent::FontChange
                || event->type() == QEvent::ApplicationFontChange) {
                refreshTabGeometry();
            }
            updateTabLayoutConstraints();
            syncCloseButtons();
            break;
        default:
            break;
        }
        return handled;
    }

    bool eventFilter(QObject *watched, QEvent *event) override
    {
        auto *button = dynamic_cast<TabCloseButton *>(watched);
        if (!button) {
            return QTabBar::eventFilter(watched, event);
        }

        if (event->type() == QEvent::Enter) {
            hoverPosition_ = button->mapTo(this,
                static_cast<QEnterEvent *>(event)->position().toPoint());
            syncCloseButtons();
        } else if (event->type() == QEvent::MouseMove) {
            hoverPosition_ = button->mapTo(this,
                static_cast<QMouseEvent *>(event)->position().toPoint());
            syncCloseButtons();
        } else if (event->type() == QEvent::Leave) {
            hoverPosition_ = mapFromGlobal(QCursor::pos());
            if (!rect().contains(hoverPosition_)) {
                hoverPosition_ = QPoint(-1, -1);
            }
            syncCloseButtons();
        } else if (event->type() == QEvent::MouseButtonPress
                   || event->type() == QEvent::MouseButtonRelease) {
            auto *mouse = static_cast<QMouseEvent *>(event);
            if (mouse->button() == Qt::MiddleButton) {
                if (event->type() == QEvent::MouseButtonRelease) {
                    const int index = indexForButton(button);
                    if (index >= 0 && callback_) {
                        callback_(index);
                    }
                }
                mouse->accept();
                return true;
            }
        }
        return QTabBar::eventFilter(watched, event);
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::MiddleButton) {
            event->accept();
            return;
        }
        QTabBar::mousePressEvent(event);
    }

    void mouseReleaseEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::MiddleButton) {
            const int index = tabAt(event->position().toPoint());
            if (index >= 0 && !isTabCloseLocked(index) && callback_) {
                callback_(index);
            }
            event->accept();
            return;
        }
        QTabBar::mouseReleaseEvent(event);
    }

    QSize tabSizeHint(int index) const override
    {
        if (index < 0 || index >= count()) {
            return QTabBar::tabSizeHint(index);
        }

        const QSize closeSize = closeButtonSize(index);
        QSize size = QTabBar::tabSizeHint(index);
        QStyleOptionTab option;
        initStyleOption(&option, index);
        const bool verticalLabels = isVerticalTabShape();
        const int maximumLabelExtent = titleLimit_ > 0
            ? qMax(48, fontMetrics().horizontalAdvance(limitTabLabel(tabText(index), titleLimit_)) + 36)
            : maximumTabLabelExtent(fontMetrics());
        if (verticalLabels)
            size.setHeight(qMin(size.height(), maximumLabelExtent));
        else
            size.setWidth(qMin(size.width(), maximumLabelExtent));
        const int spacingMetric = style()->pixelMetric(
            verticalLabels ? QStyle::PM_TabBarTabVSpace : QStyle::PM_TabBarTabHSpace,
            &option, this);
        const int gap = qMax(0, spacingMetric / 2);
        if (verticalLabels) {
            size.rheight() += closeSize.height() + gap;
            size.setWidth(qMax(size.width(), closeSize.width() + gap * 2));
        } else {
            size.rwidth() += closeSize.width() + gap;
            size.setHeight(qMax(size.height(), closeSize.height() + gap));
        }
        return size;
    }

    void initStyleOption(QStyleOptionTab *option, int index) const override
    {
        QTabBar::initStyleOption(option, index);
        if (index < 0 || index >= count()) {
            return;
        }

        // The close widget is deliberately not registered with QTabBar: its
        // internal layout assumes it follows the tab's native rotated shape
        // and can produce style-dependent geometry. Reserve its space
        // explicitly and keep tab painting under the active Qt style.
        const QRect textRect = style()->subElementRect(QStyle::SE_TabBarTabText,
                                                       option, this);
        const QSize closeSize = closeButtonSize(index);
        const int spacingMetric = style()->pixelMetric(
            isVerticalTabShape() ? QStyle::PM_TabBarTabVSpace : QStyle::PM_TabBarTabHSpace,
            option, this);
        const int occupied = (isVerticalTabShape() ? closeSize.height() : closeSize.width())
            + qMax(0, spacingMetric);
        option->text = fontMetrics().elidedText(limitTabLabel(tabText(index), titleLimit_), elideMode(),
            qMax(0, textRect.width() - occupied), Qt::TextShowMnemonic);
    }



private:
    bool isTabCloseLocked(int index) const
    {
        const auto *owner = qobject_cast<const QTabWidget *>(parentWidget());
        const QWidget *page = owner ? owner->widget(index) : nullptr;
        return page && page->property("qaketermCloseLocked").toBool();
    }

    int indexForButton(const TabCloseButton *button) const
    {
        for (int index = 0; index < closeButtons_.size(); ++index) {
            if (closeButtons_.at(index) == button) {
                return index;
            }
        }
        return -1;
    }

    TabCloseButton *closeButton(int index) const
    {
        return index >= 0 && index < closeButtons_.size()
            ? closeButtons_.at(index).data() : nullptr;
    }

    QSize closeButtonSize(int index) const
    {
        const TabCloseButton *button = closeButton(index);
        if (button) {
            return button->sizeHint();
        }
        QStyleOption option;
        option.initFrom(this);
        const int width = style()->pixelMetric(QStyle::PM_TabCloseIndicatorWidth,
                                               &option, this);
        const int height = style()->pixelMetric(QStyle::PM_TabCloseIndicatorHeight,
                                                &option, this);
        const int iconExtent = qMax(1, style()->pixelMetric(QStyle::PM_SmallIconSize,
                                                           &option, this));
        return QSize(qMax(iconExtent, width), qMax(iconExtent, height));
    }

    bool isVerticalTabShape() const
    {
        return shape() == QTabBar::RoundedWest || shape() == QTabBar::TriangularWest
            || shape() == QTabBar::RoundedEast || shape() == QTabBar::TriangularEast;
    }

    void refreshTabGeometry()
    {
        for (int index = 0; index < count(); ++index) {
            const QString text = QTabBar::tabText(index);
            QTabBar::setTabText(index, text);
            if (auto *button = closeButton(index)) {
                button->setFixedSize(button->sizeHint());
                button->updateGeometry();
            }
        }
        updateTabLayoutConstraints();
        updateGeometry();
        update();
    }

    void updateTabLayoutConstraints()
    {
        if (updatingTabConstraints_) {
            return;
        }

        updatingTabConstraints_ = true;
        if (maximumHeight() != QWIDGETSIZE_MAX) {
            setMaximumHeight(QWIDGETSIZE_MAX);
        }
        const bool shouldExpand = !documentMode();
        if (expanding() != shouldExpand) {
            setExpanding(shouldExpand);
        }
        updatingTabConstraints_ = false;
    }

    void syncCloseButtons()
    {
        if (syncingCloseButtons_) {
            return;
        }
        syncingCloseButtons_ = true;

        const int hoveredIndex = rect().contains(hoverPosition_)
            ? tabAt(hoverPosition_) : -1;
        const bool verticalLabels = isVerticalTabShape();
        const bool rightTabs = shape() == QTabBar::RoundedEast
            || shape() == QTabBar::TriangularEast;

        for (int index = 0; index < closeButtons_.size(); ++index) {
            auto *button = closeButton(index);
            if (!button) {
                continue;
            }
            button->setProperty("qaketermTabIndex", index);
            button->setProperty("qaketermTabSelected", index == currentIndex());
            button->setProperty("qaketermAlwaysVisible",
                closeButtonMode_ == TerminalTabWidget::CloseButtonMode::Always);
            button->setProperty("qaketermHoverVisible",
                closeButtonMode_ == TerminalTabWidget::CloseButtonMode::OnHover
                    && index == hoveredIndex);

            const bool locked = isTabCloseLocked(index);
            button->setCloseLocked(locked);
            const bool shouldBeVisible = locked || (
                closeButtonMode_ == TerminalTabWidget::CloseButtonMode::Always
                || (closeButtonMode_ == TerminalTabWidget::CloseButtonMode::OnHover
                    && index == hoveredIndex));
            const QRect tab = tabRect(index);
            if (draggingTabs_) {
                button->hide();
                continue;
            }
            if (!tab.isValid()) {
                // A tab inserted during QTabWidget's internal stack update can
                // briefly have no final rectangle. Keep Always mode semantics
                // immediately; tabInserted() schedules a geometry refresh.
                button->setGlyphVisible(shouldBeVisible);
                continue;
            }
            if (!tab.intersects(rect())) {
                button->hide();
                continue;
            }

            QStyleOptionTab tabOption;
            initStyleOption(&tabOption, index);
            const int spacingMetric = style()->pixelMetric(
                verticalLabels ? QStyle::PM_TabBarTabVSpace : QStyle::PM_TabBarTabHSpace,
                &tabOption, this);
            const int preferredInset = qMax(0, spacingMetric / 2);
            const QSize buttonSize = button->sizeHint();
            QPoint position;
            if (verticalLabels) {
                const int inset = qMin(preferredInset,
                    qMax(0, (tab.height() - buttonSize.height()) / 2));
                position = QPoint(tab.center().x() - buttonSize.width() / 2,
                    rightTabs ? tab.bottom() - inset - buttonSize.height() + 1
                              : tab.top() + inset);
            } else {
                const int inset = qMin(preferredInset,
                    qMax(0, (tab.width() - buttonSize.width()) / 2));
                position = QPoint(tab.right() - inset - buttonSize.width() + 1,
                                  tab.center().y() - buttonSize.height() / 2);
                if (layoutDirection() == Qt::RightToLeft) {
                    position.setX(tab.left() + inset);
                }
            }
            button->move(position);

            button->setGlyphVisible(shouldBeVisible);
        }

        syncingCloseButtons_ = false;
    }

    std::function<void(int)> callback_;
    QVector<QPointer<TabCloseButton>> closeButtons_;
    TerminalTabWidget::CloseButtonMode closeButtonMode_ =
        TerminalTabWidget::CloseButtonMode::OnHover;
    QPoint hoverPosition_{-1, -1};
    QPoint leftPressPosition_;
    bool leftPressActive_ = false;
    bool draggingTabs_ = false;
    bool syncingCloseButtons_ = false;
    bool updatingTabConstraints_ = false;
    int titleLimit_ = 0;
};

void TerminalTabWidget::setTitleCharacterLimit(int limit)
{
    tabBar_->setTitleCharacterLimit(qMax(0, limit));
}

TerminalTabWidget::TerminalTabWidget(QWidget *parent)
    : QTabWidget(parent)
{
    tabBar_ = new MiddleClickTabBar(
        [this](int index) { emit tabCloseRequested(index); }, this);
    tabBar_->setElideMode(Qt::ElideMiddle);
    setTabBar(tabBar_);
    connect(tabBar_, &QTabBar::tabMoved, this, [this](int, int) {
        if (restoringPinnedPage_) {
            return;
        }
        QTimer::singleShot(0, this, [this] {
            if (restoringPinnedPage_) {
                return;
            }
            for (int index = 1; index < count(); ++index) {
                QWidget *page = widget(index);
                if (page && page->property("qaketermSpecialPage").toBool()) {
                    restoringPinnedPage_ = true;
                    tabBar_->moveTab(index, 0);
                    restoringPinnedPage_ = false;
                    break;
                }
            }
        });
    });

    nextTabAction_ = new QAction(tr("Next tab"), this);
    nextTabAction_->setObjectName(QStringLiteral("nextTabAction"));
    nextTabAction_->setShortcut(QKeySequence(QStringLiteral("Ctrl+Tab")));
    nextTabAction_->setShortcutContext(Qt::WindowShortcut);
    addAction(nextTabAction_);
    connect(nextTabAction_, &QAction::triggered, this, [this] {
        const int pageCount = count();
        for (int step = 1; step <= pageCount; ++step) {
            const int candidate = (currentIndex() + step) % pageCount;
            QWidget *page = widget(candidate);
            if (page && !page->property("qaketermSpecialPage").toBool()) {
                setCurrentIndex(candidate);
                return;
            }
        }
    });

    previousTabAction_ = new QAction(tr("Previous tab"), this);
    previousTabAction_->setObjectName(QStringLiteral("previousTabAction"));
    previousTabAction_->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+Tab")));
    previousTabAction_->setShortcutContext(Qt::WindowShortcut);
    addAction(previousTabAction_);
    connect(previousTabAction_, &QAction::triggered, this, [this] {
        const int pageCount = count();
        for (int step = 1; step <= pageCount; ++step) {
            const int candidate = (currentIndex() - step + pageCount * 2) % pageCount;
            QWidget *page = widget(candidate);
            if (page && !page->property("qaketermSpecialPage").toBool()) {
                setCurrentIndex(candidate);
                return;
            }
        }
    });
}

void TerminalTabWidget::setNavigationShortcuts(const QKeySequence &next,
                                               const QKeySequence &previous)
{
    nextTabAction_->setShortcut(next);
    previousTabAction_->setShortcut(previous);
}

void TerminalTabWidget::keyPressEvent(QKeyEvent *event)
{
    if ((event->key() == Qt::Key_Tab || event->key() == Qt::Key_Backtab)
        && event->modifiers().testFlag(Qt::ControlModifier)) {
        // QTabWidget has a built-in Ctrl+Tab handler. Navigation is managed by
        // the configurable window actions above, so an empty/reassigned
        // shortcut must not leave the Qt default active behind the user's back.
        event->accept();
        return;
    }
    QTabWidget::keyPressEvent(event);
}

void TerminalTabWidget::setTabPosition(QTabWidget::TabPosition position)
{
    QTabWidget::setTabPosition(position);
    tabBar_->refreshTabLayout();
}

void TerminalTabWidget::setDocumentMode(bool enabled)
{
    QTabWidget::setDocumentMode(enabled);
    tabBar_->refreshTabLayout();
}

QTabBar *TerminalTabWidget::nativeTabBar() const
{
    return tabBar_;
}

void TerminalTabWidget::setCloseButtonMode(CloseButtonMode mode)
{
    tabBar_->setCloseButtonMode(mode);
}

TerminalTabWidget::CloseButtonMode TerminalTabWidget::closeButtonMode() const
{
    return tabBar_->closeButtonMode();
}

void TerminalTabWidget::refreshCloseButtons()
{
    tabBar_->refreshCloseButtons();
}
