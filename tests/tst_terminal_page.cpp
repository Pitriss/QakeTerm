#include "TerminalPage.h"

#include <QFrame>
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
