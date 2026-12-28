#include "MainWindow.h"
#include "TerminalPage.h"
#include "../session/SavedConnections.h"
#include "../session/SavedSshPicker.h"
#include "../session/SshShellCommand.h"
#include "../session/SessionPage.h"
#include "../session/SessionManagerPage.h"
#include "../session/SessionProvider.h"
#include "../session/SessionProfileProvider.h"
#include "../session/SessionProfileFormProvider.h"
#include "../session/SessionRunningImportProvider.h"
#include "../session/SessionProviderRegistry.h"
#include "../session/SessionQuickSave.h"
#include "../session/SessionUriProvider.h"
#include "../session/SessionUri.h"
#include "../session/SessionTerminalLaunch.h"

#include <QAction>
#include <QFileInfo>
#include <QMessageBox>
#include <qtermwidget.h>
#include <QApplication>
#include <QIcon>
#include <QInputDialog>
#include <QLineEdit>
#include <QMenu>
#include <QPointer>
#include <QSet>
#include <QStatusBar>
#include <QToolBar>
#include <QToolButton>
#include <QUuid>
#include <QVariant>

namespace {
QString savedConnectionsPath()
{
    return ProfileStore::defaultConfigDirectory() + QStringLiteral("/connections.json");
}

SessionQuickSaveContext quickSaveContext()
{
    SessionQuickSaveContext context;
    SavedConnections store(savedConnectionsPath());
    QList<SavedConnection> entries;
    context.available = store.load(entries, &context.error);
    if (!context.available)
        return context;
    context.groups = store.groups();
    return context;
}

bool saveQuickConnection(SessionProvider *provider, const SessionQuickSaveRequest &request,
                         QString *error)
{
    auto *profile = qobject_cast<SessionProfileProvider *>(dynamic_cast<QObject *>(provider));
    if (!profile) {
        if (error)
            *error = QObject::tr("This provider cannot save connection profiles.");
        return false;
    }

    QSet<QString> allowed;
    for (const auto &field : profile->profileFields()) {
        if (field.key.isEmpty() || allowed.contains(field.key)) {
            if (error)
                *error = QObject::tr("The provider returned an invalid settings schema.");
            return false;
        }
        allowed.insert(field.key);
        if (field.required && request.options.value(field.key).trimmed().isEmpty()) {
            if (error)
                *error = QObject::tr("Required field: %1").arg(field.label);
            return false;
        }
    }
    for (auto it = request.options.cbegin(); it != request.options.cend(); ++it) {
        if (!allowed.contains(it.key())) {
            if (error)
                *error = QObject::tr("The provider returned an unknown saved option.");
            return false;
        }
    }
    const QString invalid = profile->validateProfile(request.options);
    if (!invalid.isEmpty()) {
        if (error)
            *error = invalid;
        return false;
    }

    SavedConnections store(savedConnectionsPath());
    QList<SavedConnection> entries;
    if (!store.load(entries, error))
        return false;

    const QString group = request.group.trimmed();
    QString baseName = request.name.trimmed();
    if (baseName.isEmpty())
        baseName = provider->displayName();
    baseName = baseName.left(240);
    QString name = baseName;
    int suffix = 2;
    auto used = [&](const QString &candidate) {
        for (const auto &entry : entries) {
            if (entry.group == group && entry.name == candidate)
                return true;
        }
        return false;
    };
    while (used(name))
        name = QObject::tr("%1 (%2)").arg(baseName).arg(suffix++);

    SavedConnection entry{QUuid::createUuid().toString(QUuid::WithoutBraces),
        name, group, provider->id(), request.options};
    entries.append(entry);
    const QString recordsError = SavedConnections::validate(entries);
    if (!recordsError.isEmpty()) {
        if (error)
            *error = recordsError;
        return false;
    }
    return store.save(entries, error);
}
} // namespace

