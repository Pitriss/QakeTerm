#include "SettingsPage.h"

#include "TerminalTabWidget.h"
#include "ProfileDialog.h"
#include "ShortcutSettingsDialog.h"
#include "TabTitleSettingsWidget.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QScrollArea>
#include <QSizePolicy>
#include <QKeyEvent>
#include <QPushButton>
#include <QSpinBox>
#include <QSignalBlocker>
#include <QTabWidget>
#include <QVBoxLayout>
#include <QWidget>

namespace {

class SettingsSectionsTabWidget final : public QTabWidget
{
public:
    using QTabWidget::QTabWidget;

protected:
    void keyPressEvent(QKeyEvent *event) override
    {
        if ((event->key() == Qt::Key_Tab || event->key() == Qt::Key_Backtab)
            && event->modifiers().testFlag(Qt::ControlModifier)) {
            event->accept();
            return;
        }
        QTabWidget::keyPressEvent(event);
    }
};

} // namespace

SettingsPage::SettingsPage(int tabPosition,
                           bool horizontalSideTabs,
                           int closeButtonMode,
                           bool confirmMultilinePaste,
                           int terminalPadding,
                           QWidget *parent,
                           const QuakeModeSettings &quakeSettings,
                           const QStringList &monitorNames,
                           const QList<TerminalProfile> &profiles,
                           const QHash<QString, QKeySequence> &shortcuts,
                           const TabTitleSettings &titleSettings)
    : QWidget(parent),
      savedProfiles_(profiles.isEmpty() ? QList<TerminalProfile>{TerminalProfile::defaultProfile()}
                                        : profiles),
      savedShortcuts_(shortcuts)
{
    // Embedded editors must not enlarge the Quake window on small displays.
    setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    auto *mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(0, 0, 0, 0);

    sections_ = new SettingsSectionsTabWidget(this);
    sections_->setObjectName(QStringLiteral("settingsSections"));
    mainLayout->addWidget(sections_);

    auto *profilesPage = new QWidget(this);
    auto *profilesLayout = new QVBoxLayout(profilesPage);
    profileEditor_ = new ProfileEditor(savedProfiles_, profilesPage);
    profileEditor_->setObjectName(QStringLiteral("profileEditor"));
    profilesLayout->addWidget(profileEditor_, 1);
    auto *profileButtons = new QHBoxLayout;
    auto *saveProfilesButton = new QPushButton(tr("Apply profiles"), profilesPage);
    saveProfilesButton->setObjectName(QStringLiteral("applyProfilesButton"));
    auto *revertProfilesButton = new QPushButton(tr("Revert changes"), profilesPage);
    revertProfilesButton->setObjectName(QStringLiteral("revertProfilesButton"));
    profileButtons->addStretch(1);
    profileButtons->addWidget(revertProfilesButton);
    profileButtons->addWidget(saveProfilesButton);
    profilesLayout->addLayout(profileButtons);
    connect(saveProfilesButton, &QPushButton::clicked, this, [this] {
        QList<TerminalProfile> updated;
        QString error;
        if (!profileEditor_->collectProfiles(updated, &error)) {
            QMessageBox::warning(this, tr("Invalid profile"), error);
            return;
        }
        emit profilesApplyRequested(updated);
    });
    connect(revertProfilesButton, &QPushButton::clicked, this, [this] {
        profileEditor_->setProfiles(savedProfiles_);
    });
    sections_->addTab(profilesPage, tr("Profiles"));

    auto *quakePage = new QWidget(this);
    auto *quakeLayout = new QVBoxLayout(quakePage);
    auto *quakeForm = new QFormLayout;
    quakeEnabledCheck_ = new QCheckBox(tr("Enable Quake mode"), quakePage);
    quakeEnabledCheck_->setObjectName(QStringLiteral("quakeEnabledCheck"));
    quakeEnabledCheck_->setChecked(quakeSettings.enabled);
    quakeLayout->addWidget(quakeEnabledCheck_);

    auto *widthRow = new QWidget(quakePage);
    auto *widthRowLayout = new QHBoxLayout(widthRow);
    widthRowLayout->setContentsMargins(0, 0, 0, 0);
    quakeWidthSpin_ = new QSpinBox(widthRow);
    quakeWidthSpin_->setObjectName(QStringLiteral("quakeWidthSpin"));
    quakeWidthUnitCombo_ = new QComboBox(widthRow);
    quakeWidthUnitCombo_->setObjectName(QStringLiteral("quakeWidthUnitCombo"));
    quakeWidthUnitCombo_->addItem(tr("Pixels"),
        static_cast<int>(QuakeModeSettings::DimensionUnit::Pixels));
    quakeWidthUnitCombo_->addItem(tr("Percent"),
        static_cast<int>(QuakeModeSettings::DimensionUnit::Percent));
    widthRowLayout->addWidget(quakeWidthSpin_);
    widthRowLayout->addWidget(quakeWidthUnitCombo_);
    quakeForm->addRow(tr("Width"), widthRow);

    auto *heightRow = new QWidget(quakePage);
    auto *heightRowLayout = new QHBoxLayout(heightRow);
    heightRowLayout->setContentsMargins(0, 0, 0, 0);
    quakeHeightSpin_ = new QSpinBox(heightRow);
    quakeHeightSpin_->setObjectName(QStringLiteral("quakeHeightSpin"));
    quakeHeightUnitCombo_ = new QComboBox(heightRow);
    quakeHeightUnitCombo_->setObjectName(QStringLiteral("quakeHeightUnitCombo"));
    quakeHeightUnitCombo_->addItem(tr("Pixels"),
        static_cast<int>(QuakeModeSettings::DimensionUnit::Pixels));
    quakeHeightUnitCombo_->addItem(tr("Percent"),
        static_cast<int>(QuakeModeSettings::DimensionUnit::Percent));
    heightRowLayout->addWidget(quakeHeightSpin_);
    heightRowLayout->addWidget(quakeHeightUnitCombo_);
    quakeForm->addRow(tr("Height"), heightRow);

    quakeAlignmentCombo_ = new QComboBox(quakePage);
    quakeAlignmentCombo_->setObjectName(QStringLiteral("quakeAlignmentCombo"));
    quakeAlignmentCombo_->addItem(tr("Left"),
        static_cast<int>(QuakeModeSettings::HorizontalAlignment::Left));
    quakeAlignmentCombo_->addItem(tr("Center"),
        static_cast<int>(QuakeModeSettings::HorizontalAlignment::Center));
    quakeAlignmentCombo_->addItem(tr("Right"),
        static_cast<int>(QuakeModeSettings::HorizontalAlignment::Right));
    quakeForm->addRow(tr("Horizontal alignment"), quakeAlignmentCombo_);

    quakeMonitorCombo_ = new QComboBox(quakePage);
    quakeMonitorCombo_->setObjectName(QStringLiteral("quakeMonitorCombo"));
    quakeMonitorCombo_->addItem(tr("Primary display"), QString());
    for (const QString &monitorName : monitorNames) {
        if (!monitorName.isEmpty()) {
            quakeMonitorCombo_->addItem(monitorName, monitorName);
        }
    }
    quakeForm->addRow(tr("Monitor"), quakeMonitorCombo_);

    quakeFollowMouseCheck_ = new QCheckBox(tr("Follow mouse (select display under pointer)"),
                                           quakePage);
    quakeFollowMouseCheck_->setObjectName(QStringLiteral("quakeFollowMouseCheck"));
    quakeForm->addRow(QString(), quakeFollowMouseCheck_);
    quakeHideOnFocusLossCheck_ = new QCheckBox(tr("Hide when focus leaves the window"), quakePage);
    quakeHideOnFocusLossCheck_->setObjectName(QStringLiteral("quakeHideOnFocusLossCheck"));
    quakeHideOnFocusLossCheck_->setToolTip(tr("Hide Quake mode when another application "
        "takes focus, without closing terminal sessions."));
    quakeForm->addRow(QString(), quakeHideOnFocusLossCheck_);
    quakeAlwaysOnTopCheck_ = new QCheckBox(tr("Keep Quake window above other windows"), quakePage);
    quakeAlwaysOnTopCheck_->setObjectName(QStringLiteral("quakeAlwaysOnTopCheck"));
    quakeForm->addRow(QString(), quakeAlwaysOnTopCheck_);
    quakeShowInTaskbarCheck_ = new QCheckBox(tr("Show Quake window in taskbar (X11)"), quakePage);
    quakeShowInTaskbarCheck_->setObjectName(QStringLiteral("quakeShowInTaskbarCheck"));
    quakeShowInTaskbarCheck_->setToolTip(tr("On Wayland, taskbar visibility is controlled by the compositor."));
    quakeForm->addRow(QString(), quakeShowInTaskbarCheck_);
    quakeRaiseInactiveCheck_ = new QCheckBox(tr("Raise inactive window before hiding"), quakePage);
    quakeRaiseInactiveCheck_->setObjectName(QStringLiteral("quakeRaiseInactiveCheck"));
    quakeRaiseInactiveCheck_->setToolTip(tr("When the terminal is open but another window has focus, "
        "the global shortcut raises the terminal instead of hiding it."));
    quakeForm->addRow(QString(), quakeRaiseInactiveCheck_);

    quakeAnimationSpin_ = new QSpinBox(quakePage);
    quakeAnimationSpin_->setObjectName(QStringLiteral("quakeAnimationDurationSpin"));
    quakeAnimationSpin_->setRange(0, 1000);
    quakeAnimationSpin_->setSuffix(tr(" ms"));
    quakeForm->addRow(tr("Slide animation duration"), quakeAnimationSpin_);

    auto *stepRow = new QWidget(quakePage);
    auto *stepRowLayout = new QHBoxLayout(stepRow);
    stepRowLayout->setContentsMargins(0, 0, 0, 0);
    quakeGeometryStepSpin_ = new QSpinBox(stepRow);
    quakeGeometryStepSpin_->setObjectName(QStringLiteral("quakeGeometryStepSpin"));
    quakeGeometryStepUnitCombo_ = new QComboBox(stepRow);
    quakeGeometryStepUnitCombo_->setObjectName(QStringLiteral("quakeGeometryStepUnitCombo"));
    quakeGeometryStepUnitCombo_->addItem(tr("Pixels"),
        static_cast<int>(QuakeModeSettings::DimensionUnit::Pixels));
    quakeGeometryStepUnitCombo_->addItem(tr("Percent"),
        static_cast<int>(QuakeModeSettings::DimensionUnit::Percent));
    stepRowLayout->addWidget(quakeGeometryStepSpin_);
    stepRowLayout->addWidget(quakeGeometryStepUnitCombo_);
    quakeForm->addRow(tr("Geometry shortcut step"), stepRow);

    quakeLayout->addLayout(quakeForm);
    auto *quakePlatformNote = new QLabel(
        tr("X11 supports top-edge positioning and slide animation. On Wayland, "
           "the compositor controls window placement and may ignore geometry changes."),
        quakePage);
    quakePlatformNote->setWordWrap(true);
    quakeLayout->addWidget(quakePlatformNote);
    quakeLayout->addStretch(1);
    sections_->addTab(quakePage, tr("Quake mode"));
    setQuakeModeSettings(quakeSettings);

    const auto updateQuakeWidthRange = [this] {
        const auto unit = static_cast<QuakeModeSettings::DimensionUnit>(
            quakeWidthUnitCombo_->currentData().toInt());
        quakeWidthSpin_->setRange(unit == QuakeModeSettings::DimensionUnit::Percent ? 20 : 320,
                                  unit == QuakeModeSettings::DimensionUnit::Percent ? 100 : 10000);
        quakeWidthSpin_->setSuffix(unit == QuakeModeSettings::DimensionUnit::Percent
                                       ? QStringLiteral(" %") : QStringLiteral(" px"));
    };
    const auto updateQuakeHeightRange = [this] {
        const auto unit = static_cast<QuakeModeSettings::DimensionUnit>(
            quakeHeightUnitCombo_->currentData().toInt());
        quakeHeightSpin_->setRange(unit == QuakeModeSettings::DimensionUnit::Percent ? 10 : 120,
                                   unit == QuakeModeSettings::DimensionUnit::Percent ? 100 : 10000);
        quakeHeightSpin_->setSuffix(unit == QuakeModeSettings::DimensionUnit::Percent
                                        ? QStringLiteral(" %") : QStringLiteral(" px"));
    };
    const auto updateQuakeGeometryStepRange = [this] {
        const auto unit = static_cast<QuakeModeSettings::DimensionUnit>(
            quakeGeometryStepUnitCombo_->currentData().toInt());
        quakeGeometryStepSpin_->setRange(1,
            unit == QuakeModeSettings::DimensionUnit::Percent ? 100 : 500);
        quakeGeometryStepSpin_->setSuffix(unit == QuakeModeSettings::DimensionUnit::Percent
                                              ? QStringLiteral(" %") : QStringLiteral(" px"));
    };
    updateQuakeWidthRange();
    updateQuakeHeightRange();
    updateQuakeGeometryStepRange();
    const auto emitQuakeSettings = [this] { emit quakeModeSettingsChanged(quakeModeSettings()); };
    connect(quakeEnabledCheck_, &QCheckBox::toggled, this, emitQuakeSettings);
    connect(quakeFollowMouseCheck_, &QCheckBox::toggled, this, emitQuakeSettings);
    connect(quakeHideOnFocusLossCheck_, &QCheckBox::toggled, this, emitQuakeSettings);
    connect(quakeAlwaysOnTopCheck_, &QCheckBox::toggled, this, emitQuakeSettings);
    connect(quakeShowInTaskbarCheck_, &QCheckBox::toggled, this, emitQuakeSettings);
    connect(quakeRaiseInactiveCheck_, &QCheckBox::toggled, this, emitQuakeSettings);
    connect(quakeWidthSpin_, qOverload<int>(&QSpinBox::valueChanged), this, emitQuakeSettings);
    connect(quakeHeightSpin_, qOverload<int>(&QSpinBox::valueChanged), this, emitQuakeSettings);
    connect(quakeAnimationSpin_, qOverload<int>(&QSpinBox::valueChanged), this, emitQuakeSettings);
    connect(quakeGeometryStepSpin_, qOverload<int>(&QSpinBox::valueChanged), this, emitQuakeSettings);
    connect(quakeGeometryStepUnitCombo_, qOverload<int>(&QComboBox::currentIndexChanged), this,
            [this, updateQuakeGeometryStepRange, emitQuakeSettings](int) {
        const QSignalBlocker stepBlocker(quakeGeometryStepSpin_);
        updateQuakeGeometryStepRange();
        emitQuakeSettings();
    });
    connect(quakeWidthUnitCombo_, qOverload<int>(&QComboBox::currentIndexChanged), this,
            [this, updateQuakeWidthRange, emitQuakeSettings](int) {
        updateQuakeWidthRange();
        emitQuakeSettings();
    });
    connect(quakeHeightUnitCombo_, qOverload<int>(&QComboBox::currentIndexChanged), this,
            [this, updateQuakeHeightRange, emitQuakeSettings](int) {
        updateQuakeHeightRange();
        emitQuakeSettings();
    });
    connect(quakeAlignmentCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
            this, emitQuakeSettings);
    connect(quakeMonitorCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
            this, emitQuakeSettings);

    auto *shortcutsPage = new QWidget(this);
    auto *shortcutsLayout = new QVBoxLayout(shortcutsPage);
    shortcutEditor_ = new ShortcutSettingsEditor(savedShortcuts_, shortcutsPage);
    shortcutEditor_->setObjectName(QStringLiteral("shortcutSettingsEditor"));
    shortcutsLayout->addWidget(shortcutEditor_, 1);
    auto *shortcutButtons = new QHBoxLayout;
    auto *saveShortcutsButton = new QPushButton(tr("Apply shortcuts"), shortcutsPage);
    saveShortcutsButton->setObjectName(QStringLiteral("applyShortcutsButton"));
    auto *revertShortcutsButton = new QPushButton(tr("Revert changes"), shortcutsPage);
    revertShortcutsButton->setObjectName(QStringLiteral("revertShortcutsButton"));
    shortcutButtons->addStretch(1);
    shortcutButtons->addWidget(revertShortcutsButton);
    shortcutButtons->addWidget(saveShortcutsButton);
    shortcutsLayout->addLayout(shortcutButtons);
    saveShortcutsButton->setEnabled(shortcutEditor_->isValid());
    connect(shortcutEditor_, &ShortcutSettingsEditor::validityChanged,
            saveShortcutsButton, &QPushButton::setEnabled);
    connect(saveShortcutsButton, &QPushButton::clicked, this, [this] {
        if (shortcutEditor_->isValid()) {
            emit shortcutsApplyRequested(shortcutEditor_->shortcuts());
        }
    });
    connect(revertShortcutsButton, &QPushButton::clicked, this, [this] {
        shortcutEditor_->setShortcuts(savedShortcuts_);
    });
    sections_->addTab(shortcutsPage, tr("Keyboard shortcuts"));

    auto *appearancePage = new QWidget(this);
    auto *appearanceLayout = new QVBoxLayout(appearancePage);
    auto *appearanceForm = new QFormLayout;
    auto *paddingSpin = new QSpinBox(appearancePage);
    paddingSpin->setObjectName(QStringLiteral("terminalPaddingSpin"));
    paddingSpin->setRange(0, 30);
    paddingSpin->setSuffix(tr(" px"));
    paddingSpin->setValue(terminalPadding);
    appearanceForm->addRow(tr("Terminal padding"), paddingSpin);
    resourceOverlayPositionCombo_ = new QComboBox(appearancePage);
    resourceOverlayPositionCombo_->setObjectName(QStringLiteral("resourceOverlayPositionCombo"));
    resourceOverlayPositionCombo_->addItem(tr("Top right"), 0);
    resourceOverlayPositionCombo_->addItem(tr("Top left"), 1);
    resourceOverlayPositionCombo_->addItem(tr("Bottom right"), 2);
    resourceOverlayPositionCombo_->addItem(tr("Bottom left"), 3);
    resourceOverlayPositionCombo_->setToolTip(tr("Position of the optional per-tab CPU/RAM overlay. "
        "Toggle it using the configured keyboard shortcut."));
    appearanceForm->addRow(tr("Resource overlay position"), resourceOverlayPositionCombo_);
    connect(resourceOverlayPositionCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
            this, [this](int index) {
        if (index >= 0) {
            emit resourceOverlayPositionChanged(resourceOverlayPositionCombo_->itemData(index).toInt());
        }
    });
    appearanceLayout->addLayout(appearanceForm);

    tabTitleEditor_ = new TabTitleSettingsWidget(appearancePage);
    tabTitleEditor_->setObjectName(QStringLiteral("globalTabTitleSettingsEditor"));
    tabTitleEditor_->setSettings(titleSettings);
    appearanceLayout->addWidget(tabTitleEditor_, 1);
    auto *appearanceNote = new QLabel(tr("Changes are saved automatically."), appearancePage);
    appearanceNote->setWordWrap(true);
    appearanceLayout->addWidget(appearanceNote);
    connect(paddingSpin, qOverload<int>(&QSpinBox::valueChanged),
            this, &SettingsPage::terminalPaddingChanged);
    connect(tabTitleEditor_, &TabTitleSettingsWidget::settingsChanged,
            this, &SettingsPage::tabTitleSettingsChanged);
    auto *appearanceScroll = new QScrollArea(this);
    appearanceScroll->setFrameShape(QFrame::NoFrame);
    appearanceScroll->setWidgetResizable(true);
    appearanceScroll->setWidget(appearancePage);
    sections_->addTab(appearanceScroll, tr("Appearance"));

    auto *tabsPage = new QWidget(this);
    auto *tabsLayout = new QVBoxLayout(tabsPage);
    auto *tabsForm = new QFormLayout;
    tabPositionCombo_ = new QComboBox(tabsPage);
    tabPositionCombo_->setObjectName(QStringLiteral("tabPositionCombo"));
    tabPositionCombo_->addItem(tr("Left"), static_cast<int>(QTabWidget::West));
    tabPositionCombo_->addItem(tr("Bottom"), static_cast<int>(QTabWidget::South));
    tabPositionCombo_->addItem(tr("Right"), static_cast<int>(QTabWidget::East));
    const int positionIndex = tabPositionCombo_->findData(tabPosition);
    tabPositionCombo_->setCurrentIndex(positionIndex >= 0 ? positionIndex : 0);
    tabsForm->addRow(tr("Tab position"), tabPositionCombo_);

    sideTabLayoutCombo_ = new QComboBox(tabsPage);
    sideTabLayoutCombo_->setObjectName(QStringLiteral("sideTabLayoutCombo"));
    sideTabLayoutCombo_->addItem(tr("Vertical tabs"), false);
    sideTabLayoutCombo_->addItem(tr("Horizontal buttons"), true);
    sideTabLayoutCombo_->setCurrentIndex(sideTabLayoutCombo_->findData(horizontalSideTabs));
    tabsForm->addRow(tr("Side tab layout"), sideTabLayoutCombo_);

    closeButtonModeCombo_ = new QComboBox(tabsPage);
    closeButtonModeCombo_->setObjectName(QStringLiteral("tabCloseButtonModeCombo"));
    closeButtonModeCombo_->addItem(tr("Hidden"),
        static_cast<int>(TerminalTabWidget::CloseButtonMode::Hidden));
    closeButtonModeCombo_->addItem(tr("On hover"),
        static_cast<int>(TerminalTabWidget::CloseButtonMode::OnHover));
    closeButtonModeCombo_->addItem(tr("Always"),
        static_cast<int>(TerminalTabWidget::CloseButtonMode::Always));
    const int closeIndex = closeButtonModeCombo_->findData(closeButtonMode);
    closeButtonModeCombo_->setCurrentIndex(closeIndex >= 0 ? closeIndex : 1);
    tabsForm->addRow(tr("Tab close buttons"), closeButtonModeCombo_);

    sidePanelWidthSpin_ = new QSpinBox(tabsPage);
    sidePanelWidthSpin_->setObjectName(QStringLiteral("sidePanelWidthSpin"));
    sidePanelWidthSpin_->setRange(80, 800);
    sidePanelWidthSpin_->setKeyboardTracking(true);
    sidePanelWidthSpin_->setSuffix(tr(" px"));
    sidePanelWidthSpin_->setValue(210);
    tabsForm->addRow(tr("Side panel width"), sidePanelWidthSpin_);
    titleLimitSpin_ = new QSpinBox(tabsPage);
    titleLimitSpin_->setRange(0, 256);
    titleLimitSpin_->setSpecialValueText(tr("Unlimited"));
    titleLimitSpin_->setObjectName(QStringLiteral("tabTitleCharacterLimitSpin"));
    tabsForm->addRow(tr("Maximum tab title length"), titleLimitSpin_);
    minimumTabWidthSpin_ = new QSpinBox(tabsPage);
    minimumTabWidthSpin_->setRange(80, 600);
    minimumTabWidthSpin_->setValue(80);
    minimumTabWidthSpin_->setSuffix(tr(" px"));
    minimumTabWidthSpin_->setObjectName(QStringLiteral("minimumSideTabWidthSpin"));
    tabsForm->addRow(tr("Minimum side tab width"), minimumTabWidthSpin_);
    const auto emitSizing = [this] {
        emit tabSizingChanged(titleLimitSpin_->value(), minimumTabWidthSpin_->value());
    };
    connect(titleLimitSpin_, qOverload<int>(&QSpinBox::valueChanged), this, emitSizing);
    connect(minimumTabWidthSpin_, qOverload<int>(&QSpinBox::valueChanged), this, emitSizing);
    auto *widthNote = new QLabel(tr("Side panel width is saved automatically."), tabsPage);
    widthNote->setWordWrap(true);
    tabsForm->addRow(QString(), widthNote);
    connect(sideTabLayoutCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
            this, [this](int) {
        const int position = tabPositionCombo_->currentData().toInt();
        setSideTabOptionsEnabled(position == static_cast<int>(QTabWidget::West)
                                 || position == static_cast<int>(QTabWidget::East));
    });
    connect(sidePanelWidthSpin_, qOverload<int>(&QSpinBox::valueChanged),
            this, &SettingsPage::sidePanelWidthChanged);
    tabsLayout->addLayout(tabsForm);
    tabsLayout->addStretch(1);
    connect(tabPositionCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
            this, [this](int index) {
        emit tabPositionChanged(tabPositionCombo_->itemData(index).toInt());
        const int position = tabPositionCombo_->itemData(index).toInt();
        setSideTabOptionsEnabled(position == static_cast<int>(QTabWidget::West)
                                 || position == static_cast<int>(QTabWidget::East));
    });
    connect(sideTabLayoutCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
            this, [this](int index) {
        emit sideTabLayoutChanged(sideTabLayoutCombo_->itemData(index).toBool());
    });
    connect(closeButtonModeCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
            this, [this](int index) {
        emit tabCloseButtonModeChanged(closeButtonModeCombo_->itemData(index).toInt());
    });
    sections_->addTab(tabsPage, tr("Tabs"));

    auto *generalPage = new QWidget(this);
    auto *generalLayout = new QVBoxLayout(generalPage);
    confirmMultilinePasteCheck_ = new QCheckBox(
        tr("Confirm before pasting multiple lines"), generalPage);
    confirmMultilinePasteCheck_->setObjectName(QStringLiteral("confirmMultilinePasteCheck"));
    confirmMultilinePasteCheck_->setChecked(confirmMultilinePaste);
    generalLayout->addWidget(confirmMultilinePasteCheck_);
    sessionPersistenceCheck_ = new QCheckBox(tr("Save and restore terminal session"), generalPage);
    sessionPersistenceCheck_->setObjectName(QStringLiteral("sessionPersistenceCheck"));
    sessionPersistenceCheck_->setChecked(true);
    sessionPersistenceCheck_->setToolTip(tr("When disabled, start with a new terminal and do not "
                                           "read or update the saved session. Existing tabs stay open."));
    generalLayout->addWidget(sessionPersistenceCheck_);
    connect(sessionPersistenceCheck_, &QCheckBox::toggled,
            this, &SettingsPage::sessionPersistenceChanged);
    trayEnabledCheck_ = new QCheckBox(tr("Show system tray icon"), generalPage);
    trayEnabledCheck_->setObjectName(QStringLiteral("trayEnabledCheck"));
    trayEnabledCheck_->setToolTip(tr("Click the tray icon to show or hide QakeTerm."));
    closeToTrayCheck_ = new QCheckBox(tr("Close window to tray"), generalPage);
    closeToTrayCheck_->setObjectName(QStringLiteral("closeToTrayCheck"));
    closeToTrayCheck_->setToolTip(tr("Hide instead of quitting when closing the window. "
                                     "Explicit Quit still exits after checking tab locks."));
    closeToTrayCheck_->setEnabled(false);
    generalLayout->addWidget(trayEnabledCheck_);
    generalLayout->addWidget(closeToTrayCheck_);
    const auto trayChanged = [this](bool) {
        closeToTrayCheck_->setEnabled(trayEnabledCheck_->isChecked());
        emit traySettingsChanged(trayEnabledCheck_->isChecked(), closeToTrayCheck_->isChecked());
    };
    connect(trayEnabledCheck_, &QCheckBox::toggled, this, trayChanged);
    connect(closeToTrayCheck_, &QCheckBox::toggled, this, trayChanged);
    autostartCheck_ = new QCheckBox(tr("Start QakeTerm at login"), generalPage);
    autostartCheck_->setObjectName(QStringLiteral("autostartCheck"));
    autostartCheck_->setToolTip(tr("Create or remove this user's XDG autostart entry. "
                                   "Startup follows the saved Quake mode and tray settings."));
    generalLayout->addWidget(autostartCheck_);
    connect(autostartCheck_, &QCheckBox::toggled,
            this, &SettingsPage::autostartChanged);
    generalLayout->addStretch(1);
    connect(confirmMultilinePasteCheck_, &QCheckBox::toggled,
            this, &SettingsPage::confirmMultilinePasteChanged);
    sections_->addTab(generalPage, tr("General"));

    const int currentPosition = tabPositionCombo_->currentData().toInt();
    setSideTabOptionsEnabled(currentPosition == static_cast<int>(QTabWidget::West)
                             || currentPosition == static_cast<int>(QTabWidget::East));
}

