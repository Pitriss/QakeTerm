#include "MultilinePasteConfirmationFilter.h"

#include <QCheckBox>
#include <QCoreApplication>
#include <QDialog>
#include <QEvent>
#include <QMessageBox>
#include <qtermwidget.h>

#include <utility>

MultilinePasteConfirmationFilter::MultilinePasteConfirmationFilter(
    DisableCallback disableCallback, QObject *parent)
    : QObject(parent),
      disableCallback_(std::move(disableCallback))
{
}

bool MultilinePasteConfirmationFilter::eventFilter(QObject *watched, QEvent *event)
{
    if (event && event->type() == QEvent::Show) {
        auto *messageBox = qobject_cast<QMessageBox *>(watched);
        if (messageBox
            && !messageBox->property("qaketermPasteOptOutInstalled").toBool()
            && isTerminalPasteConfirmation(messageBox)) {
            messageBox->setProperty("qaketermPasteOptOutInstalled", true);
            auto *checkBox = new QCheckBox(
                QCoreApplication::translate("MultilinePasteConfirmationFilter",
                                            "Do not ask again"),
                messageBox);
            messageBox->setCheckBox(checkBox);
            connect(messageBox, &QDialog::finished, this,
                    [this, checkBox](int result) {
                if (result == QMessageBox::Yes && checkBox->isChecked()
                    && disableCallback_) {
                    disableCallback_();
                }
            });
        }
    }

    return QObject::eventFilter(watched, event);
}

bool MultilinePasteConfirmationFilter::isTerminalPasteConfirmation(
    const QMessageBox *messageBox)
{
    if (!messageBox
        || messageBox->windowTitle()
            != QCoreApplication::translate("Konsole::TerminalDisplay", "Paste multiline text")
        || messageBox->text()
            != QCoreApplication::translate("Konsole::TerminalDisplay",
                                           "Are you sure you want to paste this text?")
        || messageBox->detailedText().isEmpty()
        || !messageBox->standardButtons().testFlag(QMessageBox::Yes)
        || !messageBox->standardButtons().testFlag(QMessageBox::No)) {
        return false;
    }

    for (QWidget *parent = messageBox->parentWidget(); parent; parent = parent->parentWidget()) {
        if (qobject_cast<QTermWidget *>(parent)) {
            return true;
        }
    }
    return false;
}
