#include "MainWindow.h"
#include "TerminalPage.h"
#include "../session/SessionPage.h"
#include "../session/SessionTerminalLaunch.h"
#include "../session/SshDisplayHostname.h"
#include "SettingsPage.h"
#include "../terminal/TerminalWidgetFactory.h"

#include <QApplication>
#include <QCloseEvent>
#include <QDir>
#include <QFileInfo>
#include <QFont>
#include <QIcon>
#include <QStatusBar>
#include <QSettings>
#include <QTabBar>
#include <QTimer>
#include <QUuid>
#include <QVariant>
#include <qtermwidget.h>

namespace {
const TerminalProfile *profileById(const QList<TerminalProfile> &profiles, const QString &id)
{
    for (const TerminalProfile &profile : profiles) {
        if (profile.id == id) {
            return &profile;
        }
    }
    return nullptr;
}

QString initialDirectory(const TerminalProfile &profile)
{
    return profile.workingDirectory.isEmpty() ? QDir::homePath()
        : QDir::current().absoluteFilePath(profile.workingDirectory);
}

// Never replay the old foreground command. Automatically start only ordinary
// interactive local shell profiles. Arbitrary programs, ssh, -c and profiles
// whose executable has changed require an explicit Start terminal action.
bool safeAutoStart(const TerminalProfile &profile, const SavedTerminalTab &tab)
{
    if (profile.shellProgram != tab.shellProgram) {
        return false;
    }
    const QStringList shells{QStringLiteral("sh"), QStringLiteral("bash"), QStringLiteral("dash"),
        QStringLiteral("zsh"), QStringLiteral("fish"), QStringLiteral("ksh"),
        QStringLiteral("mksh"), QStringLiteral("csh"), QStringLiteral("tcsh")};
    if (!shells.contains(QFileInfo(profile.shellProgram).fileName())) {
        return false;
    }
    const QStringList flags{QStringLiteral("-l"), QStringLiteral("--login"),
        QStringLiteral("-i"), QStringLiteral("--interactive"), QStringLiteral("-il"),
        QStringLiteral("-li")};
    for (const QString &argument : profile.arguments) {
        if (!flags.contains(argument)) {
            return false;
        }
    }
    return true;
}

} // namespace

MainWindow::~MainWindow()
{
    // Flush when application shutdown bypassed the ordinary window close path.
    saveSession();
    closingSession_ = true;
    destroyTrayIcon();
    if (titleRefreshTimer_) {
        titleRefreshTimer_->stop();
    }
    if (tabs_) {
        for (int index = 0; index < tabs_->count(); ++index) {
            auto *page = qobject_cast<TerminalPage *>(tabs_->widget(index));
            if (page && page->terminal()) {
                disconnect(page->terminal(), nullptr, this, nullptr);
            }
            // Provider children may emit signals during QWidget destruction,
            // after MainWindow's tab model members have been destroyed.
            if (auto *session = dynamic_cast<SessionPage *>(tabs_->widget(index))) {
                if (session->content()) {
                    disconnect(session->content(), nullptr, this, nullptr);
                }
            }
        }
    }
}

void MainWindow::openNewTerminal()
{
    openNewTerminalForProfile(selectedProfile());
}

void MainWindow::openNewTerminalForProfile(TerminalProfile profile)
{
    SavedTerminalTab record;
    record.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    record.launchProfileId = profile.id;
    record.profileId = profile.id;
    record.shellProgram = profile.shellProgram;
    record.cwd = initialDirectory(profile);
    TerminalPage *page = addSessionTab(record);
    startSavedTerminal(page, record);
    saveSession();
}

