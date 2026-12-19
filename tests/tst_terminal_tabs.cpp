#include "TerminalTabWidget.h"

#include <QAction>
#include <QAbstractButton>
#include <QImage>
#include <QKeySequence>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QProxyStyle>
#include <QSignalSpy>
#include <QTabBar>
#include <QWidget>
#include <QtTest>

class FixedCloseMetricStyle final : public QProxyStyle
{
public:
    mutable int closeIndicatorDraws = 0;

    void drawPrimitive(PrimitiveElement element, const QStyleOption *option,
                       QPainter *painter, const QWidget *widget) const override
    {
        if (element == PE_IndicatorTabClose) {
            ++closeIndicatorDraws;
        }
        QProxyStyle::drawPrimitive(element, option, painter, widget);
    }

    int pixelMetric(PixelMetric metric, const QStyleOption *option,
                    const QWidget *widget) const override
    {
        if (metric == PM_TabCloseIndicatorWidth) {
            return 24;
        }
        if (metric == PM_TabCloseIndicatorHeight) {
            return 20;
        }
        return QProxyStyle::pixelMetric(metric, option, widget);
    }
};

static QAbstractButton *closeButtonForTab(QTabBar *bar, int index)
{
    const auto buttons = bar->findChildren<QAbstractButton *>();
    for (QAbstractButton *button : buttons) {
        if (button->property("qaketermCloseButton").toBool()
            && button->property("qaketermTabIndex").toInt() == index) {
            return button;
        }
    }
    return nullptr;
}

