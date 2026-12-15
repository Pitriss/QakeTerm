#include "TerminalButtonPanel.h"

#include <QContextMenuEvent>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QProxyStyle>
#include <QSignalSpy>
#include <QScrollArea>
#include <QSplitter>
#include <QTabBar>
#include <QToolButton>
#include <QWidget>
#include <QtTest>

class ToolButtonTrackingStyle final : public QProxyStyle
{
public:
    mutable int toolButtonDraws = 0;

    void drawComplexControl(ComplexControl control, const QStyleOptionComplex *option,
                            QPainter *painter, const QWidget *widget) const override
    {
        if (control == CC_ToolButton) {
            ++toolButtonDraws;
        }
        QProxyStyle::drawComplexControl(control, option, painter, widget);
    }
};

static QToolButton *panelButton(TerminalButtonPanel &panel, int index)
{
    const auto buttons = panel.findChildren<QToolButton *>();
    for (QToolButton *button : buttons) {
        if (button->property("qaketermPanelButton").toBool()
            && button->property("qaketermPanelTabIndex").toInt() == index) {
            return button;
        }
    }
    return nullptr;
}

static QToolButton *panelCloseButton(TerminalButtonPanel &panel, int index)
{
    const auto buttons = panel.findChildren<QToolButton *>();
    for (QToolButton *button : buttons) {
        if (button->property("qaketermPanelCloseButton").toBool()
            && button->property("qaketermPanelTabIndex").toInt() == index) {
            return button;
        }
    }
    return nullptr;
}

class TerminalButtonPanelTests final : public QObject
{
    Q_OBJECT

private slots:
    void buttonsUseAvailableWidthAndKeepStableRows()
    {
        TerminalTabWidget tabs;
        tabs.addTab(new QWidget, QStringLiteral("Development"));
        tabs.addTab(new QWidget, QStringLiteral("SSH"));
        tabs.addTab(new QWidget, QStringLiteral("Build"));

        TerminalButtonPanel panel;
        panel.setTabWidget(&tabs);
        panel.resize(220, 420);
        panel.show();
        QCoreApplication::processEvents();

        QToolButton *first = panelButton(panel, 0);
        QToolButton *second = panelButton(panel, 1);
        QToolButton *third = panelButton(panel, 2);
        QVERIFY(first);
        QVERIFY(second);
        QVERIFY(third);
        QVERIFY(first->width() > 0);
        QCOMPARE(first->width(), second->width());
        QCOMPARE(second->width(), third->width());

        const QList<QRect> initialRects = {first->geometry(), second->geometry(),
                                           third->geometry()};
        panel.resize(320, 420);
        QCoreApplication::processEvents();
        QVERIFY(first->width() > initialRects.constFirst().width());
        const int rowHeight = first->height();
        tabs.setCurrentIndex(2);
        QCoreApplication::processEvents();
        QCOMPARE(first->geometry().height(), rowHeight);
        QCOMPARE(second->geometry().height(), rowHeight);
        QCOMPARE(third->geometry().height(), rowHeight);
        QCOMPARE(first->geometry().top(), initialRects.at(0).top());
        QCOMPARE(second->geometry().top(), initialRects.at(1).top());
        QCOMPARE(third->geometry().top(), initialRects.at(2).top());

        tabs.setTabText(1, QStringLiteral("a much longer remote terminal title"));
        panel.refresh();
        QCOMPARE(panelButton(panel, 1)->toolTip(),
                 QStringLiteral("a much longer remote terminal title"));
        QCOMPARE(panelButton(panel, 1)->text(),
                 QStringLiteral("a much longer remote terminal title"));
        QCOMPARE(panelButton(panel, 0)->geometry().top(), initialRects.at(0).top());
        QCOMPARE(panelButton(panel, 2)->geometry().top(), initialRects.at(2).top());
    }

    void selectingButtonActivatesMatchingTab()
    {
        TerminalTabWidget tabs;
        tabs.addTab(new QWidget, QStringLiteral("One"));
        tabs.addTab(new QWidget, QStringLiteral("Two"));
        TerminalButtonPanel panel;
        panel.setTabWidget(&tabs);
        panel.resize(220, 320);
        panel.show();
        QCoreApplication::processEvents();

        QToolButton *second = panelButton(panel, 1);
        QVERIFY(second);
        QTest::mouseClick(second, Qt::LeftButton);
        QCOMPARE(tabs.currentIndex(), 1);
        QVERIFY(second->isChecked());
        QVERIFY(!panelButton(panel, 0)->isChecked());
    }

