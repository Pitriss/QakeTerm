#include "MainWindow.h"
#include "../session/SessionProviderRegistry.h"
#include "../session/SessionProvider.h"
#include "../session/SessionRunningImportProvider.h"
#include "../session/SshDisplayHostname.h"
#include "../config/RemoteTerminalTitle.h"

#include "../config/AutostartManager.h"
#include "ProfileDialog.h"
#include "TerminalPage.h"
#include "../session/SessionPage.h"
#include "TabTitleSettingsWidget.h"
#include "ShortcutSettingsDialog.h"
#include "../terminal/TerminalWidgetFactory.h"
#include "../platform/QuakeWorkArea.h"
#include "../platform/QuakeX11Animation.h"

#include <QAction>
#include <QActionGroup>
#include <QByteArray>
#include <QApplication>
#include <QDir>
#include <QEvent>
#include <QFont>
#include <QFontDialog>
#include <QFormLayout>
#include <QInputDialog>
#include <QIcon>
#include <QContextMenuEvent>
#include <QDialog>
#include <QDialogButtonBox>
#include <QCursor>
#include <QEasingCurve>
#include <QGuiApplication>
#include <QPropertyAnimation>
#include <QScreen>
#include <QShowEvent>
#include <QHideEvent>
#include <QFile>
#include <QFileInfo>
#include <QMenu>
#include <QMouseEvent>
#include <QColor>
#include <QPainter>
#include <QPalette>
#include <QPen>
#include <QPixmap>
#include <QLineEdit>
#include <QLabel>
#include <QSpinBox>
#include <QSplitter>
#include <QStringList>
#include <QTabBar>
#include <QKeySequence>
#include <QComboBox>
#include <QMenuBar>
#include <QMessageBox>
#include <QSettings>
#include <QStatusBar>
#include <QStyle>
#include <QSignalBlocker>
#include <QSysInfo>
#include <QTabWidget>
#include <qtermwidget.h>
#include <QToolBar>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>

namespace {

QString processNameForPid(int pid)
{
    if (pid <= 0) {
        return {};
    }
    QFile file(QStringLiteral("/proc/%1/comm").arg(pid));
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return {};
    }
    return QString::fromLocal8Bit(file.readAll()).trimmed();
}

QString workingDirectoryForPid(int pid)
{
    if (pid <= 0) {
        return {};
    }
    return QFileInfo(QStringLiteral("/proc/%1/cwd").arg(pid)).symLinkTarget();
}

void applyTerminalPadding(QTermWidget *terminal, int padding)
{
    if (terminal->getMargin() == padding) {
        return;
    }
    terminal->setMargin(padding);
    // QTermWidget 2.1 only stores the base margin in setMargin(). Reapplying
    // the existing terminal font invokes TerminalDisplay::fontChange(),
    // which recalculates the display geometry without changing the font.
    terminal->setTerminalFont(terminal->getTerminalFont());
}

QColor toolbarGlyphColor(const QPalette &palette)
{
    const QColor background = palette.color(QPalette::Button);
    QColor foreground = palette.color(QPalette::ButtonText);
    if (qAbs(foreground.lightness() - background.lightness()) < 100) {
        foreground = background.lightness() < 128 ? QColor(Qt::white) : QColor(Qt::black);
    }
    return foreground;
}

QIcon settingsGearIcon(const QPalette &palette)
{
    constexpr int extent = 32;
    const QColor foreground = toolbarGlyphColor(palette);
    const QColor background = palette.color(QPalette::Button);
    QPixmap pixmap(extent, extent);
    pixmap.fill(Qt::transparent);

    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(foreground);
    for (int tooth = 0; tooth < 8; ++tooth) {
        painter.save();
        painter.translate(extent / 2.0, extent / 2.0);
        painter.rotate(tooth * 45.0);
        painter.drawRoundedRect(QRectF(-3.0, -14.0, 6.0, 8.0), 1.0, 1.0);
        painter.restore();
    }
    painter.drawEllipse(QRectF(7.0, 7.0, 18.0, 18.0));
    painter.setBrush(background);
    painter.drawEllipse(QRectF(12.0, 12.0, 8.0, 8.0));
    return QIcon(pixmap);
}

QIcon plusIcon(const QPalette &palette)
{
    constexpr int extent = 32;
    QPixmap pixmap(extent, extent);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(toolbarGlyphColor(palette), 3.2, Qt::SolidLine,
                        Qt::RoundCap, Qt::RoundJoin));
    painter.drawLine(QPointF(16.0, 7.0), QPointF(16.0, 25.0));
    painter.drawLine(QPointF(7.0, 16.0), QPointF(25.0, 16.0));
    return QIcon(pixmap);
}

} // namespace