void SettingsPage::setSideTabOptionsEnabled(bool enabled)
{
    sideTabLayoutCombo_->setEnabled(enabled);
    sidePanelWidthSpin_->setEnabled(enabled && sideTabLayoutCombo_->currentData().toBool());
    if (minimumTabWidthSpin_)
        minimumTabWidthSpin_->setEnabled(enabled && sideTabLayoutCombo_->currentData().toBool());
}

void SettingsPage::setTerminalPadding(int padding)
{
    if (auto *spin = findChild<QSpinBox *>(QStringLiteral("terminalPaddingSpin"))) {
        const QSignalBlocker blocker(spin);
        spin->setValue(padding);
    }
}

void SettingsPage::setTabSizing(int titleLimit, int minimumWidth)
{
    const QSignalBlocker titleBlocker(titleLimitSpin_);
    const QSignalBlocker minimumBlocker(minimumTabWidthSpin_);
    const QSignalBlocker widthBlocker(sidePanelWidthSpin_);
    titleLimitSpin_->setValue(titleLimit);
    minimumTabWidthSpin_->setValue(minimumWidth);
    sidePanelWidthSpin_->setMinimum(minimumWidth);
}

void SettingsPage::setSidePanelWidth(int width)
{
    const int bounded = qBound(sidePanelWidthSpin_->minimum(), width, 800);
    // Do not write the same value back while the user is typing it. This
    // preserves the spin box's text and cursor during the synchronous save.
    if (sidePanelWidthSpin_->value() == bounded) {
        return;
    }
    const QSignalBlocker blocker(sidePanelWidthSpin_);
    sidePanelWidthSpin_->setValue(bounded);
}