bool MainWindow::openSshTerminalRequest(QWidget *request)
{
    const QString program = request->property("qaketermTerminalProgram").toString();
    const QStringList args = request->property("qaketermTerminalArguments").toStringList();
    const QString preferred = request->property("qaketermTerminalProfile").toString();
    if (program.isEmpty() || args.size() != 3 || args.at(0) != QStringLiteral("ssh")
        || args.at(1) != QStringLiteral("connect"))
        return false;
    TerminalProfile profile = selectedProfile();
    if (!preferred.isEmpty()) {
        bool found = false;
        for (const auto &candidate : profiles_) {
            if (candidate.id == preferred || candidate.name == preferred) {
                profile = candidate;
                found = true;
                break;
            }
        }
        if (!found) {
            statusBar()->showMessage(tr("SSH terminal profile not found; using the current profile."), 8000);
        }
    }

    SavedTerminalTab record;
    record.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    record.launchProfileId = profile.id;
    record.profileId = profile.id;
    record.shellProgram = profile.shellProgram;
    record.cwd = initialDirectory(profile);
    // SSH tabs use live title formatting unless the user explicitly renames them.
    // Only the normal profile is persisted. Reopening or restoring a local
    // session never silently reconnects to an SSH server.
    TerminalProfile initial = profile;
    initial.shellProgram = program;
    initial.arguments = {QStringLiteral("ssh"), QStringLiteral("terminal"), args.at(2),
                         profile.shellProgram};
    initial.arguments.append(profile.arguments);
    auto *page = addSessionTab(record);
    // Pass display-only metadata to the native terminal before its first
    // title update. It is not persisted in the restored local-shell tab.
    page->setProperty(SshDisplayHostname::launchHostnameProperty,
                      request->property(SshDisplayHostname::launchHostnameProperty));
    page->setProperty(SshDisplayHostname::launchEndpointProperty,
                      request->property(SshDisplayHostname::launchEndpointProperty));
    const bool started = startSavedTerminal(page, record, &initial);
    page->setProperty(SshDisplayHostname::launchHostnameProperty, QVariant());
    page->setProperty(SshDisplayHostname::launchEndpointProperty, QVariant());
    return started;
}

TerminalPage *MainWindow::addSessionTab(const SavedTerminalTab &record)
{
    auto *page = new TerminalPage(tabs_);
    sessionTabs_.insert(page, record);
    page->setCloseLocked(record.locked);
    if (!record.manualTitle.isEmpty()) {
        manualTabTitles_.insert(page, record.manualTitle);
    }
    const TerminalProfile *profile = profileById(profiles_, record.profileId);
    const QString name = profile ? profile->name : record.profileId;
    if (profile) {
        terminalProfiles_.insert(page, *profile);
    }
    fallbackTabTitles_.insert(page, name);
    page->showStopped(tr("Terminal is not running. Start it using the saved launch profile."));
    connect(page, &TerminalPage::terminalContextMenuRequested, this,
            [this, page](const QPoint &position) { showTerminalContextMenu(page, position); });
    connect(page, &TerminalPage::restartRequested, this, [this, page] {
        if (sessionTabs_.contains(page) && !page->terminal()) {
            startSavedTerminal(page, sessionTabs_.value(page));
            saveSession();
        }
    });
    const int index = tabs_->addTab(page, record.manualTitle.isEmpty() ? name : record.manualTitle);
    tabs_->setCurrentIndex(index);
    updateSessionTabDisplay(page);
    return page;
}

