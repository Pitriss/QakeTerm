#pragma once

#include "../config/ProfileStore.h"
#include "../config/SessionStore.h"
#include "TerminalTabWidget.h"
#include "TerminalButtonPanel.h"
#include "MultilinePasteConfirmationFilter.h"
#include "SettingsPage.h"
#include "../config/TabTitleSettings.h"
#include "../config/ShortcutSettings.h"
#include "../config/QuakeModeSettings.h"
#include "../platform/GlobalShortcutManager.h"

#include <QMainWindow>
#include <QDBusConnection>
#include <QList>
#include <QHash>
#include <QTabWidget>
#include <QPointer>
#include <QRect>

class QAction;
class QActionGroup;
class QComboBox;
class QCloseEvent;
class QHideEvent;
class QEvent;
class QMenu;
class QSplitter;
class QPoint;
class QWidget;
class QTermWidget;
class TerminalPage;
class SessionPage;
class SessionManagerPage;
class SessionProvider;
class SessionProviderRegistry;
class QTimer;
class QToolBar;
class QPropertyAnimation;
class QScreen;
class QSystemTrayIcon;
class QShowEvent;

class MainWindow final : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr,
                        QDBusConnection portalBus = QDBusConnection::sessionBus());
    ~MainWindow() override;
    bool openVmrcUri(const QString &uri);
    bool openSavedSshById(const QString &id);
    bool activateExistingInstance();
    void startInitialWindow();