void SettingsPage::showSection(Section section)
{
    sections_->setCurrentIndex(static_cast<int>(section));
}

void SettingsPage::markProfilesSaved(const QList<TerminalProfile> &profiles)
{
    savedProfiles_ = profiles;
}

void SettingsPage::markShortcutsSaved(const QHash<QString, QKeySequence> &shortcuts)
{
    savedShortcuts_ = shortcuts;
}

void SettingsPage::setTabTitleSettings(const TabTitleSettings &settings)
{
    tabTitleEditor_->setSettings(settings);
}

void SettingsPage::setSessionPersistenceEnabled(bool enabled)
{
    const QSignalBlocker blocker(sessionPersistenceCheck_);
    sessionPersistenceCheck_->setChecked(enabled);
}

void SettingsPage::setTraySettings(bool enabled, bool closeToTray)
{
    const QSignalBlocker enabledBlocker(trayEnabledCheck_);
    const QSignalBlocker closeBlocker(closeToTrayCheck_);
    trayEnabledCheck_->setChecked(enabled);
    closeToTrayCheck_->setChecked(closeToTray);
    closeToTrayCheck_->setEnabled(enabled);
}

void SettingsPage::setAutostartEnabled(bool enabled)
{
    const QSignalBlocker blocker(autostartCheck_);
    autostartCheck_->setChecked(enabled);
}

