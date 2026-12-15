#include "TerminalPage.h"

#include <QFrame>
#include <QContextMenuEvent>
#include <QCoreApplication>
#include <QSignalSpy>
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
