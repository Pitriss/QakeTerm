#pragma once

#include "../config/ProfileStore.h"
#include "TerminalTabWidget.h"
#include "TerminalButtonPanel.h"
#include "MultilinePasteConfirmationFilter.h"
#include "../config/TabTitleSettings.h"
#include "../config/ShortcutSettings.h"

#include <QMainWindow>
#include <QList>
#include <QHash>
#include <QTabWidget>

class QAction;
class QActionGroup;
class QComboBox;
class QEvent;
class QMenu;
class QSplitter;
class QPoint;
class QWidget;
class QTermWidget;
class QTimer;

class MainWindow final : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);

protected:
    void changeEvent(QEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private slots:
    void openNewTerminal();
    void closeTerminal(int index);
    void manageProfiles();
    void setTabPositionFromAction(QAction *action);
    void setSideTabLayoutFromAction(QAction *action);
    void setTabCloseButtonModeFromAction(QAction *action);
    void setConfirmMultilinePasteEnabled(bool enabled);
    void editTerminalPadding();
    void editTabTitleSettings();
    void editKeyboardShortcuts();
    void renameCurrentTab();

private:
    void populateProfileSelector();
    TerminalProfile selectedProfile() const;
    void restoreUiSettings();
    void applyShortcutSettings();
    void setTerminalPadding(int padding);
    void saveTabPosition(QTabWidget::TabPosition position);
    void saveSideTabLayout(bool horizontal);
    void updateSideTabTextActions();
    void applyTabPresentation();
    void saveSidePanelWidth(int width);
    void showTabContextMenu(int index, const QPoint &globalPosition);
    void applyProfileToTab(int index, const QString &profileId);
    void renameTab(int index);
    void useAutomaticTabTitle(int index);
    void updateTerminalTitle(QTermWidget *terminal, QWidget *page);
    void refreshTerminalTitles();
    TerminalTitleData collectTerminalTitleData(QTermWidget *terminal,
                                               const TerminalProfile &profile) const;

    ProfileStore profileStore_;
    QList<TerminalProfile> profiles_;
    TerminalTabWidget *tabs_ = nullptr;
    TerminalButtonPanel *sideButtonPanel_ = nullptr;
    QSplitter *splitter_ = nullptr;
    QComboBox *profileSelector_ = nullptr;
    QActionGroup *tabPositionActions_ = nullptr;
    QActionGroup *sideTabTextActions_ = nullptr;
    QMenu *sideTabTextMenu_ = nullptr;
    QActionGroup *tabCloseButtonActions_ = nullptr;
    QAction *newTabAction_ = nullptr;
    QAction *closeCurrentTabAction_ = nullptr;
    QAction *quitAction_ = nullptr;
    QAction *manageProfilesAction_ = nullptr;
    QAction *editTabTitleSettingsAction_ = nullptr;
    QAction *editTerminalPaddingAction_ = nullptr;
    QAction *editKeyboardShortcutsAction_ = nullptr;
    QAction *renameCurrentTabAction_ = nullptr;
    QAction *confirmMultilinePasteAction_ = nullptr;
    QHash<QString, QKeySequence> shortcutSequences_;
    MultilinePasteConfirmationFilter *multilinePasteConfirmationFilter_ = nullptr;
    int terminalPadding_ = 6;
    int sidePanelWidth_ = 210;
    bool sideHorizontalButtons_ = false;
    bool confirmMultilinePaste_ = true;
    QHash<QWidget *, QString> manualTabTitles_;
    QHash<QWidget *, QString> fallbackTabTitles_;
    QHash<QWidget *, TerminalProfile> terminalProfiles_;
    TabTitleSettings globalTabTitleSettings_;
    QTimer *titleRefreshTimer_ = nullptr;
};