void SettingsPage::setResourceOverlayPosition(int position)
{
    const QSignalBlocker blocker(resourceOverlayPositionCombo_);
    const int index = resourceOverlayPositionCombo_->findData(position);
    resourceOverlayPositionCombo_->setCurrentIndex(index < 0 ? 0 : index);
}

void SettingsPage::setConfirmMultilinePasteEnabled(bool enabled)
{
    const QSignalBlocker blocker(confirmMultilinePasteCheck_);
    confirmMultilinePasteCheck_->setChecked(enabled);
}


void SettingsPage::setQuakeModeSettings(const QuakeModeSettings &settings)
{
    const QSignalBlocker enabledBlocker(quakeEnabledCheck_);
    const QSignalBlocker widthBlocker(quakeWidthSpin_);
    const QSignalBlocker widthUnitBlocker(quakeWidthUnitCombo_);
    const QSignalBlocker heightBlocker(quakeHeightSpin_);
    const QSignalBlocker heightUnitBlocker(quakeHeightUnitCombo_);
    const QSignalBlocker alignmentBlocker(quakeAlignmentCombo_);
    const QSignalBlocker monitorBlocker(quakeMonitorCombo_);
    const QSignalBlocker followBlocker(quakeFollowMouseCheck_);
    const QSignalBlocker focusLossBlocker(quakeHideOnFocusLossCheck_);
    const QSignalBlocker onTopBlocker(quakeAlwaysOnTopCheck_);
    const QSignalBlocker taskbarBlocker(quakeShowInTaskbarCheck_);
    const QSignalBlocker raiseBlocker(quakeRaiseInactiveCheck_);
    const QSignalBlocker animationBlocker(quakeAnimationSpin_);
    const QSignalBlocker stepBlocker(quakeGeometryStepSpin_);
    const QSignalBlocker stepUnitBlocker(quakeGeometryStepUnitCombo_);

    quakeEnabledCheck_->setChecked(settings.enabled);
    quakeWidthUnitCombo_->setCurrentIndex(quakeWidthUnitCombo_->findData(
        static_cast<int>(settings.widthUnit)));
    quakeHeightUnitCombo_->setCurrentIndex(quakeHeightUnitCombo_->findData(
        static_cast<int>(settings.heightUnit)));
    quakeWidthSpin_->setRange(settings.widthUnit == QuakeModeSettings::DimensionUnit::Percent
                                  ? 20 : 320,
                              settings.widthUnit == QuakeModeSettings::DimensionUnit::Percent
                                  ? 100 : 10000);
    quakeWidthSpin_->setSuffix(settings.widthUnit == QuakeModeSettings::DimensionUnit::Percent
                                   ? QStringLiteral(" %") : QStringLiteral(" px"));
    quakeHeightSpin_->setRange(settings.heightUnit == QuakeModeSettings::DimensionUnit::Percent
                                   ? 10 : 120,
                               settings.heightUnit == QuakeModeSettings::DimensionUnit::Percent
                                   ? 100 : 10000);
    quakeHeightSpin_->setSuffix(settings.heightUnit == QuakeModeSettings::DimensionUnit::Percent
                                    ? QStringLiteral(" %") : QStringLiteral(" px"));
    quakeWidthSpin_->setValue(settings.width);
    quakeHeightSpin_->setValue(settings.height);
    quakeAlignmentCombo_->setCurrentIndex(quakeAlignmentCombo_->findData(
        static_cast<int>(settings.alignment)));
    int monitorIndex = quakeMonitorCombo_->findData(settings.monitorName);
    quakeMonitorCombo_->setCurrentIndex(monitorIndex >= 0 ? monitorIndex : 0);
    quakeFollowMouseCheck_->setChecked(settings.followMouse);
    quakeHideOnFocusLossCheck_->setChecked(settings.hideOnFocusLoss);
    quakeAlwaysOnTopCheck_->setChecked(settings.alwaysOnTop);
    quakeShowInTaskbarCheck_->setChecked(settings.showInTaskbar);
    quakeRaiseInactiveCheck_->setChecked(settings.raiseInactiveOnToggle);
    quakeAnimationSpin_->setValue(settings.animationDurationMs);
    quakeGeometryStepUnitCombo_->setCurrentIndex(quakeGeometryStepUnitCombo_->findData(
        static_cast<int>(settings.geometryStepUnit)));
    quakeGeometryStepSpin_->setRange(1,
        settings.geometryStepUnit == QuakeModeSettings::DimensionUnit::Percent ? 100 : 500);
    quakeGeometryStepSpin_->setSuffix(settings.geometryStepUnit == QuakeModeSettings::DimensionUnit::Percent
                                           ? QStringLiteral(" %") : QStringLiteral(" px"));
    quakeGeometryStepSpin_->setValue(settings.geometryStep);
}