void MainWindow::setupSessionProviders(QMenu *fileMenu)
{
    providerRegistry_ = new SessionProviderRegistry(qApp);
    // Explicit override for development/testing. Do not scan the working
    // directory or arbitrary Qt plugin directories for executable modules.
    const QString overridePath = qEnvironmentVariable("QAKETERM_PROVIDER_PATH");
    providerRegistry_->loadDirectory(overridePath.isEmpty()
        ? QStringLiteral(QAKETERM_SESSION_PROVIDER_DIR) : overridePath);
    const auto providers = providerRegistry_->providers();
    auto *menu = new QMenu(tr("New session"), this);
    menu->setObjectName(QStringLiteral("newSessionMenu"));
    auto *manager = menu->addAction(tr("Session manager"));
    manager->setObjectName(QStringLiteral("sessionManagerAction"));
    connect(manager, &QAction::triggered, this, [this] { openSessionManager(); });
    bool providerSeparator = false;
    for (SessionProvider *provider : providers) {
        if (provider->id() == QStringLiteral("ssh"))
            continue; // SSH actions live in the terminal context menu and Session Manager.
        if (!providerSeparator) {
            menu->addSeparator();
            providerSeparator = true;
        }
        QAction *action = menu->addAction(provider->displayName());
        connect(action, &QAction::triggered, this, [this, provider] {
            openProviderSession(provider);
        });
    }
    fileMenu->insertMenu(closeCurrentTabAction_, menu);
    // The bottom toolbar remains visible even in compact Quake mode.
    auto *button = new QToolButton(settingsToolBar_);
    button->setObjectName(QStringLiteral("newSessionToolButton"));
    button->setText(tr("New session"));
    button->setToolTip(tr("Open a non-terminal session or manage saved connections"));
    button->setIcon(QIcon::fromTheme(QStringLiteral("network-server")));
    button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    button->setMenu(menu);
    button->setPopupMode(QToolButton::InstantPopup);
    settingsToolBar_->addWidget(button);
}

SessionManagerPage *MainWindow::openSessionManager(bool activate)
{
    for (int index = 0; index < tabs_->count(); ++index) {
        if (auto *page = dynamic_cast<SessionManagerPage *>(tabs_->widget(index))) {
            if (activate) tabs_->setCurrentIndex(index);
            return page;
        }
    }
    if (!providerRegistry_) return nullptr;
    auto *page = new SessionManagerPage(savedConnectionsPath(), providerRegistry_->providers(), tabs_,
        [this](SessionProvider *provider, QWidget *content) { addProviderSession(provider, content); }, tabs_);
    page->setTerminalProfileChoicesProvider([this] {
        QList<SessionProfileChoice> choices;
        for (const auto &profile : profiles_)
            choices.append({profile.id, profile.name});
        return choices;
    });
    const int index = tabs_->addTab(page, tr("Session manager"));
    tabs_->setTabToolTip(index, tr("Saved connections"));
    if (activate) tabs_->setCurrentIndex(index);
    tabs_->refreshCloseButtons();
    sideButtonPanel_->refresh();
    return page;
}

bool MainWindow::hasSshImportProvider() const
{
    if (providerRegistry_) {
        for (auto *provider : providerRegistry_->providers())
            if (provider->id() == QStringLiteral("ssh")
                && qobject_cast<SessionRunningImportProvider *>(dynamic_cast<QObject *>(provider)))
                return true;
    }
    return false;
}

void MainWindow::importRunningSsh(TerminalPage *page)
{
    if (!page || tabs_->indexOf(page) < 0 || !page->terminal() || !providerRegistry_)
        return;
    for (auto *provider : providerRegistry_->providers()) {
        if (provider->id() != QStringLiteral("ssh"))
            continue;
        auto *extension = qobject_cast<SessionRunningImportProvider *>(dynamic_cast<QObject *>(provider));
        if (!extension) return;
        SessionRunningImport detected;
        QString error;
        if (!extension->importRunning(page->terminal()->getShellPID(),
                page->terminal()->getForegroundProcessId(), detected, &error)) {
            QMessageBox box(QMessageBox::Information, tr("Import running SSH"),
                error.isEmpty() ? tr("No importable running SSH connection found.") : error,
                QMessageBox::Ok, this);
            box.setTextFormat(Qt::PlainText);
            box.exec();
            return;
        }
        // Keep the terminal and its existing session intact, including its
        // working directory, terminal contents and selected tab.
        if (terminalProfiles_.contains(page))
            detected.options.insert(QStringLiteral("terminal-profile"), terminalProfiles_.value(page).id);
        SavedConnection seed;
        seed.providerId = provider->id();
        seed.name = detected.name;
        seed.options = detected.options;
        if (auto *manager = openSessionManager(false)) {
            if (manager->importConnection(seed, detected.notice))
                statusBar()->showMessage(tr("Running SSH connection saved to Session Manager."), 8000);
        }
        return;
    }
}