bool MainWindow::startSavedTerminal(TerminalPage *page, SavedTerminalTab record,
                                    const TerminalProfile *overrideLaunch)
{
    if (!page || tabs_->indexOf(page) < 0 || page->terminal()
        || !sessionTabs_.contains(page)) {
        return false;
    }
    const TerminalProfile *launch = profileById(profiles_, record.launchProfileId);
    const TerminalProfile *appearance = profileById(profiles_, record.profileId);
    if (!launch || !appearance) {
        page->showStopped(tr("A saved profile is missing. Choose Full profile in the tab menu."));
        updateSessionTabDisplay(page);
        return false;
    }
    const TerminalProfile appearanceProfile = *appearance;
    TerminalProfile startProfile = overrideLaunch ? *overrideLaunch : *launch;
    if (!record.cwd.isEmpty()) {
        startProfile.workingDirectory = record.cwd;
    }
    QString error;
    QTermWidget *terminal = TerminalWidgetFactory::createStarted(startProfile, page, &error,
        overrideLaunch ? launch : nullptr);
    if (!terminal) {
        page->showStopped(tr("Cannot start terminal: %1\nChoose Full profile to use a different "
                             "profile or its configured directory.").arg(error));
        updateSessionTabDisplay(page);
        return false;
    }
    // Publish the requested lock before exposing the new shell to input.
    if (!TerminalWidgetFactory::setCloseLocked(terminal, record.locked, &error)) {
        delete terminal;
        page->showStopped(tr("Cannot protect terminal against closing: %1").arg(error));
        updateSessionTabDisplay(page);
        return false;
    }
    if (appearanceProfile.id != startProfile.id && !TerminalWidgetFactory::applyRuntimeProfile(
            terminal, appearanceProfile, page->palette(), &error)) {
        delete terminal;
        page->showStopped(tr("Cannot restore terminal appearance: %1").arg(error));
        updateSessionTabDisplay(page);
        return false;
    }
    QFont font;
    if (!record.font.isEmpty() && font.fromString(record.font)) {
        terminal->setTerminalFont(font);
    }
    if (record.scrollback >= -1) {
        terminal->setHistorySize(record.scrollback);
    }
    prepareTerminalWidget(terminal);
    if (overrideLaunch) {
        terminal->setProperty(SshDisplayHostname::launchHostnameProperty,
                              page->property(SshDisplayHostname::launchHostnameProperty));
        terminal->setProperty(SshDisplayHostname::launchEndpointProperty,
                              page->property(SshDisplayHostname::launchEndpointProperty));
    }
    page->setTerminal(terminal);
    record.shellProgram = launch->shellProgram;
    record.cwd = initialDirectory(startProfile);
    record.running = true;
    sessionTabs_.insert(page, record);
    terminalProfiles_.insert(page, appearanceProfile);
    fallbackTabTitles_.insert(page, appearanceProfile.name);
    connectTerminalSession(page, terminal);
    terminal->show();
    if (tabs_->currentWidget() == page) {
        terminal->setFocus(Qt::OtherFocusReason);
    }
    updateSessionTabDisplay(page);
    const QStringList warnings{terminal->property("qaketermThemeError").toString(),
                               terminal->property("qaketermBackgroundImageError").toString()};
    for (const QString &warning : warnings) {
        if (!warning.isEmpty()) {
            statusBar()->showMessage(warning, 10000);
        }
    }
    saveSession();
    return true;
}

void MainWindow::restoreSession()
{
    if (!sessionPersistenceEnabled_) {
        openNewTerminal();
        return;
    }
    QString error;
    if (!sessionStore_.acquire(&error)) {
        openNewTerminal();
        statusBar()->showMessage(tr("Session saving disabled: %1").arg(error), 15000);
        return;
    }
    SavedSession state;
    const auto result = sessionStore_.load(state, &error);
    if (result == SessionStore::LoadResult::Error) {
        // Never overwrite an unreadable or newer-version session snapshot.
        sessionStore_.release();
        openNewTerminal();
        statusBar()->showMessage(tr("Session was not restored or overwritten: %1").arg(error), 15000);
        return;
    }
    if (result == SessionStore::LoadResult::Missing) {
        openNewTerminal();
    } else {
        TerminalPage *active = nullptr;
        for (const SavedTerminalTab &record : state.tabs) {
            TerminalPage *page = addSessionTab(record);
            if (record.id == state.activeTabId) {
                active = page;
            }
            const TerminalProfile *launch = profileById(profiles_, record.launchProfileId);
            if (record.running && launch && safeAutoStart(*launch, record)) {
                startSavedTerminal(page, record);
            } else if (record.running) {
                page->showStopped(tr("Saved terminal requires an explicit start. "
                                     "Its previous process was not resumed."));
                updateSessionTabDisplay(page);
            }
        }
        if (active) {
            tabs_->setCurrentWidget(active);
            if (active->terminal()) {
                active->terminal()->setFocus(Qt::OtherFocusReason);
            }
        } else if (tabs_->count() > 0) {
            tabs_->setCurrentIndex(0);
        }
    }
    sessionReady_ = true;
    saveSession();
}

