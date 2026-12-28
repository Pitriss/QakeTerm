#include "TerminalButtonPanel.h"
#include "TabLabelDisplay.h"
#include "TabCloseLockIcon.h"

#include <QApplication>
#include <QButtonGroup>
#include <QContextMenuEvent>
#include <QCursor>
#include <QDrag>
#include <QDropEvent>
#include <QEvent>
#include <QFontMetrics>
#include <QIcon>
#include <QMimeData>
#include <QMouseEvent>
#include <QScrollArea>
#include <QStyle>
#include <QStyleOptionToolButton>
#include <QStylePainter>
#include <QTabBar>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidget>
#include <functional>

namespace {

constexpr auto TabIndexMimeType = "application/x-qaketerm-tab-index";

int maximumTabLabelExtent(const QFontMetrics &metrics)
{
    return qBound(160, metrics.averageCharWidth() * 28, 260);
}

bool isMovableTabMime(const QMimeData *mime, const TerminalTabWidget *tabs)
{
    if (!mime || !tabs || !mime->hasFormat(QString::fromLatin1(TabIndexMimeType))) {
        return false;
    }
    bool ok = false;
    const int from = mime->data(QString::fromLatin1(TabIndexMimeType)).toInt(&ok);
    if (!ok || from < 0 || from >= tabs->count()) {
        return false;
    }
    const QWidget *source = tabs->widget(from);
    return source && !source->property("qaketermSpecialPage").toBool();
}

class DragToolButton final : public QToolButton
{
public:
    explicit DragToolButton(QWidget *parent = nullptr)
        : QToolButton(parent)
    {
        setMouseTracking(true);
        setAcceptDrops(true);
        closeButton_ = new QToolButton(this);
        closeButton_->setAutoRaise(true);
        closeButton_->setToolButtonStyle(Qt::ToolButtonIconOnly);
        closeButton_->setFocusPolicy(Qt::NoFocus);
        closeButton_->setCursor(Qt::ArrowCursor);
        closeButton_->setToolTip(tr("Close terminal"));
        closeButton_->setAccessibleName(tr("Close terminal"));
        closeButton_->setProperty("qaketermPanelCloseButton", true);
        closeButton_->setMouseTracking(true);
        closeButton_->setAttribute(Qt::WA_Hover, true);
        closeButton_->setAcceptDrops(true);
        closeButton_->hide();
    }

    void setTabIndex(int index)
    {
        tabIndex_ = index;
        closeButton_->setProperty("qaketermPanelTabIndex", index);
    }

    void setFullText(const QString &text)
    {
        fullText_ = text;
        setText(text);
        setAccessibleName(text);
        update();
    }

    void setTitleCharacterLimit(int limit)
    {
        if (titleLimit_ == limit) return;
        titleLimit_ = limit;
        updateGeometry();
        update();
    }

    QSize minimumSizeHint() const override
    {
        auto size = QToolButton::minimumSizeHint();
        size.setWidth(0);
        return size;
    }

    QSize sizeHint() const override
    {
        QSize size = QToolButton::sizeHint();
        // Preserve the full semantic label while preventing a long session
        // title from inflating the preferred width of the whole button panel.
        // paintEvent() still elides the visible text to the actual row width.
        size.setWidth(qMin(size.width(), maximumTabLabelExtent(fontMetrics())));
        return size;
    }

    QToolButton *closeButton() const
    {
        return closeButton_;
    }

    void setCloseMode(TerminalTabWidget::CloseButtonMode mode)
    {
        closeMode_ = mode;
        updateCloseButtonVisibility();
    }

    void setCloseLocked(bool locked)
    {
        if (closeLocked_ == locked) {
            return;
        }
        closeLocked_ = locked;
        closeButton_->setProperty("qaketermCloseLockIndicator", locked);
        const QString label = locked ? tr("Locked tab; unlock in the context menu") : tr("Close terminal");
        closeButton_->setToolTip(label);
        closeButton_->setAccessibleName(label);
        closeButton_->setEnabled(!locked);
        refreshStyleMetrics();
        updateCloseButtonVisibility();
    }

    void setHovered(bool hovered)
    {
        hovered_ = hovered;
        updateCloseButtonVisibility();
    }