    void lockedTabShowsLockInCloseSlotAndIgnoresMiddleClick()
    {
        TerminalTabWidget tabs;
        auto *first = new QWidget;
        tabs.addTab(first, QStringLiteral("Locked"));
        tabs.addTab(new QWidget, QStringLiteral("Open"));
        TerminalButtonPanel panel;
        panel.setTabWidget(&tabs);
        panel.setCloseButtonMode(TerminalTabWidget::CloseButtonMode::Always);
        panel.resize(240, 400);
        panel.show();
        QCoreApplication::processEvents();
        first->setProperty("qaketermCloseLocked", true);
        panel.refresh();
        auto *cross = panelCloseButton(panel, 0);
        QVERIFY(cross);
        QVERIFY(cross->isVisible());
        QVERIFY(!cross->isEnabled());
        QVERIFY(cross->property("qaketermCloseLockIndicator").toBool());
        QVERIFY(!cross->icon().isNull());
        panel.setCloseButtonMode(TerminalTabWidget::CloseButtonMode::Hidden);
        QVERIFY(cross->isVisible());
        panel.setCloseButtonMode(TerminalTabWidget::CloseButtonMode::Always);
        QSignalSpy spy(&panel, &TerminalButtonPanel::closeTabRequested);
        auto *lockedButton = panelButton(panel, 0);
        auto *openButton = panelButton(panel, 1);
        QVERIFY(lockedButton);
        QVERIFY(openButton);
        QTest::mouseClick(lockedButton, Qt::MiddleButton);
        QCOMPARE(spy.count(), 0);
        QTest::mouseClick(openButton, Qt::MiddleButton);
        QCOMPARE(spy.count(), 1);
        first->setProperty("qaketermCloseLocked", false);
        panel.refresh();
        QVERIFY(cross->isVisible());
        QVERIFY(cross->isEnabled());
        QVERIFY(!cross->property("qaketermCloseLockIndicator").toBool());
    }

    void closeModesKeepSlotAndMiddleClickWorks()
    {
        using CloseMode = TerminalTabWidget::CloseButtonMode;
        TerminalTabWidget tabs;
        tabs.addTab(new QWidget, QStringLiteral("One"));
        tabs.addTab(new QWidget, QStringLiteral("Two"));
        TerminalButtonPanel panel;
        panel.setTabWidget(&tabs);
        panel.resize(240, 320);
        panel.show();
        QCoreApplication::processEvents();

        QSignalSpy closeSpy(&panel, &TerminalButtonPanel::closeTabRequested);
        QVERIFY(closeSpy.isValid());
        for (const CloseMode mode : {CloseMode::Hidden, CloseMode::OnHover, CloseMode::Always}) {
            panel.setCloseButtonMode(mode);
            QToolButton *mainButton = panelButton(panel, 1);
            QToolButton *closeButton = panelCloseButton(panel, 1);
            QVERIFY(mainButton);
            QVERIFY(closeButton);
            QCOMPARE(closeButton->parentWidget(), mainButton);
            QCOMPARE(closeButton->isVisible(), mode == CloseMode::Always);
            if (mode == CloseMode::OnHover) {
                QTest::mouseMove(mainButton, mainButton->rect().center());
                QTRY_VERIFY(closeButton->isVisible());
            }
            const QRect slotGeometry = closeButton->parentWidget()->geometry();
            QTest::mouseClick(mainButton, Qt::MiddleButton);
            QCOMPARE(closeSpy.count(), 1);
            QCOMPARE(closeSpy.takeFirst().at(0).toInt(), 1);
            QCOMPARE(closeButton->parentWidget()->geometry(), slotGeometry);
            if (mode != CloseMode::Hidden) {
                QTest::mouseMove(mainButton, mainButton->rect().center());
                QTRY_VERIFY(closeButton->isVisible());
                QTest::mouseClick(closeButton, Qt::MiddleButton);
                QCOMPARE(closeSpy.count(), 1);
                QCOMPARE(closeSpy.takeFirst().at(0).toInt(), 1);
            }
        }
    }