MainWindow::MainWindow(QWidget *parent, QDBusConnection portalBus)
    : QMainWindow(parent)
{
    setWindowTitle(tr("QakeTerm"));
    resize(1100, 720);
    statusBar()->setSizeGripEnabled(false);
    statusBar()->setContentsMargins(2, 0, 2, 0);
    statusBar()->setMaximumHeight(statusBar()->fontMetrics().height() + 2);
    normalWindowFlags_ = windowFlags();
    normalWindowGeometry_ = geometry();

    QSettings shortcutSettings(ProfileStore::uiSettingsFilePath(), QSettings::IniFormat);
    shortcutSequences_ = ShortcutSettings::load(shortcutSettings);

    splitter_ = new QSplitter(Qt::Horizontal, this);
    splitter_->setChildrenCollapsible(false);
    sideButtonPanel_ = new TerminalButtonPanel(splitter_);
    sideButtonPanel_->setMinimumWidth(80);
    sideButtonPanel_->setMaximumWidth(800);
    tabs_ = new TerminalTabWidget(splitter_);
    tabs_->setDocumentMode(true);
    tabs_->setMovable(true);
    splitter_->addWidget(sideButtonPanel_);
    splitter_->addWidget(tabs_);
    splitter_->setStretchFactor(0, 0);
    splitter_->setStretchFactor(1, 1);
    sideButtonPanel_->hide();
    setCentralWidget(splitter_);
    sideButtonPanel_->setTabWidget(tabs_);
    connect(tabs_, &QTabWidget::tabCloseRequested, this, &MainWindow::closeTerminal);
    connect(sideButtonPanel_, &TerminalButtonPanel::closeTabRequested,
            this, &MainWindow::closeTerminal);
    connect(sideButtonPanel_, &TerminalButtonPanel::renameTabRequested,
            this, &MainWindow::renameTab);
    connect(sideButtonPanel_, &TerminalButtonPanel::contextMenuRequested,
            this, &MainWindow::showTabContextMenu);
    connect(splitter_, &QSplitter::splitterMoved, this, [this](int, int) {
        if (!sideButtonPanel_->isVisible()) {
            return;
        }
        const int panelIndex = splitter_->indexOf(sideButtonPanel_);
        const QList<int> sizes = splitter_->sizes();
        if (panelIndex >= 0 && panelIndex < sizes.size()) {
            saveSidePanelWidth(sizes.at(panelIndex));
        }
    });
    tabs_->nativeTabBar()->installEventFilter(this);

    auto *toolbar = addToolBar(tr("Terminal"));
    toolbar->setObjectName(QStringLiteral("terminalToolbar"));
    profileSelector_ = new QComboBox(toolbar);
    profileSelector_->setMinimumContentsLength(14);
    profileSelector_->setToolTip(tr("Profile used for the next terminal"));
    toolbar->addWidget(profileSelector_);

    newTabAction_ = new QAction(tr("New tab"), this);
    newTabAction_->setObjectName(QStringLiteral("newTabAction"));
    newTabAction_->setShortcutContext(Qt::WindowShortcut);
    addAction(newTabAction_);
    toolbar->addAction(newTabAction_);
    connect(newTabAction_, &QAction::triggered, this, &MainWindow::openNewTerminal);

    QMenu *fileMenu = menuBar()->addMenu(tr("File"));
    QMenu *viewMenu = menuBar()->addMenu(tr("View"));
    resourceOverlayAction_ = viewMenu->addAction(tr("Terminal resource overlay"));
    resourceOverlayAction_->setObjectName(QStringLiteral("toggleResourceOverlayAction"));
    resourceOverlayAction_->setCheckable(true);
    resourceOverlayAction_->setShortcutContext(Qt::WindowShortcut);
    addAction(resourceOverlayAction_);
    connect(resourceOverlayAction_, &QAction::triggered,
            this, &MainWindow::toggleResourceOverlay);
    fileMenu->addAction(newTabAction_);
    closeCurrentTabAction_ = fileMenu->addAction(tr("Close current tab"));
    closeCurrentTabAction_->setObjectName(QStringLiteral("closeCurrentTabAction"));
    closeCurrentTabAction_->setShortcutContext(Qt::WindowShortcut);
    addAction(closeCurrentTabAction_);
    connect(closeCurrentTabAction_, &QAction::triggered, this, [this] {
        closeTerminal(tabs_->currentIndex());
    });
    fileMenu->addSeparator();
    quitAction_ = fileMenu->addAction(tr("Quit"));
    quitAction_->setObjectName(QStringLiteral("quitApplicationAction"));
    quitAction_->setShortcutContext(Qt::WindowShortcut);
    addAction(quitAction_);
    connect(quitAction_, &QAction::triggered, this, &MainWindow::requestQuit);

    manageProfilesAction_ = new QAction(tr("Manage profiles..."), this);
    manageProfilesAction_->setObjectName(QStringLiteral("manageProfilesAction"));
    manageProfilesAction_->setShortcutContext(Qt::WindowShortcut);
    addAction(manageProfilesAction_);
    connect(manageProfilesAction_, &QAction::triggered, this, &MainWindow::manageProfiles);

    editTabTitleSettingsAction_ = new QAction(tr("Tab title settings..."), this);
    editTabTitleSettingsAction_->setObjectName(QStringLiteral("editTabTitleSettingsAction"));
    editTabTitleSettingsAction_->setShortcutContext(Qt::WindowShortcut);
    addAction(editTabTitleSettingsAction_);
    connect(editTabTitleSettingsAction_, &QAction::triggered,
            this, &MainWindow::editTabTitleSettings);

    editTerminalPaddingAction_ = new QAction(tr("Terminal padding..."), this);
    editTerminalPaddingAction_->setObjectName(QStringLiteral("editTerminalPaddingAction"));
    editTerminalPaddingAction_->setShortcutContext(Qt::WindowShortcut);
    addAction(editTerminalPaddingAction_);
    connect(editTerminalPaddingAction_, &QAction::triggered,
            this, &MainWindow::editTerminalPadding);

    editKeyboardShortcutsAction_ = new QAction(tr("Keyboard shortcuts..."), this);
    editKeyboardShortcutsAction_->setObjectName(QStringLiteral("editKeyboardShortcutsAction"));
    editKeyboardShortcutsAction_->setShortcutContext(Qt::WindowShortcut);
    addAction(editKeyboardShortcutsAction_);
    connect(editKeyboardShortcutsAction_, &QAction::triggered,
            this, &MainWindow::editKeyboardShortcuts);

    confirmMultilinePasteAction_ = new QAction(tr("Confirm multiline paste"), this);
    confirmMultilinePasteAction_->setObjectName(
        QStringLiteral("toggleMultilinePasteConfirmationAction"));
    confirmMultilinePasteAction_->setCheckable(true);
    confirmMultilinePasteAction_->setShortcutContext(Qt::WindowShortcut);
    addAction(confirmMultilinePasteAction_);
    connect(confirmMultilinePasteAction_, &QAction::toggled,
            this, &MainWindow::setConfirmMultilinePasteEnabled);
    multilinePasteConfirmationFilter_ = new MultilinePasteConfirmationFilter(
        [this] { setConfirmMultilinePasteEnabled(false); }, this);
    qApp->installEventFilter(multilinePasteConfirmationFilter_);

    settingsToolBar_ = addToolBar(tr("Settings"));
    addToolBar(Qt::BottomToolBarArea, settingsToolBar_);
    settingsToolBar_->setObjectName(QStringLiteral("settingsToolBar"));
    settingsToolBar_->setMovable(false);
    settingsToolBar_->setFloatable(false);
    settingsToolBar_->setToolButtonStyle(Qt::ToolButtonIconOnly);
    QAction *quakeNewTabAction = settingsToolBar_->addAction(
        plusIcon(palette()), tr("New tab"));
    quakeNewTabAction->setObjectName(QStringLiteral("quakeNewTabAction"));
    quakeNewTabAction->setToolTip(tr("Create a new terminal tab"));
    connect(quakeNewTabAction, &QAction::triggered,
            this, &MainWindow::openNewTerminal);
    QAction *openSettingsAction = settingsToolBar_->addAction(
        settingsGearIcon(palette()), tr("Settings"));
    openSettingsAction->setObjectName(QStringLiteral("openSettingsTabAction"));
    openSettingsAction->setToolTip(tr("Open application settings"));
    connect(openSettingsAction, &QAction::triggered,
            this, &MainWindow::openSettingsTab);

    setupSessionProviders(fileMenu);

    renameCurrentTabAction_ = new QAction(tr("Rename current tab…"), this);
    renameCurrentTabAction_->setObjectName(QStringLiteral("renameCurrentTabAction"));
    renameCurrentTabAction_->setShortcutContext(Qt::WindowShortcut);
    addAction(renameCurrentTabAction_);
    connect(renameCurrentTabAction_, &QAction::triggered,
            this, &MainWindow::renameCurrentTab);

    toggleQuakeModeAction_ = new QAction(tr("Toggle Quake mode"), this);
    toggleQuakeModeAction_->setObjectName(QStringLiteral("toggleQuakeModeAction"));
    toggleQuakeModeAction_->setShortcutContext(Qt::WindowShortcut);
    addAction(toggleQuakeModeAction_);
    connect(toggleQuakeModeAction_, &QAction::triggered,
            this, &MainWindow::toggleQuakeMode);
    viewMenu->addAction(toggleQuakeModeAction_);

    quakeIncreaseHeightAction_ = new QAction(tr("Increase Quake height"), this);
    quakeIncreaseHeightAction_->setObjectName(QStringLiteral("quakeIncreaseHeightAction"));
    quakeIncreaseHeightAction_->setShortcutContext(Qt::WindowShortcut);
    addAction(quakeIncreaseHeightAction_);
    connect(quakeIncreaseHeightAction_, &QAction::triggered,
            this, &MainWindow::increaseQuakeHeight);

    quakeDecreaseHeightAction_ = new QAction(tr("Decrease Quake height"), this);
    quakeDecreaseHeightAction_->setObjectName(QStringLiteral("quakeDecreaseHeightAction"));
    quakeDecreaseHeightAction_->setShortcutContext(Qt::WindowShortcut);
    addAction(quakeDecreaseHeightAction_);
    connect(quakeDecreaseHeightAction_, &QAction::triggered,
            this, &MainWindow::decreaseQuakeHeight);

    quakeIncreaseWidthAction_ = new QAction(tr("Increase Quake width"), this);
    quakeIncreaseWidthAction_->setObjectName(QStringLiteral("quakeIncreaseWidthAction"));
    quakeIncreaseWidthAction_->setShortcutContext(Qt::WindowShortcut);
    addAction(quakeIncreaseWidthAction_);
    connect(quakeIncreaseWidthAction_, &QAction::triggered,
            this, &MainWindow::increaseQuakeWidth);

    quakeDecreaseWidthAction_ = new QAction(tr("Decrease Quake width"), this);
    quakeDecreaseWidthAction_->setObjectName(QStringLiteral("quakeDecreaseWidthAction"));
    quakeDecreaseWidthAction_->setShortcutContext(Qt::WindowShortcut);
    addAction(quakeDecreaseWidthAction_);
    connect(quakeDecreaseWidthAction_, &QAction::triggered,
            this, &MainWindow::decreaseQuakeWidth);

    quakeResetGeometryAction_ = new QAction(tr("Reset Quake geometry"), this);
    quakeResetGeometryAction_->setObjectName(QStringLiteral("quakeResetGeometryAction"));
    quakeResetGeometryAction_->setShortcutContext(Qt::WindowShortcut);
    addAction(quakeResetGeometryAction_);
    connect(quakeResetGeometryAction_, &QAction::triggered,
            this, &MainWindow::resetQuakeGeometry);

    globalShortcutManager_ = new GlobalShortcutManager(portalBus, this);
    connect(globalShortcutManager_, &GlobalShortcutManager::activated,
            this, [this](const QString &activationToken) {
        if (isWaylandSession() && !activationToken.isEmpty()) {
            qputenv("XDG_ACTIVATION_TOKEN", activationToken.toUtf8());
        }
        toggleQuakeMode();
        // X11 shortcuts are received on a separate X connection. Qt may not
        // know their user-input timestamp and the WM can reject activation.
        if (quakeTargetVisible_ && isVisible() && !QApplication::activeModalWidget())
            requestQuakeX11Activation(this, globalShortcutManager_->x11ActivationTimestamp());
        if (isWaylandSession() && !activationToken.isEmpty()) {
            qunsetenv("XDG_ACTIVATION_TOKEN");
        }
    });
    connect(globalShortcutManager_, &GlobalShortcutManager::registrationChanged,
            this, [this](bool registered) {
        updateQuakeLocalShortcuts();
        if (registered) {
            statusBar()->showMessage(tr("Global Quake mode shortcut is active."), 4000);
            if (quakeStartupHidePending_ && quakeSettings_.enabled)
                quakeStartupHidePending_ = false;
        }
        syncTrayRecovery();
    });
    connect(globalShortcutManager_, &GlobalShortcutManager::sessionClosed,
            this, [this] {
        if (startupInitialized_ && quakeSettings_.enabled && !isVisible() && !canHideQuakeWindow())
            showQuakeWindow(false);
    });
    connect(globalShortcutManager_, &GlobalShortcutManager::errorOccurred,
            this, [this](const QString &message) {
        quakeStartupHidePending_ = false;
        if (startupInitialized_ && quakeSettings_.enabled && !isVisible() && !canHideQuakeWindow())
            showQuakeWindow(false);
        updateQuakeLocalShortcuts();
        statusBar()->showMessage(globalShortcutManager_->isRegistered()
            ? tr("Some global shortcuts are unavailable: %1").arg(message)
            : tr("Global shortcut unavailable: %1. Use the tray icon if available; "
                 "otherwise QakeTerm stays visible.").arg(message), 12000);
        syncTrayRecovery();
    });

    quakeFocusLossTimer_ = new QTimer(this);
    quakeFocusLossTimer_->setSingleShot(true);
    quakeFocusLossTimer_->setInterval(150);
    connect(quakeFocusLossTimer_, &QTimer::timeout,
            this, &MainWindow::checkQuakeFocusLoss);
    connect(qApp, &QGuiApplication::focusWindowChanged, this,
            [this] { scheduleQuakeFocusLossCheck(); });
    connect(qApp, &QGuiApplication::applicationStateChanged, this,
            [this] { scheduleQuakeFocusLossCheck(); });

    applyShortcutSettings();

    QString profileError;
    profiles_ = profileStore_.load(&profileError);
    if (!profileError.isEmpty()) {
        statusBar()->showMessage(profileError, 10000);
    }
    populateProfileSelector();
    restoreUiSettings();
    restoreSession();
    connect(tabs_, &QTabWidget::currentChanged, this, [this] {
        syncResourceMonitoring();
    });
    syncResourceMonitoring();
    // Defer selection/order writes until the tab widget has completed its
    // internal stack update (including the Settings-page pinning logic).
    connect(tabs_, &QTabWidget::currentChanged, this, [this] {
        QTimer::singleShot(0, this, &MainWindow::saveSession);
    });
    connect(tabs_->nativeTabBar(), &QTabBar::tabMoved, this, [this] {
        QTimer::singleShot(0, this, &MainWindow::saveSession);
    });

    titleRefreshTimer_ = new QTimer(this);
    titleRefreshTimer_->setInterval(750);
    connect(titleRefreshTimer_, &QTimer::timeout,
            this, &MainWindow::refreshTerminalTitles);
    titleRefreshTimer_->start();
}

void MainWindow::changeEvent(QEvent *event)
{
    QMainWindow::changeEvent(event);
    if (event && event->type() == QEvent::WindowStateChange) {
        syncResourceMonitoring();
    }
    if (event && event->type() == QEvent::ActivationChange) {
        scheduleQuakeFocusLossCheck();
    }
    if (!event || (event->type() != QEvent::ApplicationPaletteChange
                   && event->type() != QEvent::PaletteChange
                   && event->type() != QEvent::StyleChange
                   && event->type() != QEvent::FontChange
                   && event->type() != QEvent::ApplicationFontChange)) {
        return;
    }
    statusBar()->setMaximumHeight(statusBar()->fontMetrics().height() + 2);

    const QIcon gearIcon = settingsGearIcon(palette());
    const QIcon addIcon = plusIcon(palette());
    if (QAction *action = findChild<QAction *>(QStringLiteral("openSettingsTabAction"))) {
        action->setIcon(gearIcon);
    }
    if (QAction *action = findChild<QAction *>(QStringLiteral("quakeNewTabAction"))) {
        action->setIcon(addIcon);
    }
    if (tabs_ && settingsPage_) {
        const int settingsIndex = tabs_->indexOf(settingsPage_);
        if (settingsIndex >= 0) {
            tabs_->setTabIcon(settingsIndex, gearIcon);
        }
    }
    if (!tabs_) {
        return;
    }

    sideButtonPanel_->refresh();
    for (int index = 0; index < tabs_->count(); ++index) {
        auto *page = dynamic_cast<TerminalPage *>(tabs_->widget(index));
        QTermWidget *terminal = page ? page->terminal() : nullptr;
        if (!terminal || !terminal->property("qaketermSystemTheme").toBool()) {
            continue;
        }

        QString error;
        if (!TerminalWidgetFactory::applySystemTheme(terminal, page->palette(), &error)) {
            terminal->setProperty("qaketermThemeError", error);
            statusBar()->showMessage(tr("Could not update terminal theme: %1").arg(error), 5000);
        } else {
            terminal->setProperty("qaketermThemeError", QString());
        }
    }
}

void MainWindow::startInitialWindow()
{
    startupInitialized_ = true;
    if (!quakeSettings_.enabled) {
        show();
        return;
    }
    // Never map and immediately hide the window. A working shortcut or tray
    // provides recovery without presenting a frame during initialization.
    quakeTargetVisible_ = false;
    if (canHideQuakeWindow()) {
        syncTrayRecovery();
        return;
    }
    const auto primary = shortcutSequences_.value(QStringLiteral("toggleQuakeMode"));
    const auto secondary = shortcutSequences_.value(QStringLiteral("toggleQuakeModeSecondary"));
    if ((primary.isEmpty() && secondary.isEmpty()) || primary.count() > 1 || secondary.count() > 1) {
        showQuakeWindow(false);
        return;
    }
    quakeStartupHidePending_ = true;
    // Portals can register asynchronously; don't strand the user if the
    // portal or native registration never responds.
    QTimer::singleShot(6000, this, [this] {
        if (!quakeStartupHidePending_) return;
        quakeStartupHidePending_ = false;
        if (!canHideQuakeWindow() && !isVisible()) {
            showQuakeWindow(false);
            statusBar()->showMessage(tr("Global shortcut unavailable; QakeTerm was shown for recovery."), 8000);
        }
    });
}