    void refreshStyleMetrics()
    {
        QStyleOptionToolButton option;
        option.initFrom(this);
        QStyle *activeStyle = style();
        const int iconExtent = qMax(1, activeStyle->pixelMetric(
            QStyle::PM_SmallIconSize, &option, this));
        closeButton_->setIconSize(QSize(iconExtent, iconExtent));
        QIcon icon = activeStyle->standardIcon(QStyle::SP_TabCloseButton,
                                               &option, closeButton_);
        if (icon.isNull()) {
            icon = activeStyle->standardIcon(QStyle::SP_DialogCloseButton,
                                             &option, closeButton_);
        }
        if (icon.isNull()) {
            icon = QIcon::fromTheme(QStringLiteral("window-close"));
        }
        closeButton_->setIcon(closeLocked_ ? tabCloseLockIcon(palette()) : icon);

        QSize size = closeButton_->sizeHint();
        size.setWidth(qMax(size.width(), activeStyle->pixelMetric(
            QStyle::PM_TabCloseIndicatorWidth, &option, this)));
        size.setHeight(qMax(size.height(), activeStyle->pixelMetric(
            QStyle::PM_TabCloseIndicatorHeight, &option, this)));
        closeButtonSize_ = size.expandedTo(QSize(iconExtent, iconExtent));
        closeButton_->setFixedSize(closeButtonSize_);
        updateCloseButtonGeometry();
        updateGeometry();
        update();
    }

    std::function<void(int)> dropCallback;
    std::function<bool(const QMimeData *)> canDropCallback;

protected:
    bool event(QEvent *event) override
    {
        if (event->type() == QEvent::DragEnter
            || event->type() == QEvent::DragMove
            || event->type() == QEvent::Drop) {
            auto *drop = static_cast<QDropEvent *>(event);
            if (drop->mimeData()->hasFormat(QString::fromLatin1(TabIndexMimeType))) {
                if (canDropCallback && !canDropCallback(drop->mimeData())) {
                    drop->ignore();
                    return true;
                }
                if (event->type() == QEvent::Drop) {
                    bool ok = false;
                    const int from = drop->mimeData()
                        ->data(QString::fromLatin1(TabIndexMimeType)).toInt(&ok);
                    if (ok && dropCallback) {
                        dropCallback(from);
                    }
                }
                drop->setDropAction(Qt::MoveAction);
                drop->accept();
                return true;
            }
        }
        return QToolButton::event(event);
    }

    void paintEvent(QPaintEvent *) override
    {
        QStyleOptionToolButton option;
        initStyleOption(&option);
        const int margin = qMax(0, style()->pixelMetric(QStyle::PM_ButtonMargin,
                                                        &option, this));
        const int closeGap = qMax(0, style()->pixelMetric(QStyle::PM_LayoutHorizontalSpacing,
                                                         &option, this) / 2);
        int availableWidth = rect().width() - margin * 2
            - (closeButtonSize_.width() + closeGap) * 2;
        if (!option.icon.isNull()) {
            availableWidth -= option.iconSize.width() + margin;
        }
        option.text = fontMetrics().elidedText(limitTabLabel(fullText_, titleLimit_), Qt::ElideMiddle,
                                               qMax(0, availableWidth));
        QStylePainter painter(this);
        painter.drawComplexControl(QStyle::CC_ToolButton, option);
    }

    void resizeEvent(QResizeEvent *event) override
    {
        QToolButton::resizeEvent(event);
        updateCloseButtonGeometry();
    }

    void changeEvent(QEvent *event) override
    {
        QToolButton::changeEvent(event);
        if (event->type() == QEvent::StyleChange
            || event->type() == QEvent::FontChange
            || event->type() == QEvent::ApplicationFontChange
            || event->type() == QEvent::PaletteChange
            || event->type() == QEvent::ApplicationPaletteChange) {
            refreshStyleMetrics();
        }
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton) {
            pressPosition_ = event->position().toPoint();
            dragStarted_ = false;
        }
        QToolButton::mousePressEvent(event);
    }

