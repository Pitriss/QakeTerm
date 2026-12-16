#include "MainWindow.h"

#include <QAction>
#include <QApplication>
#include <QCoreApplication>
#include <QDir>
#include <QIcon>
#include <QMenu>
#include <QSettings>
#include <QStatusBar>
#include <QStyle>
#include <QSystemTrayIcon>
#include <QTimer>

bool MainWindow::trayAvailable() const
{
    return trayIcon_ && trayIcon_->isVisible() && QSystemTrayIcon::isSystemTrayAvailable();
}

bool MainWindow::hasGlobalQuakeToggle() const
{
    return quakeSettings_.enabled && globalShortcutManager_
        && globalShortcutManager_->isRegistered();
}

bool MainWindow::canHideQuakeWindow() const
{
    return hasGlobalQuakeToggle() || trayAvailable();
}

bool MainWindow::windowShownForTray() const
{
    return isVisible() && !isMinimized()
        && (!quakeSettings_.enabled || quakeTargetVisible_);
}

void MainWindow::showWindowFromTray(bool animate)
{
    if (closingSession_) {
        return;
    }
    quakeStartupHidePending_ = false;
    if (isMinimized()) {
        setWindowState(windowState() & ~Qt::WindowMinimized);
    }
    if (quakeSettings_.enabled && (!isVisible() || !quakeTargetVisible_)) {
        showQuakeWindow(animate);
    } else {
        show();
        raise();
        activateWindow();
    }
    syncTrayRecovery();
}

bool MainWindow::hideWindowFromTray(bool animate)
{
    if (closingSession_ || QApplication::activeModalWidget() || !trayAvailable()) {
        return false;
    }
    quakeStartupHidePending_ = false;
    if (quakeSettings_.enabled) {
        hideQuakeWindow(animate);
    } else {
        hide();
    }
    syncTrayRecovery();
    return true;
}

void MainWindow::toggleTrayWindow()
{
    if (closingSession_ || QApplication::activeModalWidget()) {
        return;
    }
    if (windowShownForTray()) {
        hideWindowFromTray(true);
    } else {
        showWindowFromTray(true);
    }
}

void MainWindow::requestQuit()
{
    if (closingSession_ || QApplication::activeModalWidget()) {
        return;
    }
    // Explicit Quit must not become close-to-tray, or bypass the locked-tab
    // check. A hidden window might not emit lastWindowClosed on acceptance.
    explicitQuit_ = true;
    const bool accepted = close();
    explicitQuit_ = false;
    if (accepted) {
        QCoreApplication::quit();
    }
}

void MainWindow::setTraySettings(bool enabled, bool closeToTray)
{
    if (enabled == trayEnabled_ && closeToTray == closeToTray_) {
        return;
    }
    QDir().mkpath(ProfileStore::defaultConfigDirectory());
    QSettings settings(ProfileStore::uiSettingsFilePath(), QSettings::IniFormat);
    settings.setValue(QStringLiteral("ui/trayEnabled"), enabled);
    settings.setValue(QStringLiteral("ui/closeToTray"), closeToTray);
    settings.sync();
    if (settings.status() != QSettings::NoError) {
        if (settingsPage_) {
            settingsPage_->setTraySettings(trayEnabled_, closeToTray_);
        }
        statusBar()->showMessage(tr("Cannot save system tray preferences."), 8000);
        return;
    }
    trayEnabled_ = enabled;
    closeToTray_ = closeToTray;
    updateTrayIcon();
    if (settingsPage_) {
        settingsPage_->setTraySettings(trayEnabled_, closeToTray_);
    }
}