class TerminalTabWidgetTests final : public QObject
{
    Q_OBJECT

private slots:
    void ctrlTabNavigationWorksFromChildWidgets()
    {
        TerminalTabWidget tabs;
        auto *firstPage = new QWidget;
        auto *secondPage = new QWidget;
        auto *thirdPage = new QWidget;
        auto *firstInput = new QLineEdit(firstPage);
        auto *secondInput = new QLineEdit(secondPage);
        auto *thirdInput = new QLineEdit(thirdPage);
        tabs.addTab(firstPage, QStringLiteral("First"));
        tabs.addTab(secondPage, QStringLiteral("Second"));
        tabs.addTab(thirdPage, QStringLiteral("Third"));
        tabs.resize(640, 360);
        tabs.show();
        tabs.activateWindow();

        QAction *nextAction = tabs.findChild<QAction *>(QStringLiteral("nextTabAction"));
        QAction *previousAction = tabs.findChild<QAction *>(QStringLiteral("previousTabAction"));
        QVERIFY(nextAction);
        QVERIFY(previousAction);
        QCOMPARE(nextAction->shortcut(), QKeySequence(QStringLiteral("Ctrl+Tab")));
        QCOMPARE(previousAction->shortcut(), QKeySequence(QStringLiteral("Ctrl+Shift+Tab")));
        QCOMPARE(nextAction->shortcutContext(), Qt::WindowShortcut);
        QCOMPARE(previousAction->shortcutContext(), Qt::WindowShortcut);

        firstInput->setFocus();
        QTRY_VERIFY(firstInput->hasFocus());
        QTest::keyClick(firstInput, Qt::Key_Tab, Qt::ControlModifier);
        QTRY_COMPARE(tabs.currentIndex(), 1);

        secondInput->setFocus();
        QTRY_VERIFY(secondInput->hasFocus());
        QTest::keyClick(secondInput, Qt::Key_Tab, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_COMPARE(tabs.currentIndex(), 0);

        firstInput->setFocus();
        QTRY_VERIFY(firstInput->hasFocus());
        QTest::keyClick(firstInput, Qt::Key_Tab, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_COMPARE(tabs.currentIndex(), 2);

        thirdInput->setFocus();
        QTRY_VERIFY(thirdInput->hasFocus());
        QTest::keyClick(thirdInput, Qt::Key_Tab, Qt::ControlModifier);
        QTRY_COMPARE(tabs.currentIndex(), 0);
    }

    void navigationShortcutsCanBeChangedAndDisabled()
    {
        TerminalTabWidget tabs;
        auto *firstPage = new QWidget;
        auto *secondPage = new QWidget;
        auto *firstInput = new QLineEdit(firstPage);
        auto *secondInput = new QLineEdit(secondPage);
        tabs.addTab(firstPage, QStringLiteral("First"));
        tabs.addTab(secondPage, QStringLiteral("Second"));
        tabs.resize(640, 360);
        tabs.show();
        tabs.activateWindow();

        const QKeySequence next(QStringLiteral("Ctrl+Alt+N"));
        const QKeySequence previous(QStringLiteral("Ctrl+Alt+P"));
        tabs.setNavigationShortcuts(next, previous);
        QAction *nextAction = tabs.findChild<QAction *>(QStringLiteral("nextTabAction"));
        QAction *previousAction = tabs.findChild<QAction *>(QStringLiteral("previousTabAction"));
        QVERIFY(nextAction);
        QVERIFY(previousAction);
        QCOMPARE(nextAction->shortcut(), next);
        QCOMPARE(previousAction->shortcut(), previous);

        firstInput->setFocus();
        QTRY_VERIFY(firstInput->hasFocus());
        QTest::keyClick(firstInput, Qt::Key_N, Qt::ControlModifier | Qt::AltModifier);
        QTRY_COMPARE(tabs.currentIndex(), 1);
        secondInput->setFocus();
        QTRY_VERIFY(secondInput->hasFocus());
        QTest::keyClick(secondInput, Qt::Key_P, Qt::ControlModifier | Qt::AltModifier);
        QTRY_COMPARE(tabs.currentIndex(), 0);

        tabs.setNavigationShortcuts(QKeySequence(), QKeySequence());
        QCOMPARE(nextAction->shortcut(), QKeySequence());
        QCOMPARE(previousAction->shortcut(), QKeySequence());
        QTest::keyClick(&tabs, Qt::Key_Tab, Qt::ControlModifier);
        QCOMPARE(tabs.currentIndex(), 0);
    }

    void settingsPageStaysFirstAndIsSkippedByNavigation()
    {
        TerminalTabWidget tabs;
        auto *settingsPage = new QWidget;
        settingsPage->setProperty("qaketermSpecialPage", true);
        auto *firstPage = new QWidget;
        auto *secondPage = new QWidget;
        tabs.insertTab(0, settingsPage, QStringLiteral("Settings"));
        tabs.addTab(firstPage, QStringLiteral("First"));
        tabs.addTab(secondPage, QStringLiteral("Second"));

        QAction *nextAction = tabs.findChild<QAction *>(QStringLiteral("nextTabAction"));
        QAction *previousAction = tabs.findChild<QAction *>(QStringLiteral("previousTabAction"));
        QVERIFY(nextAction);
        QVERIFY(previousAction);

        tabs.setCurrentIndex(0);
        nextAction->trigger();
        QCOMPARE(tabs.currentWidget(), firstPage);
        previousAction->trigger();
        QCOMPARE(tabs.currentWidget(), secondPage);

        tabs.nativeTabBar()->moveTab(1, 0);
        QTRY_COMPARE(tabs.widget(0), settingsPage);
        QCOMPARE(tabs.widget(1), firstPage);
        QCOMPARE(tabs.widget(2), secondPage);
    }

    void middleClickEmitsClickedTabIndex()
    {
        TerminalTabWidget tabs;
        tabs.addTab(new QWidget, QStringLiteral("First"));
        tabs.addTab(new QWidget, QStringLiteral("Second"));
        tabs.resize(480, 240);
        tabs.show();

        QTabBar *bar = tabs.nativeTabBar();
        QVERIFY(bar);
        QTRY_VERIFY(bar->isVisible());

        QSignalSpy spy(&tabs, &QTabWidget::tabCloseRequested);
        QVERIFY(spy.isValid());
        const QList<QTabWidget::TabPosition> positions = {
            QTabWidget::West, QTabWidget::South, QTabWidget::East,
        };
        for (int i = 0; i < positions.size(); ++i) {
            tabs.setTabPosition(positions.at(i));
            QCoreApplication::processEvents();
            const QRect secondTab = bar->tabRect(1);
            QVERIFY(secondTab.isValid());
            QTest::mouseClick(bar, Qt::MiddleButton, Qt::NoModifier, secondTab.center());
            QCOMPARE(spy.count(), i + 1);
            QCOMPARE(spy.at(i).at(0).toInt(), 1);
        }
    }

    void lockedTabShowsLockInCloseSlotAndRejectsMiddleClick()
    {
        TerminalTabWidget tabs;
        auto *first = new QWidget;
        auto *second = new QWidget;
        tabs.addTab(first, QStringLiteral("Locked"));
        tabs.addTab(second, QStringLiteral("Open"));
        tabs.setCloseButtonMode(TerminalTabWidget::CloseButtonMode::Always);
        tabs.resize(640, 360);
        tabs.show();
        QCoreApplication::processEvents();
        QTabBar *bar = tabs.nativeTabBar();
        QAbstractButton *cross = closeButtonForTab(bar, 0);
        QVERIFY(cross);
        first->setProperty("qaketermCloseLocked", true);
        tabs.refreshCloseButtons();
        QVERIFY(cross->isVisible());
        QVERIFY(!cross->isEnabled());
        QVERIFY(cross->property("qaketermCloseLockIndicator").toBool());
        tabs.setCloseButtonMode(TerminalTabWidget::CloseButtonMode::Hidden);
        QVERIFY(cross->isVisible());
        tabs.setCloseButtonMode(TerminalTabWidget::CloseButtonMode::Always);
        QSignalSpy spy(&tabs, &QTabWidget::tabCloseRequested);
        QTest::mouseClick(bar, Qt::MiddleButton, Qt::NoModifier, bar->tabRect(0).center());
        QCOMPARE(spy.count(), 0);
        QTest::mouseClick(bar, Qt::MiddleButton, Qt::NoModifier, bar->tabRect(1).center());
        QCOMPARE(spy.count(), 1);
        bar->moveTab(0, 1);
        QCoreApplication::processEvents();
        QCOMPARE(tabs.widget(1), first);
        tabs.refreshCloseButtons();
        QVERIFY(closeButtonForTab(bar, 1)->isVisible());
        QVERIFY(closeButtonForTab(bar, 1)->property("qaketermCloseLockIndicator").toBool());
        first->setProperty("qaketermCloseLocked", false);
        tabs.refreshCloseButtons();
        QVERIFY(closeButtonForTab(bar, 1)->isVisible());
        QVERIFY(!closeButtonForTab(bar, 1)->property("qaketermCloseLockIndicator").toBool());
        QVERIFY(closeButtonForTab(bar, 1)->isEnabled());
    }

    void nativeCloseButtonModesKeepGeometryAndMiddleClickWorking()
    {
        using CloseMode = TerminalTabWidget::CloseButtonMode;
        TerminalTabWidget tabs;
        tabs.setDocumentMode(true);
        tabs.setMovable(true);
        tabs.addTab(new QWidget, QStringLiteral("Development"));
        tabs.addTab(new QWidget, QStringLiteral("SSH server"));
        tabs.addTab(new QWidget, QStringLiteral("Shell"));
        tabs.resize(1000, 620);
        tabs.show();
        QTabBar *bar = tabs.nativeTabBar();
        QTRY_VERIFY(bar->isVisible());
        QCOMPARE(tabs.closeButtonMode(), CloseMode::OnHover);
        QSignalSpy spy(&tabs, &QTabWidget::tabCloseRequested);
        QVERIFY(spy.isValid());

        const auto movePointer = [bar](const QPoint &position) {
            QMouseEvent move(QEvent::MouseMove, QPointF(position),
                QPointF(bar->mapToGlobal(position)), Qt::NoButton,
                Qt::NoButton, Qt::NoModifier);
            QCoreApplication::sendEvent(bar, &move);
            QCoreApplication::processEvents();
        };

        for (const auto position : {QTabWidget::West, QTabWidget::South, QTabWidget::East}) {
            tabs.setTabPosition(position);
            tabs.setCloseButtonMode(CloseMode::Always);
            QCoreApplication::processEvents();

            QList<QRect> tabRects;
            QList<QRect> buttonRects;
            for (int i = 0; i < tabs.count(); ++i) {
                QAbstractButton *button = closeButtonForTab(bar, i);
                QVERIFY(button);
                QVERIFY(bar->tabRect(i).contains(button->geometry()));
                tabRects.append(bar->tabRect(i));
                buttonRects.append(button->geometry());
            }

            for (const auto mode : {CloseMode::Hidden, CloseMode::OnHover, CloseMode::Always}) {
                tabs.setCloseButtonMode(mode);
                QCOMPARE(tabs.closeButtonMode(), mode);
                for (int hovered : {0, 2, 1}) {
                    tabs.setCurrentIndex((hovered + 1) % tabs.count());
                    movePointer(bar->tabRect(hovered).center());
                    for (int i = 0; i < tabs.count(); ++i) {
                        QAbstractButton *button = closeButtonForTab(bar, i);
                        QVERIFY(button);
                        const bool expected = mode == CloseMode::Always
                            || (mode == CloseMode::OnHover && i == hovered);
                        QCOMPARE(button->isVisible(), expected);
                        QCOMPARE(bar->tabRect(i), tabRects.at(i));
                        QCOMPARE(button->geometry(), buttonRects.at(i));
                    }
                }

                QEvent leave(QEvent::Leave);
                QCoreApplication::sendEvent(bar, &leave);
                QCoreApplication::processEvents();
                for (int i = 0; i < tabs.count(); ++i) {
                    QAbstractButton *button = closeButtonForTab(bar, i);
                    QVERIFY(button);
                    QCOMPARE(button->isVisible(), mode == CloseMode::Always);
                }

                spy.clear();
                QTest::mouseClick(bar, Qt::MiddleButton, Qt::NoModifier,
                                  bar->tabRect(1).center());
                QCOMPARE(spy.count(), 1);
                QCOMPARE(spy.takeFirst().at(0).toInt(), 1);

                QAbstractButton *button = closeButtonForTab(bar, 1);
                QVERIFY(button);
                if (mode == CloseMode::Hidden) {
                    QTest::mouseClick(bar, Qt::MiddleButton, Qt::NoModifier,
                                      button->geometry().center());
                } else {
                    movePointer(bar->tabRect(1).center());
                    QVERIFY(button->isVisible());
                    QTest::mouseClick(button, Qt::MiddleButton, Qt::NoModifier,
                                      button->rect().center());
                }
                QCOMPARE(spy.count(), 1);
                QCOMPARE(spy.takeFirst().at(0).toInt(), 1);
            }
        }

        tabs.setCloseButtonMode(CloseMode::Always);
        QAbstractButton *firstButton = closeButtonForTab(bar, 0);
        QVERIFY(firstButton);
        bar->moveTab(0, 2);
        QCoreApplication::processEvents();
        QCOMPARE(closeButtonForTab(bar, 2), firstButton);
        QTest::mouseClick(firstButton, Qt::LeftButton, Qt::NoModifier,
                          firstButton->rect().center());
        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.takeFirst().at(0).toInt(), 2);
        tabs.removeTab(2);
        tabs.addTab(new QWidget, QStringLiteral("New"));
        QAbstractButton *newButton = closeButtonForTab(bar, 2);
        QVERIFY(newButton);
        QVERIFY(newButton->isVisible());
    }

    void nativeTabMovementKeepsPageAssociation()
    {
        TerminalTabWidget tabs;
        QWidget *firstPage = new QWidget;
        QWidget *secondPage = new QWidget;
        QWidget *thirdPage = new QWidget;
        tabs.addTab(firstPage, QStringLiteral("First"));
        tabs.addTab(secondPage, QStringLiteral("Second"));
        tabs.addTab(thirdPage, QStringLiteral("Third"));
        tabs.setMovable(true);

        QSignalSpy movedSpy(tabs.nativeTabBar(), &QTabBar::tabMoved);
        QVERIFY(movedSpy.isValid());
        tabs.nativeTabBar()->moveTab(0, 2);

        QCOMPARE(movedSpy.count(), 1);
        QCOMPARE(tabs.tabText(0), QStringLiteral("Second"));
        QCOMPARE(tabs.tabText(1), QStringLiteral("Third"));
        QCOMPARE(tabs.tabText(2), QStringLiteral("First"));
        QCOMPARE(tabs.widget(0), secondPage);
        QCOMPARE(tabs.widget(1), thirdPage);
        QCOMPARE(tabs.widget(2), firstPage);
    }

    void veryLongTabTitlesDoNotExpandNavigation()
    {
        TerminalTabWidget tabs;
        tabs.setDocumentMode(true);
        const QString longTitle = QStringLiteral("Motorola moto g84 5G (USB-serial-with-an-absurdly-long-device-name-that-keeps-going-and-going)");
        tabs.addTab(new QWidget, longTitle);
        tabs.addTab(new QWidget, QStringLiteral("Shell"));
        tabs.resize(900, 520);
        tabs.show();
        QTabBar *bar = tabs.nativeTabBar();
        QVERIFY(bar);
        QCOMPARE(bar->elideMode(), Qt::ElideMiddle);

        tabs.setTabPosition(QTabWidget::South);
        QCoreApplication::processEvents();
        QVERIFY2(bar->tabRect(0).width() <= 320, "horizontal tab title was not capped");

        tabs.setTabPosition(QTabWidget::West);
        QCoreApplication::processEvents();
        QVERIFY2(bar->tabRect(0).height() <= 320, "vertical tab title was not capped");
        QCOMPARE(tabs.tabText(0), longTitle);
    }

    void closeButtonUsesActiveStyleMetrics()
    {
        FixedCloseMetricStyle customStyle;
        TerminalTabWidget tabs;
        tabs.nativeTabBar()->setStyle(&customStyle);
        tabs.addTab(new QWidget, QStringLiteral("Default"));
        tabs.setCloseButtonMode(TerminalTabWidget::CloseButtonMode::Always);
        tabs.resize(640, 360);
        tabs.show();
        QCoreApplication::processEvents();

        QAbstractButton *button = closeButtonForTab(tabs.nativeTabBar(), 0);
        QVERIFY(button);
        QCOMPARE(button->sizeHint(), QSize(24, 20));
        QCOMPARE(button->size(), QSize(24, 20));
        QVERIFY(tabs.nativeTabBar()->tabRect(0).contains(button->geometry()));

        QImage image(tabs.nativeTabBar()->size(), QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        tabs.nativeTabBar()->render(&image);
        QVERIFY(customStyle.closeIndicatorDraws > 0);
    }
};

QTEST_MAIN(TerminalTabWidgetTests)

#include "tst_terminal_tabs.moc"
