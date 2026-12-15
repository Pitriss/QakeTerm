#include "TerminalPage.h"
#include "TerminalResourceOverlay.h"

#include <QFrame>
#include <QContextMenuEvent>
#include <QCoreApplication>
#include <QSignalSpy>
#include <QKeyEvent>
#include <QPushButton>
#include <QImage>
#include <QPainter>
#include <QProxyStyle>
#include <QVBoxLayout>
#include <qtermwidget.h>
#include <QtTest>

class FrameTrackingStyle final : public QProxyStyle
{
public:
    mutable int shapedFrameDraws = 0;

    void drawControl(ControlElement element, const QStyleOption *option,
                     QPainter *painter, const QWidget *widget) const override
    {
        if (element == CE_ShapedFrame) {
            ++shapedFrameDraws;
        }
        QProxyStyle::drawControl(element, option, painter, widget);
    }
};

class TerminalPageTests final : public QObject
{
    Q_OBJECT

private slots:
    void usesTheActiveQtStyledPanel()
    {
        TerminalPage page;
        QCOMPARE(page.frameShape(), QFrame::StyledPanel);
        QVERIFY(page.styleSheet().isEmpty());
        QVERIFY(page.layout());
        QCOMPARE(page.layout()->contentsMargins(), QMargins(0, 0, 0, 0));
    }

    void ownsTheTerminalWidgetInsideTheStyledFrame()
    {
        TerminalPage page;
        auto *terminal = new QTermWidget(0);
        page.setTerminal(terminal);
        QCOMPARE(page.terminal(), terminal);
        QCOMPARE(terminal->parentWidget(), &page);
    }