void MainWindow::sampleSessionTab(TerminalPage *page)
{
    auto it = sessionTabs_.find(page);
    if (it == sessionTabs_.end()) {
        return;
    }
    SavedTerminalTab &record = it.value();
    record.manualTitle = manualTabTitles_.value(page);
    record.locked = page->closeLocked();
    QTermWidget *terminal = page->terminal();
    record.running = terminal != nullptr;
    if (!terminal) {
        return;
    }
    const int shellPid = terminal->getShellPID();
    if (shellPid > 0) {
        const QString cwd = QFileInfo(QStringLiteral("/proc/%1/cwd").arg(shellPid)).symLinkTarget();
        if (QDir::isAbsolutePath(cwd) && QFileInfo(cwd).isDir()) {
            record.cwd = cwd;
        }
    }
    record.font = terminal->getTerminalFont().toString();
    record.scrollback = qBound(-1, terminal->historySize(), 1000000);
}

void MainWindow::saveSession()
{
    if (!sessionPersistenceEnabled_ || !sessionReady_ || closingSession_) {
        return;
    }
    SavedSession state;
    for (int index = 0; index < tabs_->count(); ++index) {
        auto *page = qobject_cast<TerminalPage *>(tabs_->widget(index));
        if (!page || !sessionTabs_.contains(page)) {
            continue;
        }
        sampleSessionTab(page);
        const SavedTerminalTab &record = sessionTabs_[page];
        state.tabs.append(record);
        if (tabs_->currentWidget() == page) {
            lastActiveTerminalId_ = record.id;
        }
    }
    for (const SavedTerminalTab &record : state.tabs) {
        if (record.id == lastActiveTerminalId_) {
            state.activeTabId = record.id;
            break;
        }
    }
    if (state.activeTabId.isEmpty() && !state.tabs.isEmpty()) {
        state.activeTabId = state.tabs.constFirst().id;
    }
    QString error;
    if (!sessionStore_.save(state, &error) && error != lastSessionSaveError_) {
        statusBar()->showMessage(tr("Cannot save session: %1").arg(error), 15000);
        lastSessionSaveError_ = error;
    } else if (error.isEmpty()) {
        lastSessionSaveError_.clear();
    }
}

void MainWindow::setSessionPersistenceEnabled(bool enabled)
{
    if (enabled == sessionPersistenceEnabled_) {
        return;
    }
    QString error;
    if (enabled) {
        SavedSession previous;
        // Enabling saves the current layout; do not merge or replay an old
        // session. Validate the existing file before replacing it.
        if (!sessionStore_.acquire(&error)
            || sessionStore_.load(previous, &error) == SessionStore::LoadResult::Error) {
            sessionStore_.release();
            if (settingsPage_) {
                settingsPage_->setSessionPersistenceEnabled(false);
            }
            statusBar()->showMessage(tr("Cannot enable session saving: %1").arg(error), 15000);
            return;
        }
    }
    QDir().mkpath(ProfileStore::defaultConfigDirectory());
    QSettings settings(ProfileStore::uiSettingsFilePath(), QSettings::IniFormat);
    settings.setValue(QStringLiteral("ui/sessionPersistenceEnabled"), enabled);
    settings.sync();
    if (settings.status() != QSettings::NoError) {
        if (enabled) {
            sessionStore_.release();
        }
        if (settingsPage_) {
            settingsPage_->setSessionPersistenceEnabled(sessionPersistenceEnabled_);
        }
        statusBar()->showMessage(tr("Cannot save session preference."), 15000);
        return;
    }
    sessionPersistenceEnabled_ = enabled;
    sessionReady_ = enabled;
    if (enabled) {
        saveSession();
    } else {
        // Preserve the last snapshot on disk, but neither read nor write it
        // while disabled. The live tab model and all locks remain active.
        sessionStore_.release();
    }
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (closingSession_) {
        QMainWindow::closeEvent(event);
        return;
    }
    bool savingDesktopSession = false;
#ifndef QT_NO_SESSIONMANAGER
    savingDesktopSession = qApp->isSavingSession();
#endif
    // Hiding does not terminate any tab, so it remains allowed with locks.
    // If there is no usable tray, retain the ordinary close/quit behavior.
    if (!explicitQuit_ && !savingDesktopSession && closeToTray_ && trayAvailable()) {
        event->ignore();
        hideWindowFromTray(false);
        return;
    }
    for (int index = 0; index < tabs_->count(); ++index) {
        QWidget *page = tabs_->widget(index);
        if (page && page->property("qaketermCloseLocked").toBool()) {
            event->ignore();
            if (!windowShownForTray()) {
                showWindowFromTray(false);
            }
            tabs_->setCurrentWidget(page);
            statusBar()->showMessage(tr("Unlock all locked tabs before quitting QakeTerm."), 8000);
            return;
        }
    }
    if (!closeProviderTabsForQuit()) {
        event->ignore();
        return;
    }
    saveSession();
    closingSession_ = true;
    syncTrayRecovery();
    QMainWindow::closeEvent(event);
    if (!event->isAccepted()) {
        closingSession_ = false;
        syncTrayRecovery();
    }
}

