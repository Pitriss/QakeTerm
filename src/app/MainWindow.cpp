#include "MainWindow.h"

#include "ProfileDialog.h"
#include "TerminalPage.h"
#include "TabTitleSettingsWidget.h"
#include "ShortcutSettingsDialog.h"
#include "../terminal/TerminalWidgetFactory.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QDir>
#include <QEvent>
#include <QFont>
#include <QInputDialog>
#include <QContextMenuEvent>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFile>
#include <QFileInfo>
#include <QMenu>
#include <QMouseEvent>
#include <QLineEdit>
#include <QSplitter>
#include <QStringList>
#include <QTabBar>
#include <QKeySequence>
#include <QComboBox>
#include <QMenuBar>
#include <QMessageBox>
#include <QSettings>
#include <QStatusBar>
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

} // namespace

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    setWindowTitle(tr("QakeTerm"));
    resize(1100, 720);

    QSettings shortcutSettings(ProfileStore::uiSettingsFilePath(), QSettings::IniFormat);
    shortcutSequences_ = ShortcutSettings::load(shortcutSettings);

    splitter_ = new QSplitter(Qt::Horizontal, this);
    splitter_->setChildrenCollapsible(false);
    sideButtonPanel_ = new TerminalButtonPanel(splitter_);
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

    auto *manageProfilesAction = toolbar->addAction(tr("Profiles…"));
    connect(manageProfilesAction, &QAction::triggered, this, &MainWindow::manageProfiles);

    QMenu *fileMenu = menuBar()->addMenu(tr("File"));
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
    connect(quitAction_, &QAction::triggered, this, &QWidget::close);

    QMenu *profilesMenu = menuBar()->addMenu(tr("Profiles"));
    manageProfilesAction_ = profilesMenu->addAction(tr("Manage profiles…"));
    manageProfilesAction_->setObjectName(QStringLiteral("manageProfilesAction"));
    manageProfilesAction_->setShortcutContext(Qt::WindowShortcut);
    addAction(manageProfilesAction_);
    connect(manageProfilesAction_, &QAction::triggered, this, &MainWindow::manageProfiles);

    QMenu *viewMenu = menuBar()->addMenu(tr("View"));
    tabPositionActions_ = new QActionGroup(this);
    tabPositionActions_->setExclusive(true);
    const QList<QPair<QString, QTabWidget::TabPosition>> positions = {
        {tr("Tabs on the left"), QTabWidget::West},
        {tr("Tabs at the bottom"), QTabWidget::South},
        {tr("Tabs on the right"), QTabWidget::East},
    };
    for (const auto &entry : positions) {
        QAction *action = viewMenu->addAction(entry.first);
        action->setCheckable(true);
        action->setData(static_cast<int>(entry.second));
        tabPositionActions_->addAction(action);
    }
    connect(tabPositionActions_, &QActionGroup::triggered,
            this, &MainWindow::setTabPositionFromAction);

    sideTabTextMenu_ = viewMenu->addMenu(tr("Side tab layout"));
    sideTabTextActions_ = new QActionGroup(this);
    sideTabTextActions_->setExclusive(true);
    QAction *verticalTextAction = sideTabTextMenu_->addAction(tr("Vertical tabs"));
    verticalTextAction->setCheckable(true);
    verticalTextAction->setData(false);
    sideTabTextActions_->addAction(verticalTextAction);
    QAction *horizontalTextAction = sideTabTextMenu_->addAction(tr("Horizontal buttons"));
    horizontalTextAction->setCheckable(true);
    horizontalTextAction->setData(true);
    sideTabTextActions_->addAction(horizontalTextAction);
    connect(sideTabTextActions_, &QActionGroup::triggered,
            this, &MainWindow::setSideTabLayoutFromAction);

    auto *closeButtonsMenu = viewMenu->addMenu(tr("Tab close buttons"));
    tabCloseButtonActions_ = new QActionGroup(this);
    tabCloseButtonActions_->setExclusive(true);
    using CloseMode = TerminalTabWidget::CloseButtonMode;
    const QList<QPair<QString, CloseMode>> closeModes = {
        {tr("Hidden"), CloseMode::Hidden},
        {tr("On hover"), CloseMode::OnHover},
        {tr("Always"), CloseMode::Always},
    };
    for (const auto &entry : closeModes) {
        QAction *action = closeButtonsMenu->addAction(entry.first);
        action->setCheckable(true);
        action->setData(static_cast<int>(entry.second));
        tabCloseButtonActions_->addAction(action);
    }
    connect(tabCloseButtonActions_, &QActionGroup::triggered,
            this, &MainWindow::setTabCloseButtonModeFromAction);
    viewMenu->addSeparator();
    editTabTitleSettingsAction_ = viewMenu->addAction(tr("Tab title settings…"));
    editTabTitleSettingsAction_->setObjectName(QStringLiteral("editTabTitleSettingsAction"));
    editTabTitleSettingsAction_->setShortcutContext(Qt::WindowShortcut);
    addAction(editTabTitleSettingsAction_);
    connect(editTabTitleSettingsAction_, &QAction::triggered,
            this, &MainWindow::editTabTitleSettings);
    editTerminalPaddingAction_ = viewMenu->addAction(tr("Terminal padding…"));
    editTerminalPaddingAction_->setObjectName(QStringLiteral("editTerminalPaddingAction"));
    editTerminalPaddingAction_->setShortcutContext(Qt::WindowShortcut);
    addAction(editTerminalPaddingAction_);
    connect(editTerminalPaddingAction_, &QAction::triggered,
            this, &MainWindow::editTerminalPadding);

    QMenu *settingsMenu = menuBar()->addMenu(tr("Settings"));
    editKeyboardShortcutsAction_ = settingsMenu->addAction(tr("Keyboard shortcuts…"));
    editKeyboardShortcutsAction_->setObjectName(QStringLiteral("editKeyboardShortcutsAction"));
    editKeyboardShortcutsAction_->setShortcutContext(Qt::WindowShortcut);
    addAction(editKeyboardShortcutsAction_);
    connect(editKeyboardShortcutsAction_, &QAction::triggered,
            this, &MainWindow::editKeyboardShortcuts);
    settingsMenu->addSeparator();
    confirmMultilinePasteAction_ = settingsMenu->addAction(tr("Confirm multiline paste"));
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

    renameCurrentTabAction_ = new QAction(tr("Rename current terminal…"), this);
    renameCurrentTabAction_->setObjectName(QStringLiteral("renameCurrentTabAction"));
    renameCurrentTabAction_->setShortcutContext(Qt::WindowShortcut);
    addAction(renameCurrentTabAction_);
    connect(renameCurrentTabAction_, &QAction::triggered,
            this, &MainWindow::renameCurrentTab);

    applyShortcutSettings();

    QString profileError;
    profiles_ = profileStore_.load(&profileError);
    if (!profileError.isEmpty()) {
        statusBar()->showMessage(profileError, 10000);
    }
    populateProfileSelector();
    restoreUiSettings();
    openNewTerminal();

    titleRefreshTimer_ = new QTimer(this);
    titleRefreshTimer_->setInterval(750);
    connect(titleRefreshTimer_, &QTimer::timeout,
            this, &MainWindow::refreshTerminalTitles);
    titleRefreshTimer_->start();
}