bool MainWindow::hasSshProvider() const
{
    if (providerRegistry_) {
        for (auto *provider : providerRegistry_->providers())
            if (provider->id() == QStringLiteral("ssh")
                && qobject_cast<SessionProfileProvider *>(dynamic_cast<QObject *>(provider)))
                return true;
    }
    return false;
}

void MainWindow::openSavedSsh(TerminalPage *current)
{
    SessionProvider *provider = nullptr;
    SessionProfileProvider *extension = nullptr;
    if (providerRegistry_) {
        for (auto *candidate : providerRegistry_->providers()) {
            if (candidate->id() == QStringLiteral("ssh")) {
                provider = candidate;
                extension = qobject_cast<SessionProfileProvider *>(dynamic_cast<QObject *>(candidate));
                break;
            }
        }
    }
    if (!extension)
        return;
    const bool inCurrent = current != nullptr;
    QPointer<TerminalPage> page(current);
    QPointer<QTermWidget> terminal(current ? current->terminal() : nullptr);
    const auto atLocalShell = [&] {
        if (!page || !terminal || tabs_->indexOf(page.data()) < 0
            || page->terminal() != terminal.data())
            return false;
        const int pid = terminal->getShellPID();
        if (pid <= 0 || terminal->getForegroundProcessId() != pid)
            return false;
        const auto shell = QFileInfo(QFileInfo(QStringLiteral("/proc/%1/exe").arg(pid)).symLinkTarget()).fileName();
        static const QSet<QString> supported{QStringLiteral("bash"), QStringLiteral("zsh"),
            QStringLiteral("sh"), QStringLiteral("dash"), QStringLiteral("fish"),
            QStringLiteral("ksh"), QStringLiteral("mksh"), QStringLiteral("ash")};
        return supported.contains(shell);
    };
    const auto busy = [&] {
        QMessageBox::information(this, tr("SSH connection"),
            tr("The terminal is not at a supported local shell. Return to your local shell, "
               "use qts-cli ssh pick there, or open a new SSH tab."));
    };
    if (inCurrent && !atLocalShell()) {
        busy();
        return;
    }
    SavedConnections store(savedConnectionsPath());
    QList<SavedConnection> entries;
    QString error;
    if (!store.load(entries, &error)) {
        QMessageBox::warning(this, tr("SSH connections"), error);
        return;
    }
    const auto id = SavedSshPicker::select(entries, inCurrent ? tr("Insert command") : tr("Connect"), this);
    if (id.isEmpty())
        return;
    if (inCurrent && !atLocalShell()) {
        busy();
        return;
    }
    // Reload after the modal picker so removed or edited entries are not
    // silently launched using obsolete settings.
    if (!store.load(entries, &error)) {
        QMessageBox::warning(this, tr("SSH connections"), error);
        return;
    }
    for (const auto &entry : entries) {
        if (entry.id != id || entry.providerId != QStringLiteral("ssh"))
            continue;
        QWidget *request = extension->createSessionFromProfile(entry.options, tabs_, &error);
        if (!request) {
            QMessageBox::warning(this, tr("SSH connection"), error.isEmpty() ? tr("Cannot open connection.") : error);
            return;
        }
        if (!inCurrent) {
            addProviderSession(provider, request);
            return;
        }
        const QString command = SessionTerminalLaunch::isRequest(request)
            ? SshShellCommand::make(request->property("qaketermTerminalProgram").toString(), id) : QString();
        delete request;
        if (command.isEmpty() || !atLocalShell()) {
            busy();
            return;
        }
        // Never send Enter or clear a partially typed shell command. The
        // user can inspect/edit the staged command before executing it.
        tabs_->setCurrentWidget(page.data());
        terminal->setFocus();
        terminal->sendText(command);
        statusBar()->showMessage(tr("SSH command inserted. Press Enter to connect."), 10000);
        return;
    }
    QMessageBox::information(this, tr("SSH connection"), tr("This saved connection no longer exists."));
}