    void mouseMoveEvent(QMouseEvent *event) override
    {
        if (property("qaketermSpecialPage").toBool()) {
            QToolButton::mouseMoveEvent(event);
            return;
        }
        if (event->buttons().testFlag(Qt::LeftButton) && !dragStarted_
            && (event->position().toPoint() - pressPosition_).manhattanLength()
                >= QApplication::startDragDistance()) {
            dragStarted_ = true;
            auto *drag = new QDrag(this);
            auto *mime = new QMimeData;
            mime->setData(QString::fromLatin1(TabIndexMimeType), QByteArray::number(tabIndex_));
            drag->setMimeData(mime);
            drag->setPixmap(grab());
            drag->exec(Qt::MoveAction);
            event->accept();
            return;
        }
        QToolButton::mouseMoveEvent(event);
    }

    void mouseReleaseEvent(QMouseEvent *event) override
    {
        if (dragStarted_ && event->button() == Qt::LeftButton) {
            dragStarted_ = false;
            setDown(false);
            event->accept();
            return;
        }
        QToolButton::mouseReleaseEvent(event);
    }

private:
    void updateCloseButtonGeometry()
    {
        if (closeButtonSize_.isEmpty()) {
            return;
        }
        QStyleOptionToolButton option;
        option.initFrom(this);
        const int margin = qMax(0, style()->pixelMetric(QStyle::PM_ButtonMargin,
                                                        &option, this));
        const int right = rect().right() - margin;
        const int x = layoutDirection() == Qt::RightToLeft
            ? rect().left() + margin : right - closeButtonSize_.width() + 1;
        const int y = rect().center().y() - closeButtonSize_.height() / 2;
        closeButton_->setGeometry(x, y, closeButtonSize_.width(), closeButtonSize_.height());
    }

    void updateCloseButtonVisibility()
    {
        const bool visible = closeLocked_ || (
            closeMode_ == TerminalTabWidget::CloseButtonMode::Always
            || (closeMode_ == TerminalTabWidget::CloseButtonMode::OnHover && hovered_));
        closeButton_->setVisible(visible);
    }

    QPoint pressPosition_;
    QString fullText_;
    int titleLimit_ = 0;
    QSize closeButtonSize_;
    QToolButton *closeButton_ = nullptr;
    int tabIndex_ = -1;
    bool dragStarted_ = false;
    bool hovered_ = false;
    bool closeLocked_ = false;
    TerminalTabWidget::CloseButtonMode closeMode_ =
        TerminalTabWidget::CloseButtonMode::OnHover;
};

} // namespace

class TerminalButtonPanel::Row final : public QWidget
{
public:
    explicit Row(TerminalButtonPanel *owner, QWidget *parent = nullptr)
        : QWidget(parent)
        , owner_(owner)
    {
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
        setMinimumWidth(0);
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(0);

        button_ = new DragToolButton(this);
        button_->setToolButtonStyle(Qt::ToolButtonTextOnly);
        button_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        button_->setMinimumWidth(0);
        button_->setCheckable(true);
        button_->setAutoRaise(false);
        button_->setFocusPolicy(Qt::StrongFocus);
        button_->setAcceptDrops(true);
        button_->setMouseTracking(true);
        button_->setAttribute(Qt::WA_Hover, true);
        button_->setProperty("qaketermPanelButton", true);
        button_->installEventFilter(this);
        button_->closeButton()->installEventFilter(this);
        layout->addWidget(button_);

        connect(button_, &QToolButton::clicked, this, [this] {
            emit owner_->activateTabRequested(index_);
        });
        connect(button_->closeButton(), &QToolButton::clicked, this, [this] {
            if (!isCloseLocked()) {
                emit owner_->closeTabRequested(index_);
            }
        });
        button_->dropCallback = [this](int from) { owner_->reorderTab(from, index_); };
        button_->canDropCallback = [this](const QMimeData *mime) {
            return isMovableTabMime(mime, owner_->tabs_);
        };
        setActiveStyle(owner_->style());
    }

    void setIndex(int index)
    {
        index_ = index;
        button_->setTabIndex(index);
        button_->setProperty("qaketermPanelTabIndex", index);
        const QWidget *page = owner_->tabs_ ? owner_->tabs_->widget(index) : nullptr;
        button_->setProperty("qaketermSpecialPage",
                             page && page->property("qaketermSpecialPage").toBool());
        button_->setCloseLocked(isCloseLocked());
    }

    int index() const { return index_; }

    void setTitle(const QString &title, const QString &toolTip)
    {
        button_->setTitleCharacterLimit(owner_->titleCharacterLimit_);
        if (button_->text() != title) {
            button_->setFullText(title);
        }
        const QString effectiveToolTip = toolTip.isEmpty() ? title : toolTip;
        if (button_->toolTip() != effectiveToolTip) {
            button_->setToolTip(effectiveToolTip);
        }
    }