void MainWindow::changeEvent(QEvent *event)
{
    QMainWindow::changeEvent(event);
    if (!event || (event->type() != QEvent::ApplicationPaletteChange
                   && event->type() != QEvent::PaletteChange
                   && event->type() != QEvent::StyleChange
                   && event->type() != QEvent::ApplicationFontChange) || !tabs_) {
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

void MainWindow::populateProfileSelector()
{
    profileSelector_->clear();
    for (const TerminalProfile &profile : profiles_) {
        profileSelector_->addItem(profile.name, profile.id);
    }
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

void MainWindow::openNewTerminal()
{
    const TerminalProfile profile = selectedProfile();
    QString error;
    auto *page = new TerminalPage(tabs_);
    QTermWidget *terminal = TerminalWidgetFactory::create(profile, page, &error);
    if (!terminal) {
        page->deleteLater();
        QMessageBox::warning(this, tr("Cannot create terminal"), error);
        return;
    }

    page->setTerminal(terminal);
    terminal->setConfirmMultilinePaste(confirmMultilinePaste_);
    applyTerminalPadding(terminal, terminalPadding_);
    const int index = tabs_->addTab(page, profile.name);
    const QString workingDirectory = profile.workingDirectory.isEmpty()
        ? QDir::homePath() : profile.workingDirectory;
    fallbackTabTitles_.insert(page, profile.name);
    terminalProfiles_.insert(page, profile);
    const QString baseToolTip = tr("Profile: %1\nDirectory: %2")
                                    .arg(profile.name, workingDirectory);
    tabs_->setTabToolTip(index, baseToolTip);
    tabs_->setCurrentIndex(index);
    sideButtonPanel_->refresh();

    connect(terminal, &QTermWidget::titleChanged, this, [this, terminal, page] {
        updateTerminalTitle(terminal, page);
    });
    connect(terminal, &QTermWidget::finished, this, [this, page] {
        const int tabIndex = tabs_->indexOf(page);
        if (tabIndex >= 0) {
            closeTerminal(tabIndex);
        }
    });

    QStringList setupWarnings;
    const QString themeError = terminal->property("qaketermThemeError").toString();
    if (!themeError.isEmpty()) {
        setupWarnings.append(tr("Could not apply terminal theme: %1").arg(themeError));
    }
    const QString backgroundError = terminal->property("qaketermBackgroundImageError").toString();
    if (!backgroundError.isEmpty()) {
        setupWarnings.append(backgroundError);
    }
    if (!setupWarnings.isEmpty()) {
        statusBar()->showMessage(setupWarnings.join(QLatin1Char(' ')), 10000);
    }
    terminal->startShellProgram();
    updateTerminalTitle(terminal, page);
}

void MainWindow::closeTerminal(int index)
{
    if (index < 0 || index >= tabs_->count()) {
        return;
    }
    QWidget *page = tabs_->widget(index);
    manualTabTitles_.remove(page);
    fallbackTabTitles_.remove(page);
    terminalProfiles_.remove(page);
    tabs_->removeTab(index);
    page->deleteLater();
    sideButtonPanel_->refresh();
}

void MainWindow::manageProfiles()
{
    ProfileDialog dialog(profiles_, this);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    const QString previousId = profileSelector_->currentData().toString();
    const QList<TerminalProfile> updatedProfiles = dialog.profiles();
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
}

void MainWindow::setTabPositionFromAction(QAction *action)
{
    if (!action) {
        return;
    }
    const auto position = static_cast<QTabWidget::TabPosition>(action->data().toInt());
    tabs_->setTabPosition(position);
    saveTabPosition(position);
    applyTabPresentation();
}

void MainWindow::setSideTabLayoutFromAction(QAction *action)
{
    if (!action) {
        return;
    }
    sideHorizontalButtons_ = action->data().toBool();
    saveSideTabLayout(sideHorizontalButtons_);
    applyTabPresentation();
    updateSideTabTextActions();
}

void MainWindow::setTabCloseButtonModeFromAction(QAction *action)
{
    if (!action) {
        return;
    }
    const auto mode = static_cast<TerminalTabWidget::CloseButtonMode>(action->data().toInt());
    tabs_->setCloseButtonMode(mode);
    sideButtonPanel_->setCloseButtonMode(mode);
    QDir().mkpath(ProfileStore::defaultConfigDirectory());
    QSettings settings(ProfileStore::uiSettingsFilePath(), QSettings::IniFormat);
    settings.setValue(QStringLiteral("ui/tabCloseButtonMode"), static_cast<int>(mode));
    settings.sync();
}

void MainWindow::editTabTitleSettings()
{
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Tab title settings"));
    auto *layout = new QVBoxLayout(&dialog);
    auto *editor = new TabTitleSettingsWidget(&dialog);
    editor->setSettings(globalTabTitleSettings_);
    layout->addWidget(editor);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel,
                                         &dialog);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    const TabTitleSettings updated = editor->settings();
    QString error;
    if (!ProfileStore::saveGlobalTabTitleSettings(updated, {}, &error)) {
        QMessageBox::warning(this, tr("Tab title settings"), error);
        return;
    }
    globalTabTitleSettings_ = updated;
    refreshTerminalTitles();
}

void MainWindow::setTerminalPadding(int padding)
{
    terminalPadding_ = qBound(0, padding, 30);
    for (int index = 0; index < tabs_->count(); ++index) {
        auto *page = dynamic_cast<TerminalPage *>(tabs_->widget(index));
        if (page && page->terminal()) {
            applyTerminalPadding(page->terminal(), terminalPadding_);
        }
    }
}

void MainWindow::editTerminalPadding()
{
    bool accepted = false;
    const int padding = QInputDialog::getInt(this, tr("Terminal padding"),
        tr("Padding on all sides (px):"), terminalPadding_, 0, 30, 1, &accepted);
    if (!accepted) {
        return;
    }
    setTerminalPadding(padding);
    QDir().mkpath(ProfileStore::defaultConfigDirectory());
    QSettings settings(ProfileStore::uiSettingsFilePath(), QSettings::IniFormat);
    settings.setValue(QStringLiteral("ui/terminalPadding"), terminalPadding_);
    settings.sync();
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
    sidePanelWidth_ = qMax(1, settings.value(
        QStringLiteral("ui/sidePanelWidth"),
        settings.value(QStringLiteral("ui/leftPanelWidth"), 210)).toInt());

    for (QAction *action : tabPositionActions_->actions()) {
        action->setChecked(action->data().toInt() == static_cast<int>(tabs_->tabPosition()));
    }
    for (QAction *action : sideTabTextActions_->actions()) {
        action->setChecked(action->data().toBool() == sideHorizontalButtons_);
    }
    updateSideTabTextActions();

    using CloseMode = TerminalTabWidget::CloseButtonMode;
    bool modeOk = false;
    const int storedMode = settings.value(QStringLiteral("ui/tabCloseButtonMode"),
        static_cast<int>(CloseMode::OnHover)).toInt(&modeOk);
    const auto mode = modeOk && storedMode >= static_cast<int>(CloseMode::Hidden)
        && storedMode <= static_cast<int>(CloseMode::Always)
        ? static_cast<CloseMode>(storedMode) : CloseMode::OnHover;
    tabs_->setCloseButtonMode(mode);
    sideButtonPanel_->setCloseButtonMode(mode);
    for (QAction *action : tabCloseButtonActions_->actions()) {
        action->setChecked(action->data().toInt() == static_cast<int>(mode));
    }
    bool paddingOk = false;
    const int storedPadding = settings.value(QStringLiteral("ui/terminalPadding"), 6)
        .toInt(&paddingOk);
    setTerminalPadding(paddingOk ? storedPadding : 6);
    confirmMultilinePaste_ = settings.value(QStringLiteral("ui/confirmMultilinePaste"), true)
                                 .toBool();
    {
        const QSignalBlocker blocker(confirmMultilinePasteAction_);
        confirmMultilinePasteAction_->setChecked(confirmMultilinePaste_);
    }
    applyTabPresentation();
}

void MainWindow::setConfirmMultilinePasteEnabled(bool enabled)
{
    confirmMultilinePaste_ = enabled;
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

void MainWindow::updateSideTabTextActions()
{
    const auto position = tabs_->tabPosition();
    const bool sideTabs = position == QTabWidget::West || position == QTabWidget::East;
    sideTabTextMenu_->setEnabled(sideTabs);
    for (QAction *action : sideTabTextActions_->actions()) {
        action->setChecked(action->data().toBool() == sideHorizontalButtons_);
    }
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
        }
        if (tabsIndex >= 0) {
            splitter_->setStretchFactor(tabsIndex, 1);
        }

        tabs_->nativeTabBar()->hide();
        sideButtonPanel_->show();
        sideButtonPanel_->setCloseButtonMode(tabs_->closeButtonMode());
        sideButtonPanel_->refresh();
        QTimer::singleShot(0, this, [this] {
            if (!sideButtonPanel_->isVisible()) {
                return;
            }
            const int panelIndex = splitter_->indexOf(sideButtonPanel_);
            const int tabsIndex = splitter_->indexOf(tabs_);
            QList<int> sizes = splitter_->sizes();
            if (panelIndex < 0 || tabsIndex < 0 || sizes.size() != splitter_->count()) {
                return;
            }
            sizes[panelIndex] = sidePanelWidth_;
            sizes[tabsIndex] = qMax(1, splitter_->width() - sidePanelWidth_);
            splitter_->setSizes(sizes);
        });
    } else {
        sideButtonPanel_->hide();
        tabs_->nativeTabBar()->show();
    }
    updateSideTabTextActions();
}

void MainWindow::saveSidePanelWidth(int width)
{
    sidePanelWidth_ = qMax(1, width);
    QDir().mkpath(ProfileStore::defaultConfigDirectory());
    QSettings settings(ProfileStore::uiSettingsFilePath(), QSettings::IniFormat);
    settings.setValue(QStringLiteral("ui/sidePanelWidth"), sidePanelWidth_);
    settings.sync();
}

void MainWindow::showTabContextMenu(int index, const QPoint &globalPosition)
{
    if (index < 0 || index >= tabs_->count()) {
        return;
    }

    QWidget *page = tabs_->widget(index);
    QMenu menu(this);
    QMenu *profileMenu = menu.addMenu(tr("Change profile"));
    QActionGroup profileActions(&menu);
    profileActions.setExclusive(true);
    const QString currentProfileId = terminalProfiles_.value(page).id;
    for (const TerminalProfile &profile : profiles_) {
        QAction *profileAction = profileMenu->addAction(profile.name);
        profileAction->setCheckable(true);
        profileAction->setData(profile.id);
        profileAction->setToolTip(tr(
            "Applies appearance and scrollback now. Shell, arguments, working directory "
            "and environment apply to newly created terminals only."));
        profileActions.addAction(profileAction);
        profileAction->setChecked(profile.id == currentProfileId);
    }

    menu.addSeparator();
    QAction *renameAction = menu.addAction(tr("Rename terminal…"));
    QAction *automaticAction = nullptr;
    if (manualTabTitles_.contains(page)) {
        automaticAction = menu.addAction(tr("Use automatic title"));
    }

    QAction *selected = menu.exec(globalPosition);
    if (selected && profileActions.actions().contains(selected)) {
        applyProfileToTab(index, selected->data().toString());
    } else if (selected == renameAction) {
        renameTab(index);
    } else if (automaticAction && selected == automaticAction) {
        useAutomaticTabTitle(index);
    }
}

void MainWindow::applyProfileToTab(int index, const QString &profileId)
{
    if (index < 0 || index >= tabs_->count()) {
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
    if (!page || !terminal) {
        statusBar()->showMessage(tr("The selected tab has no active terminal."), 5000);
        return;
    }

    const TerminalProfile profile = *profileIt;
    QString error;
    if (!TerminalWidgetFactory::applyRuntimeProfile(terminal, profile, page->palette(), &error)) {
        QMessageBox::warning(this, tr("Cannot change terminal profile"), error);
        return;
    }

    terminalProfiles_.insert(page, profile);
    fallbackTabTitles_.insert(page, profile.name);
    updateTerminalTitle(terminal, page);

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
    ShortcutSettingsDialog dialog(shortcutSequences_, this);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    const QHash<QString, QKeySequence> updated = dialog.shortcuts();
    QDir().mkpath(ProfileStore::defaultConfigDirectory());
    QSettings settings(ProfileStore::uiSettingsFilePath(), QSettings::IniFormat);
    if (!ShortcutSettings::save(settings, updated)) {
        statusBar()->showMessage(tr("Could not save keyboard shortcuts."), 10000);
        return;
    }

    shortcutSequences_ = updated;
    applyShortcutSettings();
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
    manageProfilesAction_->setShortcut(sequence("manageProfiles"));
    confirmMultilinePasteAction_->setShortcut(sequence("toggleMultilinePasteConfirmation"));
    editTabTitleSettingsAction_->setShortcut(sequence("editTabTitleSettings"));
    editTerminalPaddingAction_->setShortcut(sequence("editTerminalPadding"));
    editKeyboardShortcutsAction_->setShortcut(sequence("editKeyboardShortcuts"));
    quitAction_->setShortcut(sequence("quitApplication"));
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
    QWidget *page = tabs_->widget(index);
    bool accepted = false;
    const QString currentTitle = tabs_->tabText(index);
    const QString title = QInputDialog::getText(this, tr("Rename terminal"),
        tr("Terminal title:"), QLineEdit::Normal, currentTitle, &accepted).trimmed();
    if (!accepted || title.isEmpty()) {
        return;
    }
    manualTabTitles_.insert(page, title);
    auto *terminalPage = dynamic_cast<TerminalPage *>(page);
    if (terminalPage && terminalPage->terminal()) {
        updateTerminalTitle(terminalPage->terminal(), page);
    } else {
        tabs_->setTabText(index, title);
        sideButtonPanel_->refresh();
    }
}

void MainWindow::useAutomaticTabTitle(int index)
{
    if (index < 0 || index >= tabs_->count()) {
        return;
    }
    QWidget *page = tabs_->widget(index);
    manualTabTitles_.remove(page);
    auto *terminalPage = dynamic_cast<TerminalPage *>(page);
    if (terminalPage && terminalPage->terminal()) {
        updateTerminalTitle(terminalPage->terminal(), page);
    } else {
        tabs_->setTabText(index, fallbackTabTitles_.value(page, tr("Terminal")));
        sideButtonPanel_->refresh();
    }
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
    const QString toolTip = TabTitleFormatter::formatToolTip(settings, data);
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
    for (int index = 0; index < tabs_->count(); ++index) {
        auto *page = dynamic_cast<TerminalPage *>(tabs_->widget(index));
        if (page && page->terminal()) {
            updateTerminalTitle(page->terminal(), page);
        }
    }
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