void MainWindow::showEvent(QShowEvent *event)
{
    QMainWindow::showEvent(event);
    configureQuakeX11Taskbar(this, quakeSettings_.enabled && !quakeSettings_.showInTaskbar);
    // Some window managers finish managing the window after Qt's show event.
    // Reassert the current setting after mapping, including delayed WM setup.
    for (const int delay : {0, 150}) {
        QTimer::singleShot(delay, this, [this] {
            if (isVisible() && !isMinimized())
                configureQuakeX11Taskbar(this, quakeSettings_.enabled && !quakeSettings_.showInTaskbar);
        });
    }
    syncTrayRecovery();
    QTimer::singleShot(0, this, [this] { syncResourceMonitoring(); });
    QTimer::singleShot(0, this, &MainWindow::applySidePanelWidth);
    QTimer::singleShot(0, this, &MainWindow::scheduleQuakeFocusLossCheck);

}

void MainWindow::hideEvent(QHideEvent *event)
{
    // A spontaneous hide (minimizing) can leave QWidget::isVisible() true.
    // Force suspension on the hide event, not just on a visibility query.
    syncResourceMonitoring(true);
    QMainWindow::hideEvent(event);
    syncTrayRecovery();
}

void MainWindow::toggleResourceOverlay()
{
    auto *page = qobject_cast<TerminalPage *>(tabs_->currentWidget());
    if (page) {
        page->setResourceOverlayPosition(resourceOverlayPosition_);
        page->setResourceOverlayEnabled(!page->resourceOverlayEnabled());
    }
    syncResourceMonitoring();
}

void MainWindow::syncResourceMonitoring(bool forceInactive)
{
    if (!tabs_ || !resourceOverlayAction_) {
        return;
    }
    auto *active = qobject_cast<TerminalPage *>(tabs_->currentWidget());
    const bool visible = !forceInactive && isVisible() && !isMinimized() && !closingSession_;
    // Deactivate all other pages before activating the selected one. At most
    // one process-tree scan timer is ever running, even with many opted-in tabs.
    for (int index = 0; index < tabs_->count(); ++index) {
        auto *page = qobject_cast<TerminalPage *>(tabs_->widget(index));
        if (page && (page != active || !visible)) {
            page->setResourceMonitoringActive(false);
        }
    }
    if (active && visible) {
        active->setResourceMonitoringActive(true);
    }
    const QSignalBlocker blocker(resourceOverlayAction_);
    resourceOverlayAction_->setEnabled(active != nullptr);
    resourceOverlayAction_->setChecked(active && active->resourceOverlayEnabled());
}

void MainWindow::setResourceOverlayPosition(int position)
{
    if (position < 0 || position > 3 || position == resourceOverlayPosition_) {
        return;
    }
    QDir().mkpath(ProfileStore::defaultConfigDirectory());
    QSettings settings(ProfileStore::uiSettingsFilePath(), QSettings::IniFormat);
    settings.setValue(QStringLiteral("ui/resourceOverlayPosition"), position);
    settings.sync();
    if (settings.status() != QSettings::NoError) {
        if (settingsPage_) {
            settingsPage_->setResourceOverlayPosition(resourceOverlayPosition_);
        }
        statusBar()->showMessage(tr("Cannot save resource overlay position."), 5000);
        return;
    }
    resourceOverlayPosition_ = position;
    for (int index = 0; index < tabs_->count(); ++index) {
        if (auto *page = qobject_cast<TerminalPage *>(tabs_->widget(index))) {
            page->setResourceOverlayPosition(position);
        }
    }
}

void MainWindow::populateProfileSelector()
{
    profileSelector_->clear();
    for (const TerminalProfile &profile : profiles_) {
        profileSelector_->addItem(profile.name, profile.id);
    }
    rebuildTrayProfilesMenu();
}

TerminalProfile MainWindow::selectedProfile() const
{
    const QString selectedId = profileSelector_->currentData().toString();
    for (const TerminalProfile &profile : profiles_) {
        if (profile.id == selectedId) {
            return profile;
        }
    }
    return profiles_.isEmpty() ? TerminalProfile::defaultProfile() : profiles_.constFirst();
}

void MainWindow::prepareTerminalWidget(QTermWidget *terminal)
{
    terminal->setConfirmMultilinePaste(confirmMultilinePaste_);
    applyTerminalPadding(terminal, terminalPadding_);
}

void MainWindow::connectTerminalSession(TerminalPage *page, QTermWidget *terminal)
{
    const QPointer<TerminalPage> guardedPage(page);
    const QPointer<QTermWidget> guardedTerminal(terminal);
    connect(terminal, &QTermWidget::titleChanged, this,
            [this, guardedPage, guardedTerminal] {
        if (guardedPage && guardedTerminal
            && guardedPage->terminal() == guardedTerminal.data()) {
            updateTerminalTitle(guardedTerminal.data(), guardedPage.data());
        }
    });
    connect(terminal, &QTermWidget::finished, this,
            [this, guardedPage, guardedTerminal] {
        // A replaced session must never close or rename the new session's tab.
        if (closingSession_ || !guardedPage || !guardedTerminal
            || guardedPage->terminal() != guardedTerminal.data()) {
            return;
        }
        const int index = tabs_->indexOf(guardedPage.data());
        if (index >= 0) {
            if (guardedPage->closeLocked()) {
                finishLockedTerminal(guardedPage.data(), guardedTerminal.data());
            } else {
                closeTerminal(index);
            }
        }
    });
}

void MainWindow::closeTerminal(int index)
{
    if (index < 0 || index >= tabs_->count()) {
        return;
    }
    QWidget *page = tabs_->widget(index);
    if (page == settingsPage_) {
        settingsPage_ = nullptr;
        tabs_->removeTab(index);
        page->deleteLater();
        sideButtonPanel_->refresh();
        return;
    }
    if (page->property("qaketermCloseLocked").toBool()) {
        statusBar()->showMessage(tr("This tab is locked. Unlock it before closing."), 5000);
        return;
    }
    if (auto *session = dynamic_cast<SessionPage *>(page)) {
        const QPointer<SessionPage> guard(session);
        if (!session->requestClose()) {
            statusBar()->showMessage(tr("The session refused to close."), 5000);
            return;
        }
        if (!guard || (index = tabs_->indexOf(guard.data())) < 0) {
            return;
        }
        page = guard.data();
        if (guard->content()) {
            disconnect(guard->content(), nullptr, this, nullptr);
        }
    }
    manualTabTitles_.remove(page);
    fallbackTabTitles_.remove(page);
    terminalProfiles_.remove(page);
    sessionTabs_.remove(page);
    tabs_->removeTab(index);
    page->deleteLater();
    sideButtonPanel_->refresh();
    saveSession();
}

void MainWindow::manageProfiles()
{
    openSettingsTab();
    settingsPage_->showSection(SettingsPage::Section::Profiles);
}

void MainWindow::saveProfiles(const QList<TerminalProfile> &updatedProfiles)
{
    const QString previousId = profileSelector_->currentData().toString();
    QString error;
    if (!profileStore_.save(updatedProfiles, &error)) {
        QMessageBox::warning(this, tr("Cannot save profiles"), error);
        return;
    }

    profiles_ = updatedProfiles;
    populateProfileSelector();
    const int previousIndex = profileSelector_->findData(previousId);
    if (previousIndex >= 0) {
        profileSelector_->setCurrentIndex(previousIndex);
    }
    if (settingsPage_) {
        settingsPage_->markProfilesSaved(profiles_);
    }
    statusBar()->showMessage(tr("Terminal profiles saved."), 3000);
}

void MainWindow::openSettingsTab()
{
    if (settingsPage_ && tabs_->indexOf(settingsPage_) >= 0) {
        tabs_->setCurrentWidget(settingsPage_);
        return;
    }

    const int closeMode = static_cast<int>(tabs_->closeButtonMode());
    QStringList monitorNames;
    for (QScreen *screen : QGuiApplication::screens()) {
        monitorNames.append(screen->name());
    }
    settingsPage_ = new SettingsPage(static_cast<int>(tabs_->tabPosition()),
                                     sideHorizontalButtons_, closeMode,
                                     confirmMultilinePaste_, terminalPadding_, tabs_,
                                     quakeSettings_, monitorNames, profiles_,
                                     shortcutSequences_, globalTabTitleSettings_);
    settingsPage_->setTabSizing(titleCharacterLimit_, minimumTabWidth_);
    settingsPage_->setSidePanelWidth(sidePanelWidth_);
    settingsPage_->setSessionPersistenceEnabled(sessionPersistenceEnabled_);
    settingsPage_->setResourceOverlayPosition(resourceOverlayPosition_);
    settingsPage_->setAutostartEnabled(autostartEnabled_);
    settingsPage_->setTraySettings(trayEnabled_, closeToTray_);
    settingsPage_->setProperty("qaketermSpecialPage", true);

    const QIcon settingsIcon = settingsGearIcon(palette());
    const int index = tabs_->insertTab(0, settingsPage_, settingsIcon, tr("Settings"));
    tabs_->setTabToolTip(index, tr("QakeTerm application settings"));
    tabs_->nativeTabBar()->setTabData(index, QStringLiteral("qaketerm.settings"));

    connect(settingsPage_, &SettingsPage::profilesApplyRequested,
            this, &MainWindow::saveProfiles);
    connect(settingsPage_, &SettingsPage::shortcutsApplyRequested,
            this, &MainWindow::saveShortcuts);
    connect(settingsPage_, &SettingsPage::tabTitleSettingsChanged,
            this, &MainWindow::saveTabTitleSettings);
    connect(settingsPage_, &SettingsPage::terminalPaddingChanged, this, [this](int padding) {
        setTerminalPadding(padding);
        QSettings settings(ProfileStore::uiSettingsFilePath(), QSettings::IniFormat);
        settings.setValue(QStringLiteral("ui/terminalPadding"), terminalPadding_);
        settings.sync();
    });
    connect(settingsPage_, &SettingsPage::tabPositionChanged,
            this, &MainWindow::setTabPosition);
    connect(settingsPage_, &SettingsPage::sideTabLayoutChanged,
            this, &MainWindow::setSideTabLayout);
    connect(settingsPage_, &SettingsPage::tabSizingChanged, this, &MainWindow::setTabSizing);
    connect(settingsPage_, &SettingsPage::sidePanelWidthChanged,
            this, &MainWindow::setSidePanelWidth);
    connect(settingsPage_, &SettingsPage::tabCloseButtonModeChanged,
            this, &MainWindow::setTabCloseButtonMode);
    connect(settingsPage_, &SettingsPage::confirmMultilinePasteChanged,
            this, &MainWindow::setConfirmMultilinePasteEnabled);
    connect(settingsPage_, &SettingsPage::sessionPersistenceChanged,
            this, &MainWindow::setSessionPersistenceEnabled);
    connect(settingsPage_, &SettingsPage::resourceOverlayPositionChanged,
            this, &MainWindow::setResourceOverlayPosition);
    connect(settingsPage_, &SettingsPage::traySettingsChanged,
            this, &MainWindow::setTraySettings);
    connect(settingsPage_, &SettingsPage::autostartChanged,
            this, &MainWindow::setAutostartEnabled);
    connect(settingsPage_, &SettingsPage::quakeModeSettingsChanged,
            this, &MainWindow::setQuakeModeSettings);

    sideButtonPanel_->refresh();
    tabs_->setCurrentIndex(index);
}