    void setIcon(const QIcon &icon, const QSize &iconSize)
    {
        button_->setIcon(icon);
        if (iconSize.isValid()) {
            button_->setIconSize(iconSize);
        }
        button_->setToolButtonStyle(icon.isNull()
            ? Qt::ToolButtonTextOnly : Qt::ToolButtonTextBesideIcon);
    }

    void setChecked(bool checked)
    {
        button_->setChecked(checked);
    }

    QAbstractButton *activationButton() const
    {
        return button_;
    }

    void setCloseMode(TerminalTabWidget::CloseButtonMode mode)
    {
        button_->setCloseMode(mode);
    }

    void setActiveStyle(QStyle *activeStyle)
    {
        if (!activeStyle) {
            return;
        }
        QWidget::setStyle(activeStyle);
        button_->setStyle(activeStyle);
        button_->closeButton()->setStyle(activeStyle);
        refreshStyleMetrics();
    }

    void refreshStyleMetrics()
    {
        button_->refreshStyleMetrics();
        updateGeometry();
    }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (watched == button_ || watched == button_->closeButton()) {
            if (event->type() == QEvent::DragEnter
                || event->type() == QEvent::DragMove
                || event->type() == QEvent::Drop) {
                auto *drop = static_cast<QDropEvent *>(event);
                if (drop->mimeData()->hasFormat(QString::fromLatin1(TabIndexMimeType))) {
                    if (button_->canDropCallback
                        && !button_->canDropCallback(drop->mimeData())) {
                        drop->ignore();
                        return true;
                    }
                    if (event->type() == QEvent::Drop) {
                        bool ok = false;
                        const int from = drop->mimeData()
                            ->data(QString::fromLatin1(TabIndexMimeType)).toInt(&ok);
                        if (ok) {
                            owner_->reorderTab(from, index_);
                        }
                    }
                    drop->setDropAction(Qt::MoveAction);
                    drop->accept();
                    return true;
                }
            }
            switch (event->type()) {
            case QEvent::Enter:
            case QEvent::HoverEnter:
                button_->setHovered(true);
                break;
            case QEvent::Leave:
            case QEvent::HoverLeave: {
                QWidget *underMouse = QApplication::widgetAt(QCursor::pos());
                const bool insideButton = underMouse
                    && (underMouse == button_ || button_->isAncestorOf(underMouse));
                button_->setHovered(insideButton);
                break;
            }
            case QEvent::MouseButtonPress:
            case QEvent::MouseButtonRelease: {
                const auto *mouse = static_cast<QMouseEvent *>(event);
                if (mouse->button() == Qt::MiddleButton) {
                    if (event->type() == QEvent::MouseButtonRelease && !isCloseLocked()) {
                        emit owner_->closeTabRequested(index_);
                    }
                    return true;
                }
                break;
            }
            case QEvent::MouseButtonDblClick: {
                const auto *mouse = static_cast<QMouseEvent *>(event);
                if (watched == button_ && mouse->button() == Qt::LeftButton) {
                    emit owner_->renameTabRequested(index_);
                    return true;
                }
                break;
            }
            case QEvent::ContextMenu: {
                const auto *context = static_cast<QContextMenuEvent *>(event);
                emit owner_->contextMenuRequested(index_, context->globalPos());
                return true;
            }
            default:
                break;
            }
        }
        return QWidget::eventFilter(watched, event);
    }

private:
    bool isCloseLocked() const
    {
        const QWidget *page = owner_->tabs_ ? owner_->tabs_->widget(index_) : nullptr;
        return page && page->property("qaketermCloseLocked").toBool();
    }

    TerminalButtonPanel *owner_ = nullptr;
    DragToolButton *button_ = nullptr;
    int index_ = -1;
};