void MainWindow::updateSessionTabDisplay(TerminalPage *page)
{
    const int index = tabs_->indexOf(page);
    if (index < 0) {
        return;
    }
    tabs_->setTabIcon(index, QIcon());
    if (page->terminal()) {
        updateTerminalTitle(page->terminal(), page);
    } else {
        const SavedTerminalTab record = sessionTabs_.value(page);
        tabs_->setTabText(index, manualTabTitles_.value(page,
                          fallbackTabTitles_.value(page, tr("Terminal"))));
        QString tooltip = tr("Terminal stopped\nProfile: %1\nDirectory: %2")
            .arg(fallbackTabTitles_.value(page, record.profileId), record.cwd);
        if (page->closeLocked()) {
            tooltip += tr("\nLocked against closing");
        }
        tabs_->setTabToolTip(index, tooltip);
    }
    tabs_->refreshCloseButtons();
    sideButtonPanel_->refresh();
}

void MainWindow::setSessionTabLocked(TerminalPage *page, bool locked)
{
    if (!page || tabs_->indexOf(page) < 0 || !sessionTabs_.contains(page)) {
        return;
    }
    QString error;
    if (page->terminal() && !TerminalWidgetFactory::setCloseLocked(page->terminal(), locked, &error)) {
        statusBar()->showMessage(tr("Cannot change terminal close lock: %1").arg(error), 15000);
        return;
    }
    page->setCloseLocked(locked);
    sessionTabs_[page].locked = locked;
    if (locked && page->terminal() && !TerminalWidgetFactory::closeGuardAvailable(page->terminal())) {
        statusBar()->showMessage(tr("Tab locked and Ctrl+D blocked. This shell does not support "
                                    "the local Bash exit/logout guard."), 10000);
    }
    updateSessionTabDisplay(page);
    saveSession();
}

void MainWindow::finishLockedTerminal(TerminalPage *page, QTermWidget *terminal)
{
    if (closingSession_ || !page || !terminal || page->terminal() != terminal
        || !page->closeLocked() || !sessionTabs_.contains(page)) {
        return;
    }
    sampleSessionTab(page);
    disconnect(terminal, nullptr, this, nullptr);
    page->setTerminal(nullptr);
    sessionTabs_[page].running = false;
    // The signal may be emitted from inside QTermWidget's own session stack.
    terminal->deleteLater();
    page->showStopped(tr("The shell terminated despite the close lock. This tab has been kept.\n"
                         "Start a new terminal to continue. The previous process cannot be recovered."));
    updateSessionTabDisplay(page);
    saveSession();
}
