#pragma once

#include "../config/QuakeModeSettings.h"

#include <QWidget>
#include <QStringList>

class QCheckBox;
class QComboBox;
class QSpinBox;
class QTabWidget;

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
                          const QStringList &monitorNames = {});

    void setSideTabOptionsEnabled(bool enabled);
    void setTerminalPadding(int padding);
    void setSidePanelWidth(int width);
    void setConfirmMultilinePasteEnabled(bool enabled);
    void setQuakeModeSettings(const QuakeModeSettings &settings);
    QuakeModeSettings quakeModeSettings() const;

signals:
    void manageProfilesRequested();
    void editKeyboardShortcutsRequested();
    void editTabTitleSettingsRequested();
    void terminalPaddingChanged(int padding);
    void tabPositionChanged(int position);
    void sideTabLayoutChanged(bool horizontal);
    void tabCloseButtonModeChanged(int mode);
    void confirmMultilinePasteChanged(bool enabled);
    void quakeModeSettingsChanged(const QuakeModeSettings &settings);
    void sidePanelWidthChanged(int width);

private:
    QTabWidget *sections_ = nullptr;
    QComboBox *tabPositionCombo_ = nullptr;
    QComboBox *sideTabLayoutCombo_ = nullptr;
    QSpinBox *sidePanelWidthSpin_ = nullptr;
    QComboBox *closeButtonModeCombo_ = nullptr;
    QCheckBox *confirmMultilinePasteCheck_ = nullptr;
    QCheckBox *quakeEnabledCheck_ = nullptr;
    QCheckBox *quakeFollowMouseCheck_ = nullptr;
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