TerminalButtonPanel::TerminalButtonPanel(QWidget *parent)
    : QFrame(parent)
{
    setFrameShape(QFrame::StyledPanel);
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Expanding);
    setMinimumWidth(0);
    buttonGroup_ = new QButtonGroup(this);
    buttonGroup_->setExclusive(true);

    auto *outerLayout = new QVBoxLayout(this);
    outerLayout->setContentsMargins(0, 0, 0, 0);
    outerLayout->setSpacing(0);

    scrollArea_ = new QScrollArea(this);
    scrollArea_->setFrameShape(QFrame::NoFrame);
    scrollArea_->setMinimumWidth(0);
    scrollArea_->setWidgetResizable(true);
    scrollArea_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scrollArea_->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    scrollArea_->viewport()->setAcceptDrops(true);
    scrollArea_->viewport()->installEventFilter(this);
    outerLayout->addWidget(scrollArea_);

    rowsWidget_ = new QWidget(scrollArea_);
    rowsWidget_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    rowsWidget_->setMinimumWidth(0);
    rowsLayout_ = new QVBoxLayout(rowsWidget_);
    rowsLayout_->setContentsMargins(0, 0, 0, 0);
    rowsLayout_->setSpacing(qMax(0, style()->pixelMetric(QStyle::PM_LayoutVerticalSpacing,
                                                         nullptr, this)));
    rowsLayout_->addStretch(1);
    scrollArea_->setWidget(rowsWidget_);
}

void TerminalButtonPanel::setTabWidget(TerminalTabWidget *tabs)
{
    if (tabs_ == tabs) {
        refresh();
        return;
    }
    if (tabs_) {
        disconnect(tabs_, nullptr, this, nullptr);
        disconnect(tabs_->nativeTabBar(), nullptr, this, nullptr);
        disconnect(this, nullptr, tabs_, nullptr);
    }
    tabs_ = tabs;
    if (tabs_) {
        connect(this, &TerminalButtonPanel::activateTabRequested,
                tabs_, [tabs](int index) { tabs->setCurrentIndex(index); });
        connect(tabs_, &QTabWidget::currentChanged,
                this, &TerminalButtonPanel::refreshCurrentTab);
        connect(tabs_->nativeTabBar(), &QTabBar::tabMoved,
                this, [this](int from, int to) {
            if (from >= 0 && from < rows_.size() && to >= 0 && to < rows_.size()) {
                Row *row = rows_.takeAt(from);
                rows_.insert(to, row);
                rowsLayout_->removeWidget(row);
                rowsLayout_->insertWidget(to, row, 0);
            }
            updateRows();
        });
    }
    refresh();
}

void TerminalButtonPanel::setCloseButtonMode(TerminalTabWidget::CloseButtonMode mode)
{
    if (closeButtonMode_ == mode) {
        return;
    }
    closeButtonMode_ = mode;
    for (Row *row : rows_) {
        row->setCloseMode(mode);
    }
}

TerminalTabWidget::CloseButtonMode TerminalButtonPanel::closeButtonMode() const
{
    return closeButtonMode_;
}

void TerminalButtonPanel::setTitleCharacterLimit(int limit)
{
    titleCharacterLimit_ = qMax(0, limit);
    refresh();
}

void TerminalButtonPanel::refresh()
{
    if (!tabs_) {
        rebuildRows();
        return;
    }
    if (rows_.size() != tabs_->count()) {
        rebuildRows();
    }
    updateRows();
}

void TerminalButtonPanel::refreshCurrentTab()
{
    if (!tabs_) {
        return;
    }
    for (int index = 0; index < rows_.size(); ++index) {
        rows_.at(index)->setChecked(index == tabs_->currentIndex());
    }
}

void TerminalButtonPanel::changeEvent(QEvent *event)
{
    QFrame::changeEvent(event);
    if (event->type() == QEvent::StyleChange
        || event->type() == QEvent::FontChange
        || event->type() == QEvent::ApplicationFontChange
        || event->type() == QEvent::PaletteChange
        || event->type() == QEvent::ApplicationPaletteChange) {
        rowsLayout_->setSpacing(qMax(0, style()->pixelMetric(
            QStyle::PM_LayoutVerticalSpacing, nullptr, this)));
        for (Row *row : rows_) {
            row->setActiveStyle(style());
        }
    }
}