void MainWindow::setTabPosition(int position)
{
    const auto tabPosition = static_cast<QTabWidget::TabPosition>(position);
    if (tabPosition != QTabWidget::West && tabPosition != QTabWidget::South
        && tabPosition != QTabWidget::East) {
        return;
    }
    tabs_->setTabPosition(tabPosition);
    saveTabPosition(tabPosition);
    applyTabPresentation();
}

void MainWindow::setSideTabLayout(bool horizontal)
{
    sideHorizontalButtons_ = horizontal;
    saveSideTabLayout(sideHorizontalButtons_);
    applyTabPresentation();
}

void MainWindow::setTabCloseButtonMode(int modeValue)
{
    if (modeValue < static_cast<int>(TerminalTabWidget::CloseButtonMode::Hidden)
        || modeValue > static_cast<int>(TerminalTabWidget::CloseButtonMode::Always)) {
        return;
    }
    const auto mode = static_cast<TerminalTabWidget::CloseButtonMode>(modeValue);
    tabs_->setCloseButtonMode(mode);
    sideButtonPanel_->setCloseButtonMode(mode);
    QSettings settings(ProfileStore::uiSettingsFilePath(), QSettings::IniFormat);
    settings.setValue(QStringLiteral("ui/tabCloseButtonMode"), modeValue);
    settings.sync();
}

void MainWindow::editTabTitleSettings()
{
    openSettingsTab();
    settingsPage_->showSection(SettingsPage::Section::Appearance);
}

void MainWindow::saveTabTitleSettings(const TabTitleSettings &updated)
{
    QString error;
    if (!ProfileStore::saveGlobalTabTitleSettings(updated, {}, &error)) {
        if (settingsPage_) {
            settingsPage_->setTabTitleSettings(globalTabTitleSettings_);
        }
        QMessageBox::warning(this, tr("Tab title settings"), error);
        return;
    }
    globalTabTitleSettings_ = updated;
    refreshTerminalTitles();
}

void MainWindow::setTerminalPadding(int padding)
{
    terminalPadding_ = qBound(0, padding, 30);
    if (settingsPage_) {
        settingsPage_->setTerminalPadding(terminalPadding_);
    }
    for (int index = 0; index < tabs_->count(); ++index) {
        auto *page = dynamic_cast<TerminalPage *>(tabs_->widget(index));
        if (page && page->terminal()) {
            applyTerminalPadding(page->terminal(), terminalPadding_);
        }
    }
}

void MainWindow::editTerminalPadding()
{
    openSettingsTab();
    settingsPage_->showSection(SettingsPage::Section::Appearance);
}

void MainWindow::restoreUiSettings()
{
    QString titleSettingsError;
    globalTabTitleSettings_ = ProfileStore::loadGlobalTabTitleSettings({}, &titleSettingsError);
    if (!titleSettingsError.isEmpty()) {
        statusBar()->showMessage(titleSettingsError, 10000);
    }
    QSettings settings(ProfileStore::uiSettingsFilePath(), QSettings::IniFormat);
    const int stored = settings.value(QStringLiteral("ui/tabPosition"),
                                      static_cast<int>(QTabWidget::West)).toInt();
    auto position = static_cast<QTabWidget::TabPosition>(stored);
    if (position != QTabWidget::West && position != QTabWidget::South
        && position != QTabWidget::East) {
        position = QTabWidget::West;
    }
    tabs_->setTabPosition(position);
    sideHorizontalButtons_ = settings.value(
        QStringLiteral("ui/sideTabTextHorizontal"),
        settings.value(QStringLiteral("ui/leftTabTextHorizontal"), false)).toBool();
    bool widthOk = false;
    const int storedWidth = settings.value(QStringLiteral("ui/sidePanelWidth"),
        settings.value(QStringLiteral("ui/leftPanelWidth"), 210)).toInt(&widthOk);
    titleCharacterLimit_ = qBound(0, settings.value(QStringLiteral("ui/tabTitleCharacterLimit"), 0).toInt(), 256);
    minimumTabWidth_ = qBound(80, settings.value(QStringLiteral("ui/minimumSideTabWidth"), 80).toInt(), 600);
    sideButtonPanel_->setMinimumWidth(minimumTabWidth_);
    tabs_->setTitleCharacterLimit(titleCharacterLimit_);
    sideButtonPanel_->setTitleCharacterLimit(titleCharacterLimit_);
    sidePanelWidth_ = qBound(minimumTabWidth_, widthOk ? storedWidth : 210, 800);

    using CloseMode = TerminalTabWidget::CloseButtonMode;
    bool modeOk = false;
    const int storedMode = settings.value(QStringLiteral("ui/tabCloseButtonMode"),
        static_cast<int>(CloseMode::OnHover)).toInt(&modeOk);
    const auto mode = modeOk && storedMode >= static_cast<int>(CloseMode::Hidden)
        && storedMode <= static_cast<int>(CloseMode::Always)
        ? static_cast<CloseMode>(storedMode) : CloseMode::OnHover;
    tabs_->setCloseButtonMode(mode);
    sideButtonPanel_->setCloseButtonMode(mode);
    bool paddingOk = false;
    const int storedPadding = settings.value(QStringLiteral("ui/terminalPadding"), 6)
        .toInt(&paddingOk);
    setTerminalPadding(paddingOk ? storedPadding : 6);
    confirmMultilinePaste_ = settings.value(QStringLiteral("ui/confirmMultilinePaste"), true)
                                 .toBool();
    sessionPersistenceEnabled_ = settings.value(
        QStringLiteral("ui/sessionPersistenceEnabled"), true).toBool();
    bool resourcePositionOk = false;
    const int resourcePosition = settings.value(QStringLiteral("ui/resourceOverlayPosition"), 0)
        .toInt(&resourcePositionOk);
    resourceOverlayPosition_ = resourcePositionOk && resourcePosition >= 0 && resourcePosition <= 3
        ? resourcePosition : 0;
    trayEnabled_ = settings.value(QStringLiteral("ui/trayEnabled"), false).toBool();
    closeToTray_ = settings.value(QStringLiteral("ui/closeToTray"), false).toBool();
    autostartEnabled_ = AutostartManager::isEnabled();
    quakeSettings_ = QuakeModeSettings::load(settings);
    {
        const QSignalBlocker blocker(confirmMultilinePasteAction_);
        confirmMultilinePasteAction_->setChecked(confirmMultilinePaste_);
    }
    applyTabPresentation();
    applyQuakeWindowMode();
    updateGlobalShortcutRegistration();
    updateTrayIcon();
}

void MainWindow::setConfirmMultilinePasteEnabled(bool enabled)
{
    confirmMultilinePaste_ = enabled;
    if (settingsPage_) {
        settingsPage_->setConfirmMultilinePasteEnabled(enabled);
    }
    QDir().mkpath(ProfileStore::defaultConfigDirectory());
    QSettings settings(ProfileStore::uiSettingsFilePath(), QSettings::IniFormat);
    settings.setValue(QStringLiteral("ui/confirmMultilinePaste"), enabled);
    settings.sync();

    if (confirmMultilinePasteAction_->isChecked() != enabled) {
        const QSignalBlocker blocker(confirmMultilinePasteAction_);
        confirmMultilinePasteAction_->setChecked(enabled);
    }

    for (int index = 0; index < tabs_->count(); ++index) {
        auto *page = dynamic_cast<TerminalPage *>(tabs_->widget(index));
        if (QTermWidget *terminal = page ? page->terminal() : nullptr) {
            terminal->setConfirmMultilinePaste(enabled);
        }
    }
}

void MainWindow::saveTabPosition(QTabWidget::TabPosition position)
{
    QDir().mkpath(ProfileStore::defaultConfigDirectory());
    QSettings settings(ProfileStore::uiSettingsFilePath(), QSettings::IniFormat);
    settings.setValue(QStringLiteral("ui/tabPosition"), static_cast<int>(position));
    settings.sync();
}

void MainWindow::saveSideTabLayout(bool horizontal)
{
    QDir().mkpath(ProfileStore::defaultConfigDirectory());
    QSettings settings(ProfileStore::uiSettingsFilePath(), QSettings::IniFormat);
    settings.setValue(QStringLiteral("ui/sideTabTextHorizontal"), horizontal);
    settings.sync();
}

void MainWindow::applyTabPresentation()
{
    const auto position = tabs_->tabPosition();
    const bool sideTabs = position == QTabWidget::West || position == QTabWidget::East;
    const bool useButtonPanel = sideTabs && sideHorizontalButtons_;
    if (useButtonPanel) {
        // Reuse the same panel on either side. The splitter order determines
        // whether it appears before or after the tab widget.
        if (position == QTabWidget::East) {
            splitter_->insertWidget(0, tabs_);
        } else {
            splitter_->insertWidget(0, sideButtonPanel_);
        }

        const int panelIndex = splitter_->indexOf(sideButtonPanel_);
        const int tabsIndex = splitter_->indexOf(tabs_);
        if (panelIndex >= 0) {
            splitter_->setStretchFactor(panelIndex, 0);
            splitter_->setCollapsible(panelIndex, false);
        }
        if (tabsIndex >= 0) {
            splitter_->setStretchFactor(tabsIndex, 1);
        }

        tabs_->nativeTabBar()->hide();
        sideButtonPanel_->show();
        sideButtonPanel_->setCloseButtonMode(tabs_->closeButtonMode());
        sideButtonPanel_->refresh();
        applySidePanelWidth();
        QTimer::singleShot(0, this, &MainWindow::applySidePanelWidth);
    } else {
        sideButtonPanel_->hide();
        tabs_->nativeTabBar()->show();
    }
}

void MainWindow::saveSidePanelWidth(int width)
{
    sidePanelWidth_ = qBound(minimumTabWidth_, width, 800);
    QDir().mkpath(ProfileStore::defaultConfigDirectory());
    QSettings settings(ProfileStore::uiSettingsFilePath(), QSettings::IniFormat);
    settings.setValue(QStringLiteral("ui/sidePanelWidth"), sidePanelWidth_);
    settings.sync();
    if (settings.status() != QSettings::NoError) {
        statusBar()->showMessage(tr("Could not save side panel width."), 10000);
    }
    if (settingsPage_) {
        settingsPage_->setSidePanelWidth(sidePanelWidth_);
    }
}

void MainWindow::setTabSizing(int titleLimit, int minimumWidth)
{
    titleCharacterLimit_ = qBound(0, titleLimit, 256);
    minimumTabWidth_ = qBound(80, minimumWidth, 600);
    tabs_->setTitleCharacterLimit(titleCharacterLimit_);
    sideButtonPanel_->setTitleCharacterLimit(titleCharacterLimit_);
    sideButtonPanel_->setMinimumWidth(minimumTabWidth_);
    splitter_->setCollapsible(splitter_->indexOf(sideButtonPanel_), false);
    QSettings settings(ProfileStore::uiSettingsFilePath(), QSettings::IniFormat);
    settings.setValue(QStringLiteral("ui/tabTitleCharacterLimit"), titleCharacterLimit_);
    settings.setValue(QStringLiteral("ui/minimumSideTabWidth"), minimumTabWidth_);
    settings.sync();
    if (settingsPage_) settingsPage_->setTabSizing(titleCharacterLimit_, minimumTabWidth_);
    saveSidePanelWidth(qMax(sidePanelWidth_, minimumTabWidth_));
    applySidePanelWidth();
}