protected:
    void changeEvent(QEvent *event) override;
    void closeEvent(QCloseEvent *event) override;
    void hideEvent(QHideEvent *event) override;
    void showEvent(QShowEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private slots:
    void openNewTerminal();
    void closeTerminal(int index);
    void manageProfiles();
    void openSettingsTab();
    void setTabPosition(int position);
    void setSideTabLayout(bool horizontal);
    void setSidePanelWidth(int width);
    void setTabSizing(int titleLimit, int minimumWidth);
    void setTabCloseButtonMode(int mode);
    void setConfirmMultilinePasteEnabled(bool enabled);
    void editTerminalPadding();
    void editTabTitleSettings();
    void editKeyboardShortcuts();
    void renameCurrentTab();
    void toggleQuakeMode();
    void increaseQuakeHeight();
    void decreaseQuakeHeight();
    void increaseQuakeWidth();
    void decreaseQuakeWidth();
    void resetQuakeGeometry();

private:
    void populateProfileSelector();
    TerminalProfile selectedProfile() const;
    void restoreUiSettings();
    void applyShortcutSettings();
    void setTerminalPadding(int padding);
    void saveTabPosition(QTabWidget::TabPosition position);
    void saveSideTabLayout(bool horizontal);
    void applyTabPresentation();
    void saveSidePanelWidth(int width);
    void applySidePanelWidth();
    void saveProfiles(const QList<TerminalProfile> &profiles);
    void saveShortcuts(const QHash<QString, QKeySequence> &shortcuts);
    void saveTabTitleSettings(const TabTitleSettings &settings);
    void showTerminalContextMenu(TerminalPage *page, const QPoint &globalPosition);
    void editTerminalFont(TerminalPage *page);
    void editTerminalScrollback(TerminalPage *page);
    void connectTerminalSession(TerminalPage *page, QTermWidget *terminal);
    void prepareTerminalWidget(QTermWidget *terminal);
    void openNewTerminalForProfile(TerminalProfile profile);
    void setupSessionProviders(QMenu *fileMenu);
    void openProviderSession(SessionProvider *provider);
    bool hasSshProvider() const;
    void openSavedSsh(TerminalPage *current = nullptr);
    bool hasSshImportProvider() const;
    void importRunningSsh(TerminalPage *page);
    SessionManagerPage *openSessionManager(bool activate = true);
    void addProviderSession(SessionProvider *provider, QWidget *content);
    void updateProviderTabDisplay(SessionPage *page);
    void showProviderTabContextMenu(SessionPage *page, const QPoint &globalPosition);
    void renameProviderTab(SessionPage *page);
    bool closeProviderTabsForQuit();
    TerminalPage *addSessionTab(const SavedTerminalTab &record);
    bool startSavedTerminal(TerminalPage *page, SavedTerminalTab record,
                            const TerminalProfile *overrideLaunch = nullptr);
    bool openSshTerminalRequest(QWidget *request);
    void restoreSession();
    void setSessionPersistenceEnabled(bool enabled);
    void toggleResourceOverlay();
    void syncResourceMonitoring(bool forceInactive = false);
    void setResourceOverlayPosition(int position);
    void setTraySettings(bool enabled, bool closeToTray);
    void setAutostartEnabled(bool enabled);
    void updateTrayIcon();
    void rebuildTrayProfilesMenu();
    void setTrayMenuOpen(bool profilesMenu, bool open);
    void destroyTrayIcon();
    void syncTrayRecovery();
    bool trayAvailable() const;
    bool hasGlobalQuakeToggle() const;
    bool canHideQuakeWindow() const;
    bool windowShownForTray() const;
    void toggleTrayWindow();
    void showWindowFromTray(bool animate);
    bool hideWindowFromTray(bool animate);
    void requestQuit();
    void saveSession();
    void sampleSessionTab(TerminalPage *page);
    void updateSessionTabDisplay(TerminalPage *page);
    void setSessionTabLocked(TerminalPage *page, bool locked);
    void finishLockedTerminal(TerminalPage *page, QTermWidget *terminal);
    void applyFullProfileToTab(TerminalPage *page, const QString &profileId);
    void scheduleQuakeFocusLossCheck();
    void checkQuakeFocusLoss();
    void showTabContextMenu(int index, const QPoint &globalPosition);
    void applyProfileToTab(int index, const QString &profileId);
    void renameTab(int index);
    void useAutomaticTabTitle(int index);
    void updateTerminalTitle(QTermWidget *terminal, QWidget *page);
    void refreshTerminalTitles();
    void setQuakeModeSettings(const QuakeModeSettings &settings);
    void applyQuakeWindowMode();
    void updateGlobalShortcutRegistration();
    void updateQuakeLocalShortcuts();
    QScreen *selectedQuakeScreen() const;
    QRect quakeTargetGeometry(QScreen *screen) const;
    void showQuakeWindow(bool animate = true);
    void hideQuakeWindow(bool animate = true);
    void animateQuakeGeometry(const QRect &target, bool hideWhenFinished);
    void adjustQuakeGeometry(int widthDelta, int heightDelta);
    bool isWaylandSession() const;
    TerminalTitleData collectTerminalTitleData(QTermWidget *terminal,
                                               const TerminalProfile &profile) const;

    SessionProviderRegistry *providerRegistry_ = nullptr;
    ProfileStore profileStore_;
    SessionStore sessionStore_{ProfileStore::defaultConfigDirectory()
                               + QStringLiteral("/session.json")};
    QHash<QWidget *, SavedTerminalTab> sessionTabs_;
    QString lastActiveTerminalId_;
    QString lastSessionSaveError_;
    bool sessionReady_ = false;
    bool sessionPersistenceEnabled_ = true;
    QAction *resourceOverlayAction_ = nullptr;
    int resourceOverlayPosition_ = 0;
    bool closingSession_ = false;
    bool trayEnabled_ = false;
    bool closeToTray_ = false;
    bool autostartEnabled_ = false;
    bool explicitQuit_ = false;
    QSystemTrayIcon *trayIcon_ = nullptr;
    QMenu *trayMenu_ = nullptr;
    QMenu *trayProfilesMenu_ = nullptr;
    bool trayMenuOpen_ = false;
    bool trayProfilesMenuOpen_ = false;
    QTimer *trayRecoveryTimer_ = nullptr;
    QList<TerminalProfile> profiles_;
    TerminalTabWidget *tabs_ = nullptr;
    TerminalButtonPanel *sideButtonPanel_ = nullptr;
    QSplitter *splitter_ = nullptr;
    QComboBox *profileSelector_ = nullptr;
    SettingsPage *settingsPage_ = nullptr;
    QToolBar *settingsToolBar_ = nullptr;
    QAction *newTabAction_ = nullptr;
    QAction *closeCurrentTabAction_ = nullptr;
    QAction *quitAction_ = nullptr;
    QAction *manageProfilesAction_ = nullptr;
    QAction *editTabTitleSettingsAction_ = nullptr;
    QAction *editTerminalPaddingAction_ = nullptr;
    QAction *editKeyboardShortcutsAction_ = nullptr;
    QAction *renameCurrentTabAction_ = nullptr;
    QAction *confirmMultilinePasteAction_ = nullptr;
    QAction *toggleQuakeModeAction_ = nullptr;
    QAction *quakeIncreaseHeightAction_ = nullptr;
    QAction *quakeDecreaseHeightAction_ = nullptr;
    QAction *quakeIncreaseWidthAction_ = nullptr;
    QAction *quakeDecreaseWidthAction_ = nullptr;
    QAction *quakeResetGeometryAction_ = nullptr;
    GlobalShortcutManager *globalShortcutManager_ = nullptr;
    QPointer<QPropertyAnimation> quakeAnimation_;
    QPointer<QScreen> activeQuakeScreen_;
    QuakeModeSettings quakeSettings_;
    Qt::WindowFlags normalWindowFlags_;
    QRect normalWindowGeometry_;
    bool quakeWindowFlagsApplied_ = false;
    bool startupInitialized_ = false;
    bool quakeStartupHidePending_ = false;
    bool quakeTargetVisible_ = true;
    bool quakeFocusWasOwned_ = false;
    QTimer *quakeFocusLossTimer_ = nullptr;
    QHash<QString, QKeySequence> shortcutSequences_;
    MultilinePasteConfirmationFilter *multilinePasteConfirmationFilter_ = nullptr;
    int terminalPadding_ = 6;
    int sidePanelWidth_ = 210;
    int titleCharacterLimit_ = 0;
    int minimumTabWidth_ = 80;
    bool sideHorizontalButtons_ = false;
    bool confirmMultilinePaste_ = true;
    QHash<QWidget *, QString> manualTabTitles_;
    QHash<QWidget *, QString> fallbackTabTitles_;
    QHash<QWidget *, TerminalProfile> terminalProfiles_;
    TabTitleSettings globalTabTitleSettings_;
    QTimer *titleRefreshTimer_ = nullptr;
};