bool TerminalButtonPanel::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == scrollArea_->viewport()) {
        if (event->type() == QEvent::DragEnter || event->type() == QEvent::DragMove) {
            auto *drag = static_cast<QDropEvent *>(event);
            if (drag->mimeData()->hasFormat(QString::fromLatin1(TabIndexMimeType))) {
                if (!isMovableTabMime(drag->mimeData(), tabs_)) {
                    drag->ignore();
                    return true;
                }
                drag->setDropAction(Qt::MoveAction);
                drag->accept();
                return true;
            }
        } else if (event->type() == QEvent::Drop) {
            auto *drop = static_cast<QDropEvent *>(event);
            if (drop->mimeData()->hasFormat(QString::fromLatin1(TabIndexMimeType))) {
                if (!isMovableTabMime(drop->mimeData(), tabs_)) {
                    drop->ignore();
                    return true;
                }
                bool ok = false;
                const int from = drop->mimeData()->data(QString::fromLatin1(TabIndexMimeType))
                                     .toInt(&ok);
                if (ok) {
                    reorderTab(from, dropTargetIndex(drop->position().toPoint().y()));
                }
                drop->setDropAction(Qt::MoveAction);
                drop->accept();
                return true;
            }
        }
    }
    return QFrame::eventFilter(watched, event);
}

void TerminalButtonPanel::rebuildRows()
{
    while (QLayoutItem *item = rowsLayout_->takeAt(0)) {
        if (QWidget *widget = item->widget()) {
            if (auto *row = dynamic_cast<Row *>(widget)) {
                buttonGroup_->removeButton(row->activationButton());
            }
            widget->deleteLater();
        }
        delete item;
    }
    rows_.clear();

    if (tabs_) {
        for (int index = 0; index < tabs_->count(); ++index) {
            auto *row = new Row(this, rowsWidget_);
            row->setIndex(index);
            row->setCloseMode(closeButtonMode_);
            buttonGroup_->addButton(row->activationButton(), index);
            rows_.append(row);
            rowsLayout_->addWidget(row, 0);
        }
    }
    rowsLayout_->addStretch(1);
    updateRows();
}

void TerminalButtonPanel::updateRows()
{
    if (!tabs_) {
        return;
    }
    for (int index = 0; index < rows_.size() && index < tabs_->count(); ++index) {
        Row *row = rows_.at(index);
        row->setIndex(index);
        buttonGroup_->setId(row->activationButton(), index);
        row->setTitle(tabs_->tabText(index), tabs_->tabToolTip(index));
        row->setIcon(tabs_->tabIcon(index), tabs_->iconSize());
        row->setChecked(index == tabs_->currentIndex());
        row->setCloseMode(closeButtonMode_);
    }
}

void TerminalButtonPanel::reorderTab(int from, int to)
{
    if (!tabs_ || from < 0 || from >= tabs_->count() || to < 0 || to >= tabs_->count()
        || from == to) {
        return;
    }
    QWidget *source = tabs_->widget(from);
    if (source && source->property("qaketermSpecialPage").toBool()) {
        return;
    }
    QWidget *target = tabs_->widget(to);
    if (target && target->property("qaketermSpecialPage").toBool()) {
        to = qMin(1, tabs_->count() - 1);
        if (from == to) {
            return;
        }
    }

    // Keep page identity stable and perform the actual move after the Drop
    // event has returned, outside the child widget's event-filter dispatch.
    const QPointer<QWidget> sourcePage = tabs_->widget(from);
    const QPointer<QWidget> targetPage = tabs_->widget(to);
    QTimer::singleShot(0, this, [this, sourcePage, targetPage] {
        if (!tabs_ || !sourcePage || !targetPage) {
            return;
        }

        const int currentFrom = tabs_->indexOf(sourcePage);
        const int currentTo = tabs_->indexOf(targetPage);
        if (currentFrom < 0 || currentTo < 0 || currentFrom == currentTo) {
            return;
        }

        // QTabWidget listens to QTabBar::tabMoved and moves the associated
        // page in its stack. Keep that native path as the single source of
        // truth for tab order and page identity.
        tabs_->nativeTabBar()->moveTab(currentFrom, currentTo);
        refresh();
    });
}

int TerminalButtonPanel::dropTargetIndex(int y) const
{
    if (rows_.isEmpty()) {
        return -1;
    }
    const int contentY = rowsWidget_->mapFrom(scrollArea_->viewport(), QPoint(0, y)).y();
    for (int index = 0; index < rows_.size(); ++index) {
        const QRect rowRect = rows_.at(index)->geometry();
        if (contentY < rowRect.center().y()) {
            return index;
        }
    }
    return rows_.size() - 1;
}