    void renameAndContextMenuRequestsAreForwarded()
    {
        TerminalTabWidget tabs;
        tabs.addTab(new QWidget, QStringLiteral("One"));
        TerminalButtonPanel panel;
        panel.setTabWidget(&tabs);
        panel.resize(240, 180);
        panel.show();
        QCoreApplication::processEvents();

        QSignalSpy renameSpy(&panel, &TerminalButtonPanel::renameTabRequested);
        QSignalSpy contextSpy(&panel, &TerminalButtonPanel::contextMenuRequested);
        QVERIFY(renameSpy.isValid());
        QVERIFY(contextSpy.isValid());
        QToolButton *button = panelButton(panel, 0);
        QVERIFY(button);
        QTest::mouseDClick(button, Qt::LeftButton);
        QCOMPARE(renameSpy.count(), 1);
        QCOMPARE(renameSpy.takeFirst().at(0).toInt(), 0);

        QContextMenuEvent context(QContextMenuEvent::Mouse, button->rect().center(),
                                  button->mapToGlobal(button->rect().center()));
        QCoreApplication::sendEvent(button, &context);
        QCOMPARE(contextSpy.count(), 1);
        QCOMPARE(contextSpy.takeFirst().at(0).toInt(), 0);
    }

    void dragDropReordersTheUnderlyingTabs()
    {
        TerminalTabWidget tabs;
        QWidget *firstPage = new QWidget;
        QWidget *secondPage = new QWidget;
        QWidget *thirdPage = new QWidget;
        tabs.addTab(firstPage, QStringLiteral("First"));
        tabs.addTab(secondPage, QStringLiteral("Second"));
        tabs.addTab(thirdPage, QStringLiteral("Third"));
        tabs.setMovable(true);
        TerminalButtonPanel panel;
        panel.setTabWidget(&tabs);
        panel.resize(240, 360);
        panel.show();
        QCoreApplication::processEvents();

        QSignalSpy movedSpy(tabs.nativeTabBar(), &QTabBar::tabMoved);
        QVERIFY(movedSpy.isValid());

        QToolButton *third = panelButton(panel, 2);
        QVERIFY(third);
        QMimeData mime;
        mime.setData(QStringLiteral("application/x-qaketerm-tab-index"), QByteArrayLiteral("0"));

        QDragEnterEvent enter(third->rect().center(), Qt::MoveAction, &mime,
                              Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(third, &enter);
        QVERIFY(enter.isAccepted());
        QDragMoveEvent move(third->rect().center(), Qt::MoveAction, &mime,
                            Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(third, &move);
        QVERIFY(move.isAccepted());
        QDropEvent drop(QPointF(third->rect().center()), Qt::MoveAction, &mime,
                        Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(third, &drop);
        QVERIFY(drop.isAccepted());

        QTRY_COMPARE(movedSpy.count(), 1);
        QCOMPARE(tabs.tabText(0), QStringLiteral("Second"));
        QCOMPARE(tabs.tabText(1), QStringLiteral("Third"));
        QCOMPARE(tabs.tabText(2), QStringLiteral("First"));
        QCOMPARE(tabs.widget(0), secondPage);
        QCOMPARE(tabs.widget(1), thirdPage);
        QCOMPARE(tabs.widget(2), firstPage);
        QCOMPARE(panelButton(panel, 0)->text(), QStringLiteral("Second"));
        QCOMPARE(panelButton(panel, 1)->text(), QStringLiteral("Third"));
        QCOMPARE(panelButton(panel, 2)->text(), QStringLiteral("First"));

        // The close button is a child overlay and must accept the same drop
        // payload rather than swallowing the drag operation.
        panel.setCloseButtonMode(TerminalTabWidget::CloseButtonMode::Always);
        QToolButton *firstCloseButton = panelCloseButton(panel, 0);
        QVERIFY(firstCloseButton);
        mime.setData(QStringLiteral("application/x-qaketerm-tab-index"), QByteArrayLiteral("2"));
        QDragEnterEvent closeEnter(firstCloseButton->rect().center(), Qt::MoveAction, &mime,
                                   Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(firstCloseButton, &closeEnter);
        QVERIFY(closeEnter.isAccepted());
        QDragMoveEvent closeMove(firstCloseButton->rect().center(), Qt::MoveAction, &mime,
                                 Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(firstCloseButton, &closeMove);
        QVERIFY(closeMove.isAccepted());
        QDropEvent closeDrop(QPointF(firstCloseButton->rect().center()), Qt::MoveAction, &mime,
                             Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(firstCloseButton, &closeDrop);
        QVERIFY(closeDrop.isAccepted());

        QTRY_COMPARE(movedSpy.count(), 2);
        QCOMPARE(tabs.tabText(0), QStringLiteral("First"));
        QCOMPARE(tabs.tabText(1), QStringLiteral("Second"));
        QCOMPARE(tabs.tabText(2), QStringLiteral("Third"));
        QCOMPARE(tabs.widget(0), firstPage);
        QCOMPARE(tabs.widget(1), secondPage);
        QCOMPARE(tabs.widget(2), thirdPage);
        QCOMPARE(panelButton(panel, 0)->text(), QStringLiteral("First"));
        QCOMPARE(panelButton(panel, 1)->text(), QStringLiteral("Second"));
        QCOMPARE(panelButton(panel, 2)->text(), QStringLiteral("Third"));
    }

    void buttonsWorkWhenPanelIsOnTheRightSide()
    {
        QSplitter splitter(Qt::Horizontal);
        auto *tabs = new TerminalTabWidget(&splitter);
        QWidget *firstPage = new QWidget;
        QWidget *secondPage = new QWidget;
        QWidget *thirdPage = new QWidget;
        tabs->addTab(firstPage, QStringLiteral("First"));
        tabs->addTab(secondPage, QStringLiteral("Second"));
        tabs->addTab(thirdPage, QStringLiteral("Third"));

        auto *panel = new TerminalButtonPanel(&splitter);
        splitter.addWidget(tabs);
        splitter.addWidget(panel);
        panel->setTabWidget(tabs);
        splitter.resize(900, 360);
        splitter.setSizes({660, 240});
        splitter.show();
        QCoreApplication::processEvents();

        QCOMPARE(splitter.indexOf(tabs), 0);
        QCOMPARE(splitter.indexOf(panel), 1);
        QVERIFY(panel->isVisible());
        QVERIFY(panel->width() > 0);
        QVERIFY(panelButton(*panel, 0));
        QVERIFY(panelButton(*panel, 1));
        QVERIFY(panelButton(*panel, 2));

        QTest::mouseClick(panelButton(*panel, 1), Qt::LeftButton);
        QCOMPARE(tabs->currentIndex(), 1);
        QCOMPARE(tabs->currentWidget(), secondPage);

        QSignalSpy movedSpy(tabs->nativeTabBar(), &QTabBar::tabMoved);
        QVERIFY(movedSpy.isValid());
        QToolButton *third = panelButton(*panel, 2);
        QVERIFY(third);
        QMimeData mime;
        mime.setData(QStringLiteral("application/x-qaketerm-tab-index"), QByteArrayLiteral("0"));
        QDragEnterEvent enter(third->rect().center(), Qt::MoveAction, &mime,
                              Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(third, &enter);
        QVERIFY(enter.isAccepted());
        QDragMoveEvent move(third->rect().center(), Qt::MoveAction, &mime,
                            Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(third, &move);
        QVERIFY(move.isAccepted());
        QDropEvent drop(QPointF(third->rect().center()), Qt::MoveAction, &mime,
                        Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(third, &drop);
        QVERIFY(drop.isAccepted());

        QTRY_COMPARE(movedSpy.count(), 1);
        QCOMPARE(tabs->tabText(0), QStringLiteral("Second"));
        QCOMPARE(tabs->tabText(1), QStringLiteral("Third"));
        QCOMPARE(tabs->tabText(2), QStringLiteral("First"));
        QCOMPARE(tabs->widget(0), secondPage);
        QCOMPARE(tabs->widget(1), thirdPage);
        QCOMPARE(tabs->widget(2), firstPage);
        QCOMPARE(panelButton(*panel, 0)->text(), QStringLiteral("Second"));
        QCOMPARE(panelButton(*panel, 1)->text(), QStringLiteral("Third"));
        QCOMPARE(panelButton(*panel, 2)->text(), QStringLiteral("First"));
    }

    void settingsPageRemainsFirstAndCannotBeDragged()
    {
        TerminalTabWidget tabs;
        auto *settingsPage = new QWidget;
        settingsPage->setProperty("qaketermSpecialPage", true);
        QWidget *firstPage = new QWidget;
        QWidget *secondPage = new QWidget;
        tabs.insertTab(0, settingsPage, QStringLiteral("Settings"));
        tabs.addTab(firstPage, QStringLiteral("First"));
        tabs.addTab(secondPage, QStringLiteral("Second"));

        TerminalButtonPanel panel;
        panel.setTabWidget(&tabs);
        panel.resize(240, 360);
        panel.show();
        QCoreApplication::processEvents();

        QToolButton *settingsButton = panelButton(panel, 0);
        QToolButton *firstButton = panelButton(panel, 1);
        QToolButton *secondButton = panelButton(panel, 2);
        QVERIFY(settingsButton && firstButton && secondButton);
        QVERIFY(settingsButton->property("qaketermSpecialPage").toBool());

        QSignalSpy movedSpy(tabs.nativeTabBar(), &QTabBar::tabMoved);
        QVERIFY(movedSpy.isValid());
        QMimeData mime;
        mime.setData(QStringLiteral("application/x-qaketerm-tab-index"), QByteArrayLiteral("0"));
        const QPoint firstButtonCenter = firstButton->rect().center();
        QDragEnterEvent settingsSourceEnter(firstButtonCenter, Qt::MoveAction, &mime,
                                            Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(firstButton, &settingsSourceEnter);
        QVERIFY(!settingsSourceEnter.isAccepted());
        QDragMoveEvent settingsSourceMove(firstButtonCenter, Qt::MoveAction, &mime,
                                          Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(firstButton, &settingsSourceMove);
        QVERIFY(!settingsSourceMove.isAccepted());
        QDropEvent settingsSourceDrop(QPointF(firstButtonCenter), Qt::MoveAction,
                                      &mime, Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(firstButton, &settingsSourceDrop);
        QVERIFY(!settingsSourceDrop.isAccepted());

        QScrollArea *scrollArea = panel.findChild<QScrollArea *>();
        QVERIFY(scrollArea);
        QWidget *viewport = scrollArea->viewport();
        const QPoint viewportCenter = viewport->rect().center();
        QDragEnterEvent settingsViewportEnter(viewportCenter, Qt::MoveAction, &mime,
                                              Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(viewport, &settingsViewportEnter);
        QVERIFY(!settingsViewportEnter.isAccepted());
        QDragMoveEvent settingsViewportMove(viewportCenter, Qt::MoveAction, &mime,
                                            Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(viewport, &settingsViewportMove);
        QVERIFY(!settingsViewportMove.isAccepted());
        QDropEvent settingsViewportDrop(QPointF(viewportCenter), Qt::MoveAction,
                                        &mime, Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(viewport, &settingsViewportDrop);
        QVERIFY(!settingsViewportDrop.isAccepted());

        QCoreApplication::processEvents();
        QCOMPARE(movedSpy.count(), 0);
        QCOMPARE(tabs.widget(0), settingsPage);

        mime.setData(QStringLiteral("application/x-qaketerm-tab-index"), QByteArrayLiteral("2"));
        const QPoint settingsButtonCenter = settingsButton->rect().center();
        QDragEnterEvent settingsTargetEnter(settingsButtonCenter, Qt::MoveAction, &mime,
                                            Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(settingsButton, &settingsTargetEnter);
        QVERIFY(settingsTargetEnter.isAccepted());
        QDragMoveEvent settingsTargetMove(settingsButtonCenter, Qt::MoveAction, &mime,
                                          Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(settingsButton, &settingsTargetMove);
        QVERIFY(settingsTargetMove.isAccepted());
        QDropEvent settingsTargetDrop(QPointF(settingsButtonCenter), Qt::MoveAction,
                                      &mime, Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(settingsButton, &settingsTargetDrop);
        QVERIFY(settingsTargetDrop.isAccepted());
        QTRY_COMPARE(movedSpy.count(), 1);
        QCOMPARE(tabs.widget(0), settingsPage);
        QCOMPARE(tabs.widget(1), secondPage);
        QCOMPARE(tabs.widget(2), firstPage);
    }

    void buttonsUseTheActiveQtStyle()
    {
        ToolButtonTrackingStyle style;
        TerminalTabWidget tabs;
        tabs.addTab(new QWidget, QStringLiteral("Themed terminal"));
        TerminalButtonPanel panel;
        panel.setStyle(&style);
        panel.setTabWidget(&tabs);
        panel.setCloseButtonMode(TerminalTabWidget::CloseButtonMode::Always);
        panel.resize(260, 180);
        panel.show();
        QCoreApplication::processEvents();
        QToolButton *button = panelButton(panel, 0);
        QVERIFY(button);
        QImage image(panel.size(), QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        panel.render(&image);
        QVERIFY(style.toolButtonDraws > 0);
    }
};

QTEST_MAIN(TerminalButtonPanelTests)

#include "tst_terminal_button_panel.moc"
