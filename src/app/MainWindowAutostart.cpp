#include "MainWindow.h"

#include "../config/AutostartManager.h"

#include <QCoreApplication>
#include <QStatusBar>

void MainWindow::setAutostartEnabled(bool enabled)
{
    if (enabled == autostartEnabled_) {
        return;
    }

    QString error;
    if (!AutostartManager::setEnabled(enabled,
                                     QCoreApplication::applicationFilePath(),
                                     {}, &error)) {
        if (settingsPage_) {
            settingsPage_->setAutostartEnabled(autostartEnabled_);
        }
        statusBar()->showMessage(tr("Cannot update user autostart entry: %1").arg(error), 10000);
        return;
    }

    autostartEnabled_ = enabled;
    if (settingsPage_) {
        settingsPage_->setAutostartEnabled(autostartEnabled_);
    }
    statusBar()->showMessage(enabled ? tr("QakeTerm will start at login.")
                                     : tr("QakeTerm autostart disabled."), 4000);
}
