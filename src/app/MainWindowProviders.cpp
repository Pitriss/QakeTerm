#include "MainWindow.h"
#include "../session/SessionPage.h"
#include "../session/SessionManagerPage.h"
#include "../session/SessionProvider.h"
#include "../session/SessionProviderRegistry.h"
#include "../session/SessionUriProvider.h"
#include "../session/SessionUri.h"

#include <QAction>
#include <QApplication>
#include <QIcon>
#include <QInputDialog>
#include <QLineEdit>
#include <QMenu>
#include <QPointer>
#include <QStatusBar>
#include <QToolBar>
#include <QToolButton>
#include <QVariant>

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
    connect(manager, &QAction::triggered, this, [this] {
        for (int index = 0; index < tabs_->count(); ++index) {
            if (dynamic_cast<SessionManagerPage *>(tabs_->widget(index))) {
                tabs_->setCurrentIndex(index);
                return;
            }
        }
        auto *page = new SessionManagerPage(ProfileStore::defaultConfigDirectory()
            + QStringLiteral("/connections.json"), providerRegistry_->providers(), tabs_,
            [this](SessionProvider *provider, QWidget *content) {
                addProviderSession(provider, content);
            }, tabs_);
        const int index = tabs_->addTab(page, tr("Session manager"));
        tabs_->setTabToolTip(index, tr("Saved connections"));
        tabs_->setCurrentIndex(index);
        tabs_->refreshCloseButtons();
        sideButtonPanel_->refresh();
    });
    if (!providers.isEmpty())
        menu->addSeparator();
    for (SessionProvider *provider : providers) {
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

void MainWindow::openProviderSession(SessionProvider *provider)
{
    QString error;
    QWidget *content = provider->createSession(tabs_, &error);
    if (!content) {
        if (!error.isEmpty()) {
            statusBar()->showMessage(tr("Cannot open session: %1").arg(error), 10000);
        }
        return;
    }
    addProviderSession(provider, content);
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