void MainWindow::setSidePanelWidth(int width)
{
    saveSidePanelWidth(width);
    applySidePanelWidth();
}

void MainWindow::applySidePanelWidth()
{
    // isVisible() is false when Quake mode hides the entire main window.
    // isHidden() instead identifies the inactive side-panel presentation.
    if (sideButtonPanel_->isHidden()) {
        return;
    }
    const int panelIndex = splitter_->indexOf(sideButtonPanel_);
    const int tabsIndex = splitter_->indexOf(tabs_);
    if (panelIndex < 0 || tabsIndex < 0 || splitter_->count() != 2) {
        return;
    }
    const int available = splitter_->contentsRect().width() - splitter_->handleWidth();
    if (available <= 0) {
        return;
    }
    QList<int> sizes = splitter_->sizes();
    if (sizes.size() != splitter_->count()) {
        return;
    }
    sizes[panelIndex] = qMin(sidePanelWidth_, qMax(1, available - 1));
    sizes[tabsIndex] = qMax(1, available - sizes[panelIndex]);
    // Applying a saved width must not overwrite it with a temporary size
    // constrained by the current window or screen geometry.
    const QSignalBlocker blocker(splitter_);
    splitter_->setSizes(sizes);
}

void MainWindow::showTerminalContextMenu(TerminalPage *page, const QPoint &globalPosition)
{
    if (!page || tabs_->indexOf(page) < 0 || !page->terminal()) {
        return;
    }
    const QPointer<TerminalPage> guardedPage(page);
    const QPointer<QTermWidget> terminal(page->terminal());
    QMenu menu(this);
    QMenu *profileMenu = menu.addMenu(tr("Profile"));
    QActionGroup profileActions(&menu);
    profileActions.setExclusive(true);
    const QString currentProfileId = terminalProfiles_.value(page).id;
    for (const TerminalProfile &profile : profiles_) {
        QAction *action = profileMenu->addAction(profile.name);
        action->setCheckable(true);
        action->setData(profile.id);
        profileActions.addAction(action);
        action->setChecked(profile.id == currentProfileId);
    }
    QMenu *fullProfileMenu = menu.addMenu(tr("Full profile"));
    fullProfileMenu->setObjectName(QStringLiteral("terminalFullProfileMenu"));
    fullProfileMenu->setEnabled(!page->closeLocked());
    fullProfileMenu->setToolTipsVisible(true);
    for (const TerminalProfile &profile : profiles_) {
        QAction *action = fullProfileMenu->addAction(profile.name);
        action->setData(profile.id);
        action->setToolTip(tr("Restart this terminal using all settings of this profile."));
    }
    QAction *lockAction = menu.addAction(tr("Lock tab"));
    lockAction->setCheckable(true);
    lockAction->setChecked(page->closeLocked());
    QAction *fontAction = menu.addAction(tr("Change font..."));
    QAction *scrollbackAction = menu.addAction(tr("Scrollback settings..."));
    menu.addSeparator();
    QAction *copyAction = menu.addAction(tr("Copy"));
    copyAction->setEnabled(!terminal->selectedText().isEmpty());
    QAction *pasteAction = menu.addAction(tr("Paste"));
    QAction *sshCurrentAction = nullptr;
    QAction *sshNewAction = nullptr;
    QAction *sshImportAction = nullptr;
    if (hasSshProvider()) {
        menu.addSeparator();
        sshCurrentAction = menu.addAction(tr("Saved SSH in this terminal..."));
        sshNewAction = menu.addAction(tr("Saved SSH in new tab..."));
    }
    if (hasSshImportProvider())
        sshImportAction = menu.addAction(tr("Import running SSH connection..."));

    QAction *selected = menu.exec(globalPosition);
    // A shell may exit or a tab may be removed while a popup is open.
    if (!selected || !guardedPage || !terminal || tabs_->indexOf(guardedPage.data()) < 0
        || guardedPage->terminal() != terminal.data()) {
        return;
    }
    if (selected == lockAction) {
        setSessionTabLocked(guardedPage.data(), lockAction->isChecked());
    } else if (profileActions.actions().contains(selected)) {
        applyProfileToTab(tabs_->indexOf(guardedPage.data()), selected->data().toString());
    } else if (fullProfileMenu->actions().contains(selected)) {
        applyFullProfileToTab(guardedPage.data(), selected->data().toString());
    } else if (selected == fontAction) {
        editTerminalFont(guardedPage.data());
    } else if (selected == scrollbackAction) {
        editTerminalScrollback(guardedPage.data());
    } else if (selected == copyAction) {
        terminal->copyClipboard();
    } else if (selected == pasteAction) {
        terminal->pasteClipboard();
    } else if (selected == sshCurrentAction) {
        openSavedSsh(guardedPage.data());
    } else if (selected == sshNewAction) {
        openSavedSsh();
    } else if (selected == sshImportAction) {
        importRunningSsh(guardedPage.data());
    }
}

void MainWindow::applyFullProfileToTab(TerminalPage *page, const QString &profileId)
{
    if (!page || tabs_->indexOf(page) < 0 || !sessionTabs_.contains(page)) {
        return;
    }
    if (page->closeLocked() && page->terminal()) {
        statusBar()->showMessage(tr("Unlock this tab before restarting its terminal."), 5000);
        return;
    }
    const auto it = std::find_if(profiles_.cbegin(), profiles_.cend(),
        [&profileId](const TerminalProfile &profile) { return profile.id == profileId; });
    if (it == profiles_.cend()) {
        return;
    }
    const TerminalProfile profile = *it;
    const QPointer<TerminalPage> guardedPage(page);
    const QPointer<QTermWidget> oldTerminal(page->terminal());
    const QString directory = profile.workingDirectory.isEmpty()
        ? QDir::homePath() : profile.workingDirectory;
    if (!oldTerminal) {
        SavedTerminalTab record = sessionTabs_.value(page);
        record.launchProfileId = profile.id;
        record.profileId = profile.id;
        record.shellProgram = profile.shellProgram;
        record.cwd = QDir::current().absoluteFilePath(directory);
        record.font.clear();
        record.scrollback = -2;
        startSavedTerminal(page, record);
        return;
    }
    QMessageBox confirmation(QMessageBox::Warning, tr("Apply full profile"),
        tr("Restart this terminal with profile '%1'?\n\n"
           "The current shell and its running foreground jobs may be terminated. "
           "Current terminal contents and scrollback will be lost.\n\n"
           "A new shell will start with the profile's shell, arguments, "
           "working directory, environment, font, colours and scrollback.")
            .arg(profile.name), QMessageBox::Yes | QMessageBox::No, this);
    confirmation.setTextFormat(Qt::PlainText);
    confirmation.setInformativeText(tr("Shell: %1\nWorking directory: %2")
        .arg(profile.shellProgram, directory));
    confirmation.setDefaultButton(QMessageBox::No);
    confirmation.setEscapeButton(QMessageBox::No);
    if (confirmation.exec() != QMessageBox::Yes || !guardedPage || !oldTerminal
        || tabs_->indexOf(guardedPage.data()) < 0
        || guardedPage->terminal() != oldTerminal.data() || guardedPage->closeLocked()) {
        return;
    }

    // Start the replacement before disposing of the old session. A missing
    // executable, inaccessible directory or failed PTY launch must not kill it.
    QString error;
    QTermWidget *replacement = TerminalWidgetFactory::createStarted(profile, this, &error);
    if (!replacement) {
        QMessageBox::warning(this, tr("Cannot apply full profile"), error);
        return;
    }
    if (!guardedPage || !oldTerminal || tabs_->indexOf(guardedPage.data()) < 0
        || guardedPage->terminal() != oldTerminal.data() || guardedPage->closeLocked()) {
        delete replacement;
        return;
    }
    prepareTerminalWidget(replacement);
    disconnect(oldTerminal.data(), nullptr, this, nullptr);
    guardedPage->setTerminal(replacement);
    terminalProfiles_.insert(guardedPage.data(), profile);
    fallbackTabTitles_.insert(guardedPage.data(), profile.name);
    SavedTerminalTab &record = sessionTabs_[guardedPage.data()];
    record.launchProfileId = profile.id;
    record.profileId = profile.id;
    record.shellProgram = profile.shellProgram;
    record.cwd = QDir::current().absoluteFilePath(directory);
    record.font.clear();
    record.scrollback = -2;
    record.running = true;
    connectTerminalSession(guardedPage.data(), replacement);
    delete oldTerminal.data();
    replacement->show();
    replacement->setFocus(Qt::OtherFocusReason);
    updateTerminalTitle(replacement, guardedPage.data());
    sideButtonPanel_->refresh();
    QStringList messages{tr("Full profile '%1' applied. A new shell is running.").arg(profile.name)};
    const QString themeError = replacement->property("qaketermThemeError").toString();
    const QString backgroundError = replacement->property("qaketermBackgroundImageError").toString();
    if (!themeError.isEmpty()) {
        messages.append(themeError);
    }
    if (!backgroundError.isEmpty()) {
        messages.append(backgroundError);
    }
    statusBar()->showMessage(messages.join(QLatin1Char(' ')), 10000);
    saveSession();
}

void MainWindow::editTerminalFont(TerminalPage *page)
{
    const QPointer<TerminalPage> guardedPage(page);
    const QPointer<QTermWidget> terminal(page ? page->terminal() : nullptr);
    if (!terminal) {
        return;
    }
    bool accepted = false;
    const QFont font = QFontDialog::getFont(&accepted, terminal->getTerminalFont(), this,
                                           tr("Terminal font"));
    if (accepted && guardedPage && terminal && tabs_->indexOf(guardedPage.data()) >= 0
        && guardedPage->terminal() == terminal.data()) {
        terminal->setTerminalFont(font);
        saveSession();
    }
}

void MainWindow::editTerminalScrollback(TerminalPage *page)
{
    const QPointer<TerminalPage> guardedPage(page);
    const QPointer<QTermWidget> terminal(page ? page->terminal() : nullptr);
    if (!terminal) {
        return;
    }
    const int current = terminal->historySize();
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Terminal scrollback"));
    auto *layout = new QVBoxLayout(&dialog);
    auto *form = new QFormLayout;
    auto *mode = new QComboBox(&dialog);
    mode->addItem(tr("Unlimited"), -1);
    mode->addItem(tr("Limited"), 1);
    mode->addItem(tr("Disabled"), 0);
    mode->setCurrentIndex(mode->findData(current > 0 ? 1 : (current < 0 ? -1 : 0)));
    auto *lines = new QSpinBox(&dialog);
    lines->setRange(1, 1000000);
    lines->setSingleStep(1000);
    lines->setValue(current > 0 ? qMin(current, 1000000) : 10000);
    lines->setEnabled(current > 0);
    connect(mode, &QComboBox::currentIndexChanged, &dialog, [mode, lines] {
        lines->setEnabled(mode->currentData().toInt() == 1);
    });
    form->addRow(tr("Scrollback"), mode);
    form->addRow(tr("Maximum lines"), lines);
    layout->addLayout(form);
    auto *note = new QLabel(tr("Applies to this terminal only. Changing the history mode "
                               "or reducing its size may discard older history."), &dialog);
    note->setWordWrap(true);
    layout->addWidget(note);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted || !guardedPage || !terminal
        || tabs_->indexOf(guardedPage.data()) < 0 || guardedPage->terminal() != terminal.data()) {
        return;
    }
    const int selectedMode = mode->currentData().toInt();
    const int requested = selectedMode == 1 ? lines->value() : selectedMode;
    if (requested != terminal->historySize()) {
        terminal->setHistorySize(requested);
        saveSession();
    }
}