void MainWindow::updateTrayIcon()
{
    if (!trayEnabled_) {
        // If the tray was the only way back, reveal the window before removing it.
        if (trayIcon_ && !windowShownForTray() && !hasGlobalQuakeToggle()) {
            showWindowFromTray(false);
        }
        destroyTrayIcon();
        return;
    }
    if (trayIcon_) {
        return;
    }

    trayMenu_ = new QMenu(this);
    trayMenu_->setObjectName(QStringLiteral("qaketermTrayMenu"));
    // On Plasma the menu can be rendered by the tray host via D-Bus.
    // QMenu::isVisible() and QApplication::activePopupWidget() are not
    // sufficient in that case; follow the menu lifecycle signals instead.
    connect(trayMenu_, &QMenu::aboutToShow, this,
            [this] { setTrayMenuOpen(false, true); });
    connect(trayMenu_, &QMenu::aboutToHide, this,
            [this] { setTrayMenuOpen(false, false); });
    QAction *toggle = trayMenu_->addAction(tr("Show / hide QakeTerm"));
    connect(toggle, &QAction::triggered, this, &MainWindow::toggleTrayWindow);
    trayProfilesMenu_ = trayMenu_->addMenu(tr("New terminal"));
    trayProfilesMenu_->setObjectName(QStringLiteral("qaketermTrayProfilesMenu"));
    connect(trayProfilesMenu_, &QMenu::aboutToShow, this,
            [this] { setTrayMenuOpen(true, true); });
    connect(trayProfilesMenu_, &QMenu::aboutToHide, this,
            [this] { setTrayMenuOpen(true, false); });
    rebuildTrayProfilesMenu();
    QAction *settings = trayMenu_->addAction(tr("Settings"));
    connect(settings, &QAction::triggered, this, [this] {
        if (!closingSession_ && !QApplication::activeModalWidget()) {
            showWindowFromTray(true);
            openSettingsTab();
        }
    });
    trayMenu_->addSeparator();
    QAction *quit = trayMenu_->addAction(tr("Quit"));
    connect(quit, &QAction::triggered, this, &MainWindow::requestQuit);

    const QIcon icon = QIcon::fromTheme(QStringLiteral("utilities-terminal"),
                                        style()->standardIcon(QStyle::SP_ComputerIcon));
    trayIcon_ = new QSystemTrayIcon(icon, this);
    trayIcon_->setObjectName(QStringLiteral("qaketermTrayIcon"));
    trayIcon_->setToolTip(tr("QakeTerm"));
    trayIcon_->setContextMenu(trayMenu_);
    connect(trayIcon_, &QSystemTrayIcon::activated, this,
            [this](QSystemTrayIcon::ActivationReason reason) {
        if (reason == QSystemTrayIcon::Trigger) {
            toggleTrayWindow();
        }
    });
    trayIcon_->show();

    // Qt can re-register an icon when the tray host appears, but does not
    // expose a public availability-change signal. Check only while hidden
    // and relying exclusively on the tray, never during ordinary use.
    trayRecoveryTimer_ = new QTimer(this);
    trayRecoveryTimer_->setInterval(2000);
    trayRecoveryTimer_->setTimerType(Qt::CoarseTimer);
    connect(trayRecoveryTimer_, &QTimer::timeout, this, [this] {
        if (!closingSession_ && !isVisible() && !hasGlobalQuakeToggle()
            && !trayAvailable()) {
            showWindowFromTray(false);
            statusBar()->showMessage(tr("System tray is unavailable; QakeTerm was restored."), 8000);
        }
        syncTrayRecovery();
    });
    syncTrayRecovery();
    if (!trayAvailable()) {
        statusBar()->showMessage(tr("System tray is unavailable. Close-to-tray is inactive."), 8000);
    }
}

void MainWindow::rebuildTrayProfilesMenu()
{
    if (!trayProfilesMenu_) {
        return;
    }
    // Rebuild on creation and whenever saved profiles change. This also keeps
    // the menu exported to the desktop up to date without polling.
    trayProfilesMenu_->clear();
    for (const TerminalProfile &profile : profiles_) {
        QString label = profile.name;
        label.replace(QLatin1Char('&'), QStringLiteral("&&"));
        QAction *action = trayProfilesMenu_->addAction(label);
        action->setData(profile.id);
        connect(action, &QAction::triggered, this, [this, profileId = profile.id] {
            if (closingSession_ || QApplication::activeModalWidget()) {
                return;
            }
            // Resolve by stable ID, not display name or toolbar selection.
            for (const TerminalProfile &candidate : profiles_) {
                if (candidate.id == profileId) {
                    const TerminalProfile selected = candidate;
                    showWindowFromTray(true);
                    openNewTerminalForProfile(selected);
                    return;
                }
            }
        });
    }
    trayProfilesMenu_->setEnabled(!profiles_.isEmpty());
}

void MainWindow::setTrayMenuOpen(bool profilesMenu, bool open)
{
    if (profilesMenu) {
        trayProfilesMenuOpen_ = open;
    } else {
        trayMenuOpen_ = open;
        if (!open) {
            // Some tray hosts close the root before reporting submenu closure.
            trayProfilesMenuOpen_ = false;
        }
    }

    // Discard the focus loss caused by opening or dismissing the menu.
    // Closing a menu is not a request to hide the terminal. Normal auto-hide
    // is rearmed when the main window actually owns focus again.
    quakeFocusWasOwned_ = false;
    if (quakeFocusLossTimer_) {
        quakeFocusLossTimer_->stop();
    }
    if (!trayMenuOpen_ && !trayProfilesMenuOpen_ && !closingSession_) {
        scheduleQuakeFocusLossCheck();
    }
}

void MainWindow::syncTrayRecovery()
{
    if (!trayRecoveryTimer_) {
        return;
    }
    const bool needed = trayIcon_ && !closingSession_ && !isVisible()
        && !hasGlobalQuakeToggle();
    if (needed && !trayRecoveryTimer_->isActive()) {
        trayRecoveryTimer_->start();
    } else if (!needed) {
        trayRecoveryTimer_->stop();
    }
}

void MainWindow::destroyTrayIcon()
{
    delete trayRecoveryTimer_;
    trayRecoveryTimer_ = nullptr;
    if (trayIcon_) {
        trayIcon_->hide();
        trayIcon_->setContextMenu(nullptr);
        delete trayIcon_;
        trayIcon_ = nullptr;
    }
    trayProfilesMenu_ = nullptr; // Owned by trayMenu_.
    delete trayMenu_;
    trayMenu_ = nullptr;
    trayMenuOpen_ = false;
    trayProfilesMenuOpen_ = false;
}