QuakeModeSettings SettingsPage::quakeModeSettings() const
{
    QuakeModeSettings settings;
    settings.enabled = quakeEnabledCheck_->isChecked();
    settings.width = quakeWidthSpin_->value();
    settings.widthUnit = static_cast<QuakeModeSettings::DimensionUnit>(
        quakeWidthUnitCombo_->currentData().toInt());
    settings.height = quakeHeightSpin_->value();
    settings.heightUnit = static_cast<QuakeModeSettings::DimensionUnit>(
        quakeHeightUnitCombo_->currentData().toInt());
    settings.alignment = static_cast<QuakeModeSettings::HorizontalAlignment>(
        quakeAlignmentCombo_->currentData().toInt());
    settings.monitorName = quakeMonitorCombo_->currentData().toString();
    settings.followMouse = quakeFollowMouseCheck_->isChecked();
    settings.hideOnFocusLoss = quakeHideOnFocusLossCheck_->isChecked();
    settings.alwaysOnTop = quakeAlwaysOnTopCheck_->isChecked();
    settings.showInTaskbar = quakeShowInTaskbarCheck_->isChecked();
    settings.raiseInactiveOnToggle = quakeRaiseInactiveCheck_->isChecked();
    settings.animationDurationMs = quakeAnimationSpin_->value();
    settings.geometryStep = quakeGeometryStepSpin_->value();
    settings.geometryStepUnit = static_cast<QuakeModeSettings::DimensionUnit>(
        quakeGeometryStepUnitCombo_->currentData().toInt());
    return settings;
}
