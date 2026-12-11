#include "MultilinePasteConfirmationFilter.h"

#include <QApplication>
#include <QCheckBox>
#include <QCoreApplication>
#include <QMessageBox>
#include <QWidget>
#include <QtTest>
#include <qtermwidget.h>

class MultilinePasteConfirmationTests final : public QObject
{
    Q_OBJECT

private slots:
    void terminalPastePromptOffersDoNotAskAgain()
    {
        QTermWidget terminal(0);
        QMessageBox messageBox(&terminal);
        messageBox.setWindowTitle(
            QCoreApplication::translate("Konsole::TerminalDisplay", "Paste multiline text"));
        messageBox.setText(QCoreApplication::translate(
            "Konsole::TerminalDisplay", "Are you sure you want to paste this text?"));
        messageBox.setDetailedText(QStringLiteral("first line\nsecond line"));
        messageBox.setStandardButtons(QMessageBox::Yes | QMessageBox::No);

        bool disabled = false;
        MultilinePasteConfirmationFilter filter([&disabled] { disabled = true; });
        qApp->installEventFilter(&filter);
        messageBox.show();

        QTRY_VERIFY(messageBox.checkBox());
        QCOMPARE(messageBox.checkBox()->text(), QStringLiteral("Do not ask again"));
        messageBox.checkBox()->setChecked(true);
        messageBox.done(QMessageBox::Yes);
        QVERIFY(disabled);
        qApp->removeEventFilter(&filter);
    }

    void decliningPasteDoesNotDisableFuturePrompts()
    {
        QTermWidget terminal(0);
        QMessageBox messageBox(&terminal);
        messageBox.setWindowTitle(
            QCoreApplication::translate("Konsole::TerminalDisplay", "Paste multiline text"));
        messageBox.setText(QCoreApplication::translate(
            "Konsole::TerminalDisplay", "Are you sure you want to paste this text?"));
        messageBox.setDetailedText(QStringLiteral("first line\nsecond line"));
        messageBox.setStandardButtons(QMessageBox::Yes | QMessageBox::No);

        bool disabled = false;
        MultilinePasteConfirmationFilter filter([&disabled] { disabled = true; });
        qApp->installEventFilter(&filter);
        messageBox.show();

        QTRY_VERIFY(messageBox.checkBox());
        messageBox.checkBox()->setChecked(true);
        messageBox.done(QMessageBox::No);
        QVERIFY(!disabled);
        qApp->removeEventFilter(&filter);
    }

    void unrelatedMessageBoxIsNotModified()
    {
        QWidget parent;
        QMessageBox messageBox(&parent);
        messageBox.setWindowTitle(
            QCoreApplication::translate("Konsole::TerminalDisplay", "Paste multiline text"));
        messageBox.setText(QCoreApplication::translate(
            "Konsole::TerminalDisplay", "Are you sure you want to paste this text?"));
        messageBox.setDetailedText(QStringLiteral("first line\nsecond line"));
        messageBox.setStandardButtons(QMessageBox::Yes | QMessageBox::No);

        MultilinePasteConfirmationFilter filter([] {});
        qApp->installEventFilter(&filter);
        messageBox.show();
        QCoreApplication::processEvents();
        QVERIFY(!messageBox.checkBox());
        messageBox.done(QMessageBox::No);
        qApp->removeEventFilter(&filter);
    }
};

QTEST_MAIN(MultilinePasteConfirmationTests)

#include "tst_multiline_paste_confirmation.moc"