void MainWindow::openProviderSession(SessionProvider *provider)
{
    if (auto *form = qobject_cast<SessionProfileFormProvider *>(dynamic_cast<QObject *>(provider))) {
        QList<SessionProfileChoice> choices;
        for (const auto &profile : profiles_)
            choices.append({profile.id, profile.name});
        form->setTerminalProfileChoices(choices);
    }
    SessionQuickSave::setContext(dynamic_cast<QObject *>(provider), quickSaveContext());
    QString error;
    QWidget *content = provider->createSession(tabs_, &error);
    if (!content) {
        if (!error.isEmpty()) {
            statusBar()->showMessage(tr("Cannot open session: %1").arg(error), 10000);
        }
        return;
    }
    const SessionQuickSaveRequest saveRequest = SessionQuickSave::takeRequest(content);
    addProviderSession(provider, content);
    if (saveRequest.requested) {
        QString saveError;
        if (saveQuickConnection(provider, saveRequest, &saveError)) {
            const QString group = saveRequest.group.trimmed();
            statusBar()->showMessage(group.isEmpty()
                ? tr("Session saved to Ungrouped.")
                : tr("Session saved to group %1.").arg(group), 8000);
        } else {
            statusBar()->showMessage(tr("Session opened, but could not be saved: %1").arg(saveError), 12000);
        }
    }
}

bool MainWindow::openSavedSshById(const QString &id)
{
    if (closingSession_ || QApplication::activeModalWidget() || !providerRegistry_)
        return false;
    SavedConnections store(savedConnectionsPath());
    QList<SavedConnection> entries;
    QString error;
    if (!store.load(entries, &error)) {
        statusBar()->showMessage(tr("Cannot read saved SSH connections."), 12000);
        return false;
    }
    for (const auto &entry : entries) {
        if (entry.id != id || entry.providerId != QStringLiteral("ssh"))
            continue;
        for (auto *provider : providerRegistry_->providers()) {
            if (provider->id() != QStringLiteral("ssh"))
                continue;
            auto *extension = qobject_cast<SessionProfileProvider *>(dynamic_cast<QObject *>(provider));
            if (!extension)
                return false;
            QWidget *request = extension->createSessionFromProfile(entry.options, tabs_, &error);
            if (!request) {
                statusBar()->showMessage(error.isEmpty() ? tr("Could not open saved SSH connection.") : error, 12000);
                return false;
            }
            // Only native terminal launch requests are valid for this route.
            const bool opened = SessionTerminalLaunch::isRequest(request)
                && openSshTerminalRequest(request);
            delete request;
            if (opened)
                activateExistingInstance();
            return opened;
        }
    }
    return false;
}

bool MainWindow::activateExistingInstance()
{
    if (closingSession_)
        return false;
    showWindowFromTray(false);
    if (QWidget *modal = QApplication::activeModalWidget()) {
        modal->raise();
        modal->activateWindow();
    }
    return true;
}

bool MainWindow::openVmrcUri(const QString &uri)
{
    if (closingSession_ || !isValidVmrcUri(uri))
        return false;
    if (!windowShownForTray())
        showWindowFromTray(false);
    if (providerRegistry_) {
        for (auto *provider : providerRegistry_->providers()) {
            // Explicitly route this scheme to the VMRC provider; never hand
            // a credential-bearing URI to unrelated plugins.
            if (provider->id() != QStringLiteral("vmrc"))
                continue;
            auto *extension = qobject_cast<SessionUriProvider *>(dynamic_cast<QObject *>(provider));
            if (!extension || !extension->uriSchemes().contains(QStringLiteral("vmrc")))
                break;
            QString error;
            QWidget *content = extension->createSessionFromUri(uri, tabs_, &error);
            if (!content) {
                // The provider returns only diagnostic text without URI data.
                statusBar()->showMessage(error.isEmpty() ? tr("VMRC launch failed.") : error, 15000);
                return false;
            }
            addProviderSession(provider, content);
            return true;
        }
    }
    statusBar()->showMessage(tr("VMRC URI provider is not installed or is incompatible."), 15000);
    return false;
}