void MainWindow::showTabContextMenu(int index, const QPoint &globalPosition)
{
    if (index < 0 || index >= tabs_->count()) {
        return;
    }
    if (auto *session = dynamic_cast<SessionPage *>(tabs_->widget(index))) {
        showProviderTabContextMenu(session, globalPosition);
        return;
    }
    const QPointer<TerminalPage> page(qobject_cast<TerminalPage *>(tabs_->widget(index)));
    if (!page) {
        return;
    }
    QMenu menu(this);
    QMenu *profileMenu = menu.addMenu(tr("Change profile"));
    QActionGroup profileActions(&menu);
    profileActions.setExclusive(true);
    const QString currentProfileId = sessionTabs_.value(page.data()).profileId;
    for (const TerminalProfile &profile : profiles_) {
        QAction *action = profileMenu->addAction(profile.name);
        action->setCheckable(true);
        action->setData(profile.id);
        profileActions.addAction(action);
        action->setChecked(profile.id == currentProfileId);
    }
    QMenu *fullProfileMenu = menu.addMenu(tr("Full profile"));
    fullProfileMenu->setEnabled(!page->closeLocked() || !page->terminal());
    for (const TerminalProfile &profile : profiles_) {
        QAction *action = fullProfileMenu->addAction(profile.name);
        action->setData(profile.id);
    }
    QAction *startAction = page->terminal() ? nullptr : menu.addAction(tr("Start terminal"));
    QAction *lockAction = menu.addAction(tr("Lock tab"));
    lockAction->setCheckable(true);
    lockAction->setChecked(page->closeLocked());
    menu.addSeparator();
    QAction *renameAction = menu.addAction(tr("Rename terminal..."));
    QAction *automaticAction = manualTabTitles_.contains(page.data())
        ? menu.addAction(tr("Use automatic title")) : nullptr;

    QAction *selected = menu.exec(globalPosition);
    if (!selected || !page || (index = tabs_->indexOf(page.data())) < 0) {
        return;
    }
    if (selected == lockAction) {
        setSessionTabLocked(page.data(), lockAction->isChecked());
    } else if (selected == startAction) {
        startSavedTerminal(page.data(), sessionTabs_.value(page.data()));
    } else if (profileActions.actions().contains(selected)) {
        applyProfileToTab(index, selected->data().toString());
    } else if (fullProfileMenu->actions().contains(selected)) {
        applyFullProfileToTab(page.data(), selected->data().toString());
    } else if (selected == renameAction) {
        renameTab(index);
    } else if (selected == automaticAction) {
        useAutomaticTabTitle(index);
    }
}

void MainWindow::applyProfileToTab(int index, const QString &profileId)
{
    if (index < 0 || index >= tabs_->count()
        || tabs_->widget(index)->property("qaketermSpecialPage").toBool()) {
        return;
    }

    const auto profileIt = std::find_if(profiles_.cbegin(), profiles_.cend(),
        [&profileId](const TerminalProfile &profile) { return profile.id == profileId; });
    if (profileIt == profiles_.cend()) {
        statusBar()->showMessage(tr("The selected terminal profile is no longer available."), 5000);
        return;
    }

    auto *page = dynamic_cast<TerminalPage *>(tabs_->widget(index));
    QTermWidget *terminal = page ? page->terminal() : nullptr;
    if (!page || !sessionTabs_.contains(page)) {
        return;
    }

    const TerminalProfile profile = *profileIt;
    if (!terminal) {
        SavedTerminalTab &record = sessionTabs_[page];
        record.profileId = profile.id;
        record.font.clear();
        record.scrollback = -2;
        terminalProfiles_.insert(page, profile);
        fallbackTabTitles_.insert(page, profile.name);
        updateSessionTabDisplay(page);
        saveSession();
        return;
    }
    QString error;
    if (!TerminalWidgetFactory::applyRuntimeProfile(terminal, profile, page->palette(), &error)) {
        QMessageBox::warning(this, tr("Cannot change terminal profile"), error);
        return;
    }

    terminalProfiles_.insert(page, profile);
    fallbackTabTitles_.insert(page, profile.name);
    sessionTabs_[page].profileId = profile.id;
    updateTerminalTitle(terminal, page);
    saveSession();

    QStringList messages;
    messages.append(tr("Applied profile '%1' to this tab.").arg(profile.name));
    messages.append(tr("Shell, arguments, working directory and environment are unchanged; "
                       "those settings apply to newly created terminals only."));
    const QString themeError = terminal->property("qaketermThemeError").toString();
    if (!themeError.isEmpty()) {
        messages.append(tr("Theme: %1").arg(themeError));
    }
    const QString backgroundError = terminal->property("qaketermBackgroundImageError").toString();
    if (!backgroundError.isEmpty()) {
        messages.append(tr("Background: %1").arg(backgroundError));
    }
    statusBar()->showMessage(messages.join(QLatin1Char(' ')), 12000);
}

void MainWindow::editKeyboardShortcuts()
{
    openSettingsTab();
    settingsPage_->showSection(SettingsPage::Section::KeyboardShortcuts);
}

void MainWindow::saveShortcuts(const QHash<QString, QKeySequence> &updated)
{
    QDir().mkpath(ProfileStore::defaultConfigDirectory());
    QSettings settings(ProfileStore::uiSettingsFilePath(), QSettings::IniFormat);
    if (!ShortcutSettings::save(settings, updated)) {
        QMessageBox::warning(this, tr("Keyboard shortcuts"), tr("Could not save keyboard shortcuts."));
        return;
    }
    shortcutSequences_ = updated;
    applyShortcutSettings();
    if (settingsPage_) {
        settingsPage_->markShortcutsSaved(shortcutSequences_);
    }
    statusBar()->showMessage(tr("Keyboard shortcuts saved."), 3000);
}

void MainWindow::applyShortcutSettings()
{
    const auto sequence = [this](const char *id) {
        return shortcutSequences_.value(QString::fromLatin1(id));
    };

    newTabAction_->setShortcut(sequence("newTab"));
    closeCurrentTabAction_->setShortcut(sequence("closeCurrentTab"));
    tabs_->setNavigationShortcuts(sequence("nextTab"), sequence("previousTab"));
    renameCurrentTabAction_->setShortcut(sequence("renameCurrentTab"));
    resourceOverlayAction_->setShortcut(sequence("toggleResourceOverlay"));
    manageProfilesAction_->setShortcut(sequence("manageProfiles"));
    confirmMultilinePasteAction_->setShortcut(sequence("toggleMultilinePasteConfirmation"));
    editTabTitleSettingsAction_->setShortcut(sequence("editTabTitleSettings"));
    editTerminalPaddingAction_->setShortcut(sequence("editTerminalPadding"));
    editKeyboardShortcutsAction_->setShortcut(sequence("editKeyboardShortcuts"));
    quitAction_->setShortcut(sequence("quitApplication"));
    quakeIncreaseHeightAction_->setShortcut(sequence("quakeIncreaseHeight"));
    quakeDecreaseHeightAction_->setShortcut(sequence("quakeDecreaseHeight"));
    quakeIncreaseWidthAction_->setShortcut(sequence("quakeIncreaseWidth"));
    quakeDecreaseWidthAction_->setShortcut(sequence("quakeDecreaseWidth"));
    quakeResetGeometryAction_->setShortcut(sequence("quakeResetGeometry"));
    updateGlobalShortcutRegistration();
}

void MainWindow::renameCurrentTab()
{
    renameTab(tabs_->currentIndex());
}

void MainWindow::renameTab(int index)
{
    if (index < 0 || index >= tabs_->count()) {
        return;
    }
    if (auto *session = dynamic_cast<SessionPage *>(tabs_->widget(index))) {
        renameProviderTab(session);
        return;
    }
    const QPointer<TerminalPage> page(qobject_cast<TerminalPage *>(tabs_->widget(index)));
    if (!page) {
        return;
    }
    bool accepted = false;
    const QString currentTitle = tabs_->tabText(index);
    const QString title = QInputDialog::getText(this, tr("Rename terminal"),
        tr("Terminal title:"), QLineEdit::Normal, currentTitle, &accepted).trimmed();
    if (!accepted || title.isEmpty() || !page || tabs_->indexOf(page.data()) < 0) {
        return;
    }
    manualTabTitles_.insert(page.data(), title);
    updateSessionTabDisplay(page.data());
    saveSession();
}

void MainWindow::useAutomaticTabTitle(int index)
{
    if (index < 0 || index >= tabs_->count()) {
        return;
    }
    auto *page = qobject_cast<TerminalPage *>(tabs_->widget(index));
    if (!page) {
        return;
    }
    manualTabTitles_.remove(page);
    updateSessionTabDisplay(page);
    saveSession();
}

void MainWindow::updateTerminalTitle(QTermWidget *terminal, QWidget *page)
{
    const int index = tabs_->indexOf(page);
    if (index < 0 || !terminal) {
        return;
    }

    const TerminalProfile profile = terminalProfiles_.value(page);
    const TabTitleSettings &settings = profile.inheritGlobalTabTitleSettings
        ? globalTabTitleSettings_ : profile.tabTitleSettings;
    const TerminalTitleData data = collectTerminalTitleData(terminal, profile);
    const QString automaticTitle = TabTitleFormatter::formatButtonText(settings, data);
    const QString title = manualTabTitles_.contains(page)
        ? manualTabTitles_.value(page)
        : (automaticTitle.isEmpty() ? profile.name : automaticTitle);
    QString toolTip = TabTitleFormatter::formatToolTip(settings, data);
    if (page->property("qaketermCloseLocked").toBool()) {
        toolTip += TerminalWidgetFactory::closeGuardAvailable(terminal)
            ? tr("\nLocked: tab closing, Ctrl+D and ordinary local Bash exit/logout")
            : tr("\nLocked: tab closing and Ctrl+D; this shell may still exit");
    }
    bool changed = false;

    if (tabs_->tabText(index) != title) {
        tabs_->setTabText(index, title);
        changed = true;
    }
    if (tabs_->tabToolTip(index) != toolTip) {
        tabs_->setTabToolTip(index, toolTip);
        changed = true;
    }
    if (changed) {
        sideButtonPanel_->refresh();
    }
}

void MainWindow::refreshTerminalTitles()
{
    if (closingSession_) {
        return;
    }
    for (int index = 0; index < tabs_->count(); ++index) {
        auto *page = qobject_cast<TerminalPage *>(tabs_->widget(index));
        if (page && page->terminal()) {
            // Some abnormal exits do not emit QTermWidget::finished().
            if (page->terminal()->getShellPID() <= 0) {
                if (page->closeLocked()) {
                    finishLockedTerminal(page, page->terminal());
                } else {
                    closeTerminal(index);
                    --index;
                }
                continue;
            }
            updateTerminalTitle(page->terminal(), page);
            sampleSessionTab(page);
        }
    }
    saveSession();
}

