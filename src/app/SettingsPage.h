#pragma once

#include "../config/QuakeModeSettings.h"
#include "../config/TerminalProfile.h"
#include "../config/ShortcutSettings.h"

#include <QWidget>
#include <QStringList>

class QCheckBox;
class QComboBox;
class QSpinBox;
class QTabWidget;
class ProfileEditor;
class ShortcutSettingsEditor;
class TabTitleSettingsWidget;

class SettingsPage final : public QWidget
{
    Q_OBJECT

public:
    explicit SettingsPage(int tabPosition,
                          bool horizontalSideTabs,
                          int closeButtonMode,
                          bool confirmMultilinePaste,
                          int terminalPadding,
                          QWidget *parent = nullptr,
                          const QuakeModeSettings &quakeSettings = QuakeModeSettings{},
                          const QStringList &monitorNames = {},
                          const QList<TerminalProfile> &profiles = {},
                          const QHash<QString, QKeySequence> &shortcuts = ShortcutSettings::defaults(),
                          const TabTitleSettings &titleSettings = {});

    enum class Section { Profiles, QuakeMode, KeyboardShortcuts, Appearance, Tabs, General };
    void showSection(Section section);
    void markProfilesSaved(const QList<TerminalProfile> &profiles);
    void markShortcutsSaved(const QHash<QString, QKeySequence> &shortcuts);
    void setTabTitleSettings(const TabTitleSettings &settings);
    void setSideTabOptionsEnabled(bool enabled);
    void setTerminalPadding(int padding);
    void setSidePanelWidth(int width);
    void setTabSizing(int titleLimit, int minimumWidth);
    void setConfirmMultilinePasteEnabled(bool enabled);
    void setSessionPersistenceEnabled(bool enabled);
    void setResourceOverlayPosition(int position);
    void setTraySettings(bool enabled, bool closeToTray);
    void setAutostartEnabled(bool enabled);
    void setQuakeModeSettings(const QuakeModeSettings &settings);
    QuakeModeSettings quakeModeSettings() const;

signals:
    void profilesApplyRequested(const QList<TerminalProfile> &profiles);
    void shortcutsApplyRequested(const QHash<QString, QKeySequence> &shortcuts);
    void tabTitleSettingsChanged(const TabTitleSettings &settings);
    void terminalPaddingChanged(int padding);
    void tabPositionChanged(int position);
    void sideTabLayoutChanged(bool horizontal);
    void tabCloseButtonModeChanged(int mode);
    void confirmMultilinePasteChanged(bool enabled);
    void sessionPersistenceChanged(bool enabled);
    void resourceOverlayPositionChanged(int position);
    void traySettingsChanged(bool enabled, bool closeToTray);
    void autostartChanged(bool enabled);
    void quakeModeSettingsChanged(const QuakeModeSettings &settings);
    void sidePanelWidthChanged(int width);
    void tabSizingChanged(int titleLimit, int minimumWidth);

private:
    QTabWidget *sections_ = nullptr;
    ProfileEditor *profileEditor_ = nullptr;
    ShortcutSettingsEditor *shortcutEditor_ = nullptr;
    TabTitleSettingsWidget *tabTitleEditor_ = nullptr;
    QList<TerminalProfile> savedProfiles_;
    QHash<QString, QKeySequence> savedShortcuts_;
    QComboBox *tabPositionCombo_ = nullptr;
    QComboBox *resourceOverlayPositionCombo_ = nullptr;
    QComboBox *sideTabLayoutCombo_ = nullptr;
    QSpinBox *sidePanelWidthSpin_ = nullptr;
    QSpinBox *titleLimitSpin_ = nullptr;
    QSpinBox *minimumTabWidthSpin_ = nullptr;
    QComboBox *closeButtonModeCombo_ = nullptr;
    QCheckBox *confirmMultilinePasteCheck_ = nullptr;
    QCheckBox *sessionPersistenceCheck_ = nullptr;
    QCheckBox *trayEnabledCheck_ = nullptr;
    QCheckBox *closeToTrayCheck_ = nullptr;
    QCheckBox *autostartCheck_ = nullptr;
    QCheckBox *quakeEnabledCheck_ = nullptr;
    QCheckBox *quakeFollowMouseCheck_ = nullptr;
    QCheckBox *quakeHideOnFocusLossCheck_ = nullptr;
    QCheckBox *quakeAlwaysOnTopCheck_ = nullptr;
    QCheckBox *quakeShowInTaskbarCheck_ = nullptr;
    QCheckBox *quakeRaiseInactiveCheck_ = nullptr;
    QSpinBox *quakeWidthSpin_ = nullptr;
    QComboBox *quakeWidthUnitCombo_ = nullptr;
    QSpinBox *quakeHeightSpin_ = nullptr;
    QComboBox *quakeHeightUnitCombo_ = nullptr;
    QComboBox *quakeAlignmentCombo_ = nullptr;
    QComboBox *quakeMonitorCombo_ = nullptr;
    QSpinBox *quakeAnimationSpin_ = nullptr;
    QSpinBox *quakeGeometryStepSpin_ = nullptr;
    QComboBox *quakeGeometryStepUnitCombo_ = nullptr;
};