void MainWindow::addProviderSession(SessionProvider *provider, QWidget *content)
{
    if (provider->id() == QStringLiteral("ssh") && SessionTerminalLaunch::isRequest(content)) {
        const bool opened = openSshTerminalRequest(content);
        delete content;
        if (!opened)
            statusBar()->showMessage(tr("Could not start the SSH terminal."), 12000);
        return;
    }
    auto *page = new SessionPage(content, provider->id(), provider->displayName(), tabs_);
    connect(content, &QWidget::windowTitleChanged, this, [this, page] {
        updateProviderTabDisplay(page);
    });
    const int index = tabs_->addTab(page, page->automaticTitle());
    updateProviderTabDisplay(page);
    tabs_->setCurrentIndex(index);
}

void MainWindow::updateProviderTabDisplay(SessionPage *page)
{
    const int index = tabs_->indexOf(page);
    if (index < 0) {
        return;
    }
    tabs_->setTabText(index, manualTabTitles_.value(page, page->automaticTitle()));
    QString tooltip = tr("Provider: %1\nSession: %2")
        .arg(page->providerName(), page->automaticTitle());
    if (page->property("qaketermCloseLocked").toBool()) {
        tooltip += tr("\nLocked against closing");
    }
    tabs_->setTabToolTip(index, tooltip);
    tabs_->refreshCloseButtons();
    sideButtonPanel_->refresh();
}

void MainWindow::showProviderTabContextMenu(SessionPage *page, const QPoint &globalPosition)
{
    const QPointer<SessionPage> guard(page);
    QMenu menu(this);
    QAction *lock = menu.addAction(tr("Lock tab"));
    lock->setCheckable(true);
    lock->setChecked(page->property("qaketermCloseLocked").toBool());
    QAction *rename = menu.addAction(tr("Rename session..."));
    QAction *automatic = menu.addAction(tr("Use automatic title"));
    automatic->setEnabled(manualTabTitles_.contains(page));
    QAction *selected = menu.exec(globalPosition);
    if (!selected || !guard || tabs_->indexOf(guard.data()) < 0) {
        return;
    }
    if (selected == lock) {
        guard->setProperty("qaketermCloseLocked", lock->isChecked());
        updateProviderTabDisplay(guard.data());
    } else if (selected == rename) {
        renameProviderTab(guard.data());
    } else if (selected == automatic) {
        manualTabTitles_.remove(guard.data());
        updateProviderTabDisplay(guard.data());
    }
}

void MainWindow::renameProviderTab(SessionPage *page)
{
    const QPointer<SessionPage> guard(page);
    const int index = tabs_->indexOf(page);
    if (index < 0) {
        return;
    }
    bool accepted = false;
    const QString title = QInputDialog::getText(this, tr("Rename session"),
        tr("Session title:"), QLineEdit::Normal, tabs_->tabText(index), &accepted).trimmed();
    if (!accepted || title.isEmpty() || !guard || tabs_->indexOf(guard.data()) < 0) {
        return;
    }
    manualTabTitles_.insert(guard.data(), title);
    updateProviderTabDisplay(guard.data());
}

bool MainWindow::closeProviderTabsForQuit()
{
    QList<QPointer<SessionPage>> pages;
    for (int index = tabs_->count() - 1; index >= 0; --index) {
        if (auto *page = dynamic_cast<SessionPage *>(tabs_->widget(index))) {
            pages.append(QPointer<SessionPage>(page));
        }
    }
    // Use the ordinary close path so a provider can safely veto closure.
    // If a later session refuses, already closed sessions remain closed.
    for (const auto &page : pages) {
        if (!page) {
            continue;
        }
        const int index = tabs_->indexOf(page.data());
        if (index < 0) {
            continue;
        }
        closeTerminal(index);
        if (page && tabs_->indexOf(page.data()) >= 0) {
            if (!windowShownForTray()) {
                showWindowFromTray(false);
            }
            tabs_->setCurrentWidget(page.data());
            statusBar()->showMessage(tr("A session refused to close; QakeTerm remains open."), 8000);
            return false;
        }
    }
    return true;
}