TerminalTitleData MainWindow::collectTerminalTitleData(
    QTermWidget *terminal, const TerminalProfile &profile) const
{
    TerminalTitleData data;
    data.profileName = profile.name;
    data.hostname = QSysInfo::machineHostName();
    data.terminalTitle = terminal->title().trimmed();

    const int shellPid = terminal->getShellPID();
    const int foregroundProcessGroup = terminal->getForegroundProcessId();
    data.shell = processNameForPid(shellPid);
    if (data.shell.isEmpty()) {
        const QString launchShell = terminal->property("qaketermLaunchShellProgram").toString();
        data.shell = QFileInfo(launchShell.isEmpty() ? profile.shellProgram : launchShell).fileName();
    }

    if (foregroundProcessGroup > 0 && foregroundProcessGroup != shellPid) {
        data.foregroundProcess = processNameForPid(foregroundProcessGroup);
    }

    const auto isSsh = [](const QString &name) {
        return name == QStringLiteral("ssh") || name == QStringLiteral("ssh1")
            || name == QStringLiteral("ssh2") || name == QStringLiteral("qts-cli")
            || name == QStringLiteral("sshpass");
    };
    // A remote shell is not part of the local /proc tree. Use the actual SSH
    // destination plus OSC title updates emitted by the remote shell/apps.
    if (providerRegistry_ && (isSsh(data.foregroundProcess) || isSsh(data.shell))) {
        for (auto *provider : providerRegistry_->providers()) {
            if (provider->id() != QStringLiteral("ssh")) continue;
            auto *importer = qobject_cast<SessionRunningImportProvider *>(dynamic_cast<QObject *>(provider));
            SessionRunningImport detected;
            if (!importer || !importer->importRunning(shellPid, foregroundProcessGroup, detected, nullptr))
                break;
            const auto localHost = data.hostname;
            const auto endpoint = SshDisplayHostname::endpoint(detected.options);
            const bool managedLaunch = !endpoint.isEmpty() && data.shell == QStringLiteral("qts-cli")
                && terminal->property(SshDisplayHostname::launchEndpointProperty).toStringList() == endpoint;
            const auto destination = detected.options.value(QStringLiteral("host"));
            const auto connectionKey = QString::number(foregroundProcessGroup) + QLatin1Char(':') + destination;
            const bool newConnection = terminal->property("qaketermObservedSshConnection").toString() != connectionKey;
            if (newConnection) {
                terminal->setProperty("qaketermObservedSshConnection", connectionKey);
                terminal->setProperty("qaketermSshTitleBaseline", data.terminalTitle);
                terminal->setProperty("qaketermSshRemotePath", QString());
                terminal->setProperty("qaketermSshRemoteHost", destination);
                QString alias;
                if (managedLaunch) {
                    alias = SshDisplayHostname::label(terminal->property(
                        SshDisplayHostname::launchHostnameProperty).toString());
                } else {
                    SavedConnections store(ProfileStore::defaultConfigDirectory() + QStringLiteral("/connections.json"));
                    QList<SavedConnection> entries;
                    if (store.load(entries))
                        alias = SshDisplayHostname::resolveSaved(entries, detected.options);
                }
                terminal->setProperty("qaketermSshDisplayHostname", alias);
            }
            data.remoteSession = true;
            data.hostname = terminal->property("qaketermSshRemoteHost").toString();
            data.shell = QStringLiteral("ssh");
            data.foregroundProcess = QStringLiteral("ssh");
            const auto reported = RemoteTerminalTitle::prompt(data.terminalTitle, destination,
                                                               data.hostname, localHost);
            if (!reported.host.isEmpty()) {
                terminal->setProperty("qaketermSshRemoteHost", reported.host);
                terminal->setProperty("qaketermSshRemotePath", reported.path);
                data.hostname = reported.host;
            } else if (!data.terminalTitle.isEmpty()
                       && data.terminalTitle != terminal->property("qaketermSshTitleBaseline").toString()) {
                // App-supplied title, not a verified remote process name.
                data.foregroundProcess = data.terminalTitle;
                data.remoteProgramTitle = true;
            }
            // The alias is presentation metadata only. Never replace the
            // original hostname, OSC title, working directory or program.
            data.displayHostname = terminal->property("qaketermSshDisplayHostname").toString();
            data.workingDirectory = terminal->property("qaketermSshRemotePath").toString();
            return data;
        }
    }
    terminal->setProperty("qaketermObservedSshConnection", QString());
    terminal->setProperty("qaketermSshDisplayHostname", QString());
    if (!data.foregroundProcess.isEmpty()) {
        data.workingDirectory = workingDirectoryForPid(foregroundProcessGroup);
    }
    if (data.workingDirectory.isEmpty()) {
        data.workingDirectory = workingDirectoryForPid(shellPid);
    }
    if (data.workingDirectory.isEmpty()) {
        data.workingDirectory = terminal->workingDirectory();
    }
    if (data.workingDirectory.isEmpty()) {
        const QString launchDirectory =
            terminal->property("qaketermLaunchWorkingDirectory").toString();
        data.workingDirectory = launchDirectory.isEmpty() ? profile.workingDirectory
                                                         : launchDirectory;
    }
    return data;
}

void MainWindow::setQuakeModeSettings(const QuakeModeSettings &settings)
{
    QString error;
    if (!settings.isValid(&error)) {
        statusBar()->showMessage(tr("Invalid Quake mode settings: %1").arg(error), 8000);
        return;
    }

    QDir().mkpath(ProfileStore::defaultConfigDirectory());
    QSettings uiSettings(ProfileStore::uiSettingsFilePath(), QSettings::IniFormat);
    if (!QuakeModeSettings::save(uiSettings, settings)) {
        statusBar()->showMessage(tr("Could not save Quake mode settings."), 8000);
        if (settingsPage_) {
            settingsPage_->setQuakeModeSettings(quakeSettings_);
        }
        return;
    }

    const bool wasEnabled = quakeSettings_.enabled;
    const bool stackingChanged = settings.alwaysOnTop != quakeSettings_.alwaysOnTop;
    const bool taskbarChanged = settings.showInTaskbar != quakeSettings_.showInTaskbar;
    const bool displaySelectionChanged = settings.monitorName != quakeSettings_.monitorName
        || settings.followMouse != quakeSettings_.followMouse;
    quakeSettings_ = settings;
    scheduleQuakeFocusLossCheck();
    if (settingsPage_) {
        settingsPage_->setQuakeModeSettings(quakeSettings_);
    }

    if (wasEnabled != quakeSettings_.enabled) {
        quakeStartupHidePending_ = false;
        applyQuakeWindowMode();
        updateGlobalShortcutRegistration();
        if (quakeSettings_.enabled) {
            showQuakeWindow(false);
            if (globalShortcutManager_ && !globalShortcutManager_->isRegistered()
                && (!shortcutSequences_.value(QStringLiteral("toggleQuakeMode")).isEmpty()
                    || !shortcutSequences_.value(QStringLiteral("toggleQuakeModeSecondary")).isEmpty())) {
                statusBar()->showMessage(tr("Quake mode enabled. Registering global shortcut…"), 5000);
            }
        }
        return;
    }

    if (quakeSettings_.enabled && stackingChanged)
        applyQuakeWindowMode();
    if (quakeSettings_.enabled && taskbarChanged)
        configureQuakeX11Taskbar(this, !quakeSettings_.showInTaskbar);
    if (quakeSettings_.enabled && isVisible()) {
        if (isWaylandSession()) {
            statusBar()->showMessage(tr("The Wayland compositor controls window placement; "
                                        "geometry changes may be ignored."), 8000);
        } else if (QScreen *screen = displaySelectionChanged
                       ? selectedQuakeScreen()
                       : (activeQuakeScreen_ ? activeQuakeScreen_.data()
                                              : selectedQuakeScreen())) {
            activeQuakeScreen_ = screen;
            const QRect target = quakeTargetGeometry(screen);
            if (quakeAnimation_) {
                quakeAnimation_->stop();
                quakeAnimation_->deleteLater();
                quakeAnimation_ = nullptr;
            }
            setGeometry(target);
            quakeTargetVisible_ = true;
        }
    }
}

void MainWindow::applyQuakeWindowMode()
{
    const bool compactQuakeUi = quakeSettings_.enabled;
    if (QToolBar *terminalToolbar = findChild<QToolBar *>(QStringLiteral("terminalToolbar"))) {
        terminalToolbar->setVisible(!compactQuakeUi);
    }
    menuBar()->setVisible(!compactQuakeUi);
    if (QAction *quakeNewTabAction = findChild<QAction *>(QStringLiteral("quakeNewTabAction"))) {
        quakeNewTabAction->setVisible(compactQuakeUi);
    }
    if (settingsToolBar_) {
        settingsToolBar_->setVisible(true);
    }

    if (quakeSettings_.enabled) {
        if (!quakeWindowFlagsApplied_) {
            if (isVisible())
                normalWindowGeometry_ = geometry();
            normalWindowFlags_ = windowFlags();
            quakeWindowFlagsApplied_ = true;
        }
        Qt::WindowFlags desired = normalWindowFlags_ | Qt::FramelessWindowHint;
        desired.setFlag(Qt::WindowStaysOnTopHint, quakeSettings_.alwaysOnTop);
        if (windowFlags() != desired) {
            const bool wasVisible = isVisible();
            const auto previousGeometry = geometry();
            setWindowFlags(desired);
            configureQuakeX11Taskbar(this, !quakeSettings_.showInTaskbar);
            configureQuakeX11Animation(this, true, 0);
            if (wasVisible) {
                setGeometry(previousGeometry);
                show();
            }
        }
        return;
    }

    if (quakeAnimation_) {
        quakeAnimation_->stop();
        quakeAnimation_->deleteLater();
        quakeAnimation_ = nullptr;
    }
    if (globalShortcutManager_) {
        globalShortcutManager_->unregisterShortcut();
    }
    if (quakeWindowFlagsApplied_) {
        const bool wasVisible = isVisible();
        configureQuakeX11Animation(this, false, 0);
        configureQuakeX11Taskbar(this, false);
        setWindowFlags(normalWindowFlags_);
        quakeWindowFlagsApplied_ = false;
        if (wasVisible) {
            show();
            if (normalWindowGeometry_.isValid()) {
                setGeometry(normalWindowGeometry_);
            }
        }
    }
    quakeTargetVisible_ = true;
}

void MainWindow::updateQuakeLocalShortcuts()
{
    QList<QKeySequence> local;
    if (quakeSettings_.enabled) {
        for (const auto &id : {QStringLiteral("toggleQuakeMode"),
                               QStringLiteral("toggleQuakeModeSecondary")}) {
            const auto sequence = shortcutSequences_.value(id);
            if (!sequence.isEmpty() && sequence.count() == 1
                && (!globalShortcutManager_ || !globalShortcutManager_->isSequenceRegistered(sequence)))
                local.append(sequence);
        }
    }
    toggleQuakeModeAction_->setShortcuts(local);
}

void MainWindow::updateGlobalShortcutRegistration()
{
    if (!globalShortcutManager_)
        return;
    const auto primary = shortcutSequences_.value(QStringLiteral("toggleQuakeMode"));
    const auto secondary = shortcutSequences_.value(QStringLiteral("toggleQuakeModeSecondary"));
    if (!quakeSettings_.enabled || (primary.isEmpty() && secondary.isEmpty())) {
        globalShortcutManager_->unregisterShortcut();
        toggleQuakeModeAction_->setShortcuts(QList<QKeySequence>{});
        if (quakeSettings_.enabled)
            statusBar()->showMessage(tr("No global Quake toggle is configured; the window will remain visible."), 8000);
        return;
    }
    if (primary.count() > 1 || secondary.count() > 1) {
        globalShortcutManager_->unregisterShortcut();
        toggleQuakeModeAction_->setShortcuts(QList<QKeySequence>{});
        statusBar()->showMessage(tr("The global Quake shortcuts must each be a single key combination."), 8000);
        return;
    }
    globalShortcutManager_->registerShortcuts(primary, secondary);
    updateQuakeLocalShortcuts();
}