    void forwardsTerminalContextMenuRequest()
    {
        TerminalPage page;
        auto *terminal = new QTermWidget(0);
        page.setTerminal(terminal);
        QCOMPARE(terminal->contextMenuPolicy(), Qt::CustomContextMenu);
        page.resize(480, 300);
        page.show();
        QCoreApplication::processEvents();
        QSignalSpy spy(&page, &TerminalPage::terminalContextMenuRequested);
        const QPoint local(12, 16);
        const QPoint global = terminal->mapToGlobal(local);
        QContextMenuEvent event(QContextMenuEvent::Mouse, local, global);
        QCoreApplication::sendEvent(terminal, &event);
        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.takeFirst().at(0).toPoint(), global);
    }

    void replacementRoutesContextMenuOnlyFromNewTerminal()
    {
        TerminalPage page;
        auto *oldTerminal = new QTermWidget(0);
        auto *newTerminal = new QTermWidget(0);
        page.setTerminal(oldTerminal);
        page.setTerminal(newTerminal);
        QCOMPARE(page.terminal(), newTerminal);
        QSignalSpy spy(&page, &TerminalPage::terminalContextMenuRequested);
        const QPoint local(12, 16);
        QContextMenuEvent oldEvent(QContextMenuEvent::Mouse, local, oldTerminal->mapToGlobal(local));
        QCoreApplication::sendEvent(oldTerminal, &oldEvent);
        QCOMPARE(spy.count(), 0);
        QContextMenuEvent newEvent(QContextMenuEvent::Mouse, local, newTerminal->mapToGlobal(local));
        QCoreApplication::sendEvent(newTerminal, &newEvent);
        QCOMPARE(spy.count(), 1);
        delete oldTerminal;
    }

    void lockedTerminalConsumesCtrlDOnlyInItsOwnSubtree()
    {
        class Receiver final : public QWidget {
        public:
            using QWidget::QWidget;
            int presses = 0;
        protected:
            void keyPressEvent(QKeyEvent *event) override { ++presses; event->accept(); }
        };
        TerminalPage page;
        auto *terminal = new QTermWidget(0);
        page.setTerminal(terminal);
        auto *child = new Receiver(terminal);
        Receiver other;
        page.setCloseLocked(true);
        QKeyEvent lockedKey(QEvent::KeyPress, Qt::Key_D, Qt::ControlModifier);
        QCoreApplication::sendEvent(child, &lockedKey);
        QCOMPARE(child->presses, 0);
        QKeyEvent copyKey(QEvent::KeyPress, Qt::Key_C, Qt::ControlModifier);
        QCoreApplication::sendEvent(child, &copyKey);
        QCOMPARE(child->presses, 1);
        QKeyEvent otherKey(QEvent::KeyPress, Qt::Key_D, Qt::ControlModifier);
        QCoreApplication::sendEvent(&other, &otherKey);
        QCOMPARE(other.presses, 1);
        page.setCloseLocked(false);
        QKeyEvent unlockedKey(QEvent::KeyPress, Qt::Key_D, Qt::ControlModifier);
        QCoreApplication::sendEvent(child, &unlockedKey);
        QCOMPARE(child->presses, 2);
    }

    void stoppedPageKeepsLockAndCanRequestExplicitRestart()
    {
        TerminalPage page;
        page.setCloseLocked(true);
        QVERIFY(page.closeLocked());
        auto *terminal = new QTermWidget(0);
        page.setTerminal(terminal);
        page.setTerminal(nullptr);
        delete terminal;
        page.showStopped(QStringLiteral("Shell exited"));
        page.show();
        auto *button = page.findChild<QPushButton *>(QStringLiteral("restartTerminalButton"));
        QVERIFY(button);
        QVERIFY(button->isVisible());
        QVERIFY(page.closeLocked());
        QVERIFY(!page.terminal());
        QSignalSpy spy(&page, &TerminalPage::restartRequested);
        QTest::mouseClick(button, Qt::LeftButton);
        QCOMPARE(spy.count(), 1);
        page.setTerminal(new QTermWidget(0));
        QVERIFY(page.closeLocked());
        QVERIFY(!button->isVisible());
        page.setCloseLocked(false);
        QVERIFY(!page.closeLocked());
    }

    void resourceOverlayIsOptInAndSuspendedWhenHidden()
    {
        TerminalPage page;
        auto *terminal = new QTermWidget(0);
        page.setTerminal(terminal);
        page.resize(640, 360);
        page.show();
        QCoreApplication::processEvents();
        const QRect original = terminal->geometry();
        page.setResourceMonitoringActive(true);
        QVERIFY(!page.resourceOverlayEnabled());
        QVERIFY(!page.findChild<QLabel *>(QStringLiteral("terminalResourceOverlay")));

        page.setResourceOverlayEnabled(true);
        auto *overlay = dynamic_cast<TerminalResourceOverlay *>(
            page.findChild<QLabel *>(QStringLiteral("terminalResourceOverlay")));
        QVERIFY(overlay);
        QVERIFY(overlay->samplingActive());
        QVERIFY(overlay->isVisible());
        QVERIFY(overlay->testAttribute(Qt::WA_TransparentForMouseEvents));
        QCOMPARE(terminal->geometry(), original);
        QVERIFY(overlay->geometry().center().x() > page.rect().center().x());
        QVERIFY(overlay->geometry().center().y() < page.rect().center().y());
        page.setResourceOverlayPosition(3);
        QVERIFY(overlay->geometry().center().x() < page.rect().center().x());
        QVERIFY(overlay->geometry().center().y() > page.rect().center().y());
        page.resize(800, 480);
        QVERIFY(page.contentsRect().contains(overlay->geometry()));

        page.setResourceMonitoringActive(false);
        QVERIFY(!overlay->samplingActive());
        QVERIFY(!overlay->isVisible());
        page.setResourceMonitoringActive(true);
        QVERIFY(overlay->samplingActive());
        page.hide();
        QVERIFY(!overlay->samplingActive());
        page.show();
        page.setResourceMonitoringActive(true);
        QVERIFY(overlay->samplingActive());
        page.setTerminal(nullptr);
        QVERIFY(!overlay->samplingActive());
        QVERIFY(!overlay->isVisible());
        delete terminal;
        page.setResourceOverlayEnabled(false);
        QVERIFY(!page.resourceOverlayEnabled());
        QVERIFY(!page.findChild<QLabel *>(QStringLiteral("terminalResourceOverlay")));
    }

    void delegatesFrameRenderingToTheActiveStyle()
    {
        FrameTrackingStyle activeStyle;
        TerminalPage page;
        page.setStyle(&activeStyle);
        page.resize(160, 100);
        page.show();
        QCoreApplication::processEvents();

        QImage image(page.size(), QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        page.render(&image);

        QVERIFY(activeStyle.shapedFrameDraws > 0);
    }
};

QTEST_MAIN(TerminalPageTests)

#include "tst_terminal_page.moc"