QScreen *MainWindow::selectedQuakeScreen() const
{
    if (quakeSettings_.followMouse) {
        if (QScreen *underPointer = QGuiApplication::screenAt(QCursor::pos())) {
            return underPointer;
        }
    }
    if (!quakeSettings_.monitorName.isEmpty()) {
        for (QScreen *screen : QGuiApplication::screens()) {
            if (screen->name() == quakeSettings_.monitorName) {
                return screen;
            }
        }
    }
    return QGuiApplication::primaryScreen();
}

QRect MainWindow::quakeTargetGeometry(QScreen *screen) const
{
    return screen ? quakeSettings_.geometryForDisplay(quakeWorkArea(screen)) : geometry();
}

bool MainWindow::isWaylandSession() const
{
    return QGuiApplication::platformName().contains(QStringLiteral("wayland"),
                                                     Qt::CaseInsensitive);
}

void MainWindow::showQuakeWindow(bool animate)
{
    if (!quakeSettings_.enabled) {
        return;
    }
    quakeStartupHidePending_ = false;
    if (!isVisible() || !quakeTargetVisible_) {
        quakeFocusWasOwned_ = false;
        quakeFocusLossTimer_->stop();
    }
    QScreen *screen = selectedQuakeScreen();
    if (!screen) {
        show();
        raise();
        activateWindow();
        quakeTargetVisible_ = true;
        QTimer::singleShot(0, this, &MainWindow::scheduleQuakeFocusLossCheck);
        return;
    }
    const QRect target = quakeTargetGeometry(screen);
    activeQuakeScreen_ = screen;
    if (isWaylandSession()) {
        show();
        raise();
        activateWindow();
        quakeTargetVisible_ = true;
        QTimer::singleShot(0, this, &MainWindow::scheduleQuakeFocusLossCheck);
        statusBar()->showMessage(tr("The Wayland compositor controls placement; "
                                    "Quake mode is shown without a slide animation."), 8000);
        return;
    }

    if (quakeAnimation_) {
        quakeAnimation_->stop();
        quakeAnimation_->deleteLater();
        quakeAnimation_ = nullptr;
    }
    const int duration = animate ? quakeSettings_.animationDurationMs : 0;
    const bool nativeSlide = configureQuakeX11Animation(this, true, duration);
    if (nativeSlide || duration <= 0) {
        // KWin animates the complete window image. Keep the actual top-level
        // geometry fixed on the selected screen, never move it off-screen.
        setGeometry(target);
        show();
        raise();
        activateWindow();
        quakeTargetVisible_ = true;
        QTimer::singleShot(0, this, &MainWindow::scheduleQuakeFocusLossCheck);
        return;
    }
    if (!isVisible()) {
        QRect start = target;
        start.moveTop(target.top() - target.height() - 2);
        setGeometry(start);
        show();
    }
    raise();
    activateWindow();
    quakeTargetVisible_ = true;
    QTimer::singleShot(0, this, &MainWindow::scheduleQuakeFocusLossCheck);
    if (animate && quakeSettings_.animationDurationMs > 0) {
        animateQuakeGeometry(target, false);
    } else {
        setGeometry(target);
    }
}

void MainWindow::hideQuakeWindow(bool animate)
{
    if (!quakeSettings_.enabled) {
        return;
    }
    if (!canHideQuakeWindow()) {
        statusBar()->showMessage(tr("QakeTerm cannot hide safely: neither the global shortcut "
                                    "nor a system tray icon is available."), 8000);
        return;
    }
    quakeStartupHidePending_ = false;
    quakeFocusLossTimer_->stop();
    quakeFocusWasOwned_ = false;
    if (!isVisible()) {
        quakeTargetVisible_ = false;
        return;
    }
    QScreen *screen = activeQuakeScreen_ ? activeQuakeScreen_.data() : selectedQuakeScreen();
    if (isWaylandSession() || !screen) {
        hide();
        quakeTargetVisible_ = false;
        return;
    }

    const int duration = animate ? quakeSettings_.animationDurationMs : 0;
    if (configureQuakeX11Animation(this, true, duration)) {
        if (quakeAnimation_) {
            quakeAnimation_->stop();
            quakeAnimation_->deleteLater();
            quakeAnimation_ = nullptr;
        }
        // The compositor clips and translates the image vertically; no second
        // application animation, resize, or negative window position is needed.
        quakeTargetVisible_ = false;
        hide();
        return;
    }
    QRect target = geometry();
    target.moveTop(quakeTargetGeometry(screen).top() - target.height() - 2);
    quakeTargetVisible_ = false;
    if (animate && quakeSettings_.animationDurationMs > 0) {
        animateQuakeGeometry(target, true);
    } else {
        hide();
    }
}

void MainWindow::scheduleQuakeFocusLossCheck()
{
    if (!quakeFocusLossTimer_) {
        return; // ActivationChange can arrive during window construction.
    }
    if (!quakeSettings_.enabled || !quakeSettings_.hideOnFocusLoss || !isVisible()
        || trayMenuOpen_ || trayProfilesMenuOpen_) {
        quakeFocusWasOwned_ = false;
        quakeFocusLossTimer_->stop();
        return;
    }
    if (isActiveWindow() && QGuiApplication::focusWindow()) {
        quakeFocusWasOwned_ = true;
        quakeFocusLossTimer_->stop();
        return;
    }
    if (quakeTargetVisible_ && quakeFocusWasOwned_) {
        // Defer through transient focus changes caused by popups and dialogs.
        quakeFocusLossTimer_->start();
    }
}

void MainWindow::checkQuakeFocusLoss()
{
    if (!quakeSettings_.enabled || !quakeSettings_.hideOnFocusLoss
        || !isVisible() || !quakeTargetVisible_ || !quakeFocusWasOwned_
        || trayMenuOpen_ || trayProfilesMenuOpen_) {
        return;
    }
    if (isActiveWindow() || QGuiApplication::focusWindow()
        || QApplication::activeWindow() || QApplication::activePopupWidget()
        || QApplication::activeModalWidget()) {
        return; // Menus, font picker, confirmations and other app windows.
    }
    if (!canHideQuakeWindow()) {
        return; // Never hide the window without a reliable way to reopen it.
    }
    hideQuakeWindow(true);
}

void MainWindow::animateQuakeGeometry(const QRect &target, bool hideWhenFinished)
{
    if (quakeAnimation_) {
        quakeAnimation_->stop();
        quakeAnimation_->deleteLater();
    }
    // Normalize width, height and horizontal position once, before the
    // fallback slide. QPropertyAnimation changes only the vertical position.
    setGeometry(QRect(QPoint(target.x(), geometry().y()), target.size()));
    auto *animation = new QPropertyAnimation(this, "pos", this);
    quakeAnimation_ = animation;
    animation->setDuration(quakeSettings_.animationDurationMs);
    animation->setStartValue(pos());
    const QPoint endPosition(pos().x(), target.y());
    animation->setEndValue(endPosition);
    animation->setEasingCurve(QEasingCurve::OutCubic);
    connect(animation, &QPropertyAnimation::finished, this, [this, animation, hideWhenFinished] {
        if (hideWhenFinished) {
            hide();
        }
        if (quakeAnimation_ == animation) {
            quakeAnimation_ = nullptr;
        }
        animation->deleteLater();
    });
    animation->start();
}

void MainWindow::toggleQuakeMode()
{
    // Do not hide the owner of a modal font picker or scrollback dialog.
    if (QApplication::activeModalWidget()) {
        return;
    }
    if (!quakeSettings_.enabled) {
        statusBar()->showMessage(tr("Enable Quake mode in Settings first."), 5000);
        return;
    }
    const bool shown = quakeTargetVisible_ && isVisible();
    if (quakeSettings_.shouldHideOnToggle(shown, isActiveWindow(), isMinimized())) {
        hideQuakeWindow(true);
    } else if (shown) {
        // Keep the existing geometry and session contents. Raising an
        // already-mapped window must not run the slide animation again.
        showWindowFromTray(false);
    } else {
        showQuakeWindow(true);
    }
}

void MainWindow::adjustQuakeGeometry(int widthDelta, int heightDelta)
{
    if (!quakeSettings_.enabled) {
        return;
    }
    QScreen *screen = isVisible() && activeQuakeScreen_
        ? activeQuakeScreen_.data() : selectedQuakeScreen();
    if (!screen) {
        return;
    }
    const QRect quakeArea = quakeWorkArea(screen);
    const QRect available = quakeArea;
    const QSize display = (available.isEmpty() ? screen->geometry() : available).size();
    if (display.isEmpty()) {
        return;
    }
    const auto adjust = [](int value, QuakeModeSettings::DimensionUnit unit,
                           int direction, int stepPixels, int displaySize,
                           int minimumPixels, int minimumPercent) {
        int pixels = unit == QuakeModeSettings::DimensionUnit::Percent
            ? qRound(displaySize * value / 100.0) : value;
        pixels = qBound(qMin(minimumPixels, displaySize),
                        pixels + direction * stepPixels, displaySize);
        if (unit == QuakeModeSettings::DimensionUnit::Percent) {
            return qBound(minimumPercent, qRound(pixels * 100.0 / displaySize), 100);
        }
        return pixels;
    };
    if (widthDelta != 0) {
        const int stepPixels = quakeSettings_.geometryStepPixelsForDisplay(display.width());
        quakeSettings_.width = adjust(quakeSettings_.width, quakeSettings_.widthUnit,
                                      widthDelta, stepPixels, display.width(), 320, 20);
    }
    if (heightDelta != 0) {
        const int stepPixels = quakeSettings_.geometryStepPixelsForDisplay(display.height());
        quakeSettings_.height = adjust(quakeSettings_.height, quakeSettings_.heightUnit,
                                       heightDelta, stepPixels, display.height(), 120, 10);
    }
    setQuakeModeSettings(quakeSettings_);
}

void MainWindow::increaseQuakeHeight()
{
    adjustQuakeGeometry(0, 1);
}

void MainWindow::decreaseQuakeHeight()
{
    adjustQuakeGeometry(0, -1);
}

void MainWindow::increaseQuakeWidth()
{
    adjustQuakeGeometry(1, 0);
}

void MainWindow::decreaseQuakeWidth()
{
    adjustQuakeGeometry(-1, 0);
}

void MainWindow::resetQuakeGeometry()
{
    if (!quakeSettings_.enabled) {
        return;
    }
    quakeSettings_.width = 100;
    quakeSettings_.widthUnit = QuakeModeSettings::DimensionUnit::Percent;
    quakeSettings_.height = 50;
    quakeSettings_.heightUnit = QuakeModeSettings::DimensionUnit::Percent;
    quakeSettings_.alignment = QuakeModeSettings::HorizontalAlignment::Center;
    setQuakeModeSettings(quakeSettings_);
}

bool MainWindow::eventFilter(QObject *watched, QEvent *event)
{
    if (tabs_ && watched == tabs_->nativeTabBar()) {
        auto *bar = tabs_->nativeTabBar();
        if (event->type() == QEvent::ContextMenu) {
            const auto *context = static_cast<QContextMenuEvent *>(event);
            const int index = bar->tabAt(context->pos());
            if (index >= 0) {
                showTabContextMenu(index, context->globalPos());
                return true;
            }
        } else if (event->type() == QEvent::MouseButtonDblClick) {
            const auto *mouse = static_cast<QMouseEvent *>(event);
            if (mouse->button() == Qt::LeftButton) {
                const int index = bar->tabAt(mouse->position().toPoint());
                if (index >= 0) {
                    renameTab(index);
                    return true;
                }
            }
        }
    }
    return QMainWindow::eventFilter(watched, event);
}
