#include "SettingsPage.h"

#include "TerminalTabWidget.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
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

QWidget *makeDescriptionPage(const QString &description, QWidget *parent)
{
    auto *page = new QWidget(parent);
    auto *layout = new QVBoxLayout(page);
    auto *label = new QLabel(description, page);
    label->setWordWrap(true);
    layout->addWidget(label);
    layout->addStretch(1);
    return page;
}

} // namespace

SettingsPage::SettingsPage(int tabPosition,
                           bool horizontalSideTabs,
                           int closeButtonMode,
                           bool confirmMultilinePaste,
                           int terminalPadding,
                           QWidget *parent,
                           const QuakeModeSettings &quakeSettings,
                           const QStringList &monitorNames)
    : QWidget(parent)
{
    auto *mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(0, 0, 0, 0);

    sections_ = new SettingsSectionsTabWidget(this);
    sections_->setObjectName(QStringLiteral("settingsSections"));
    mainLayout->addWidget(sections_);

    auto *profilesPage = makeDescriptionPage(
        tr("Manage terminal profiles used when creating new tabs. Existing terminals can "
           "switch their appearance and scrollback without restarting their shell."), this);
    auto *profilesLayout = qobject_cast<QVBoxLayout *>(profilesPage->layout());
    auto *manageProfilesButton = new QPushButton(tr("Manage profiles..."), profilesPage);
    manageProfilesButton->setObjectName(QStringLiteral("manageProfilesButton"));
    profilesLayout->insertWidget(1, manageProfilesButton);
    connect(manageProfilesButton, &QPushButton::clicked,
            this, &SettingsPage::manageProfilesRequested);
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

    auto *shortcutsPage = makeDescriptionPage(
        tr("Configure application shortcuts. Window shortcuts remain available while a "
           "terminal widget has keyboard focus."), this);
    auto *shortcutsLayout = qobject_cast<QVBoxLayout *>(shortcutsPage->layout());
    auto *editShortcutsButton = new QPushButton(tr("Edit keyboard shortcuts..."), shortcutsPage);
    editShortcutsButton->setObjectName(QStringLiteral("editKeyboardShortcutsButton"));
    shortcutsLayout->insertWidget(1, editShortcutsButton);
    connect(editShortcutsButton, &QPushButton::clicked,
            this, &SettingsPage::editKeyboardShortcutsRequested);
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
    appearanceLayout->addLayout(appearanceForm);

    auto *tabTitleButton = new QPushButton(tr("Tab title settings..."), appearancePage);
    tabTitleButton->setObjectName(QStringLiteral("tabTitleSettingsButton"));
    appearanceLayout->addWidget(tabTitleButton);
    appearanceLayout->addStretch(1);
    connect(paddingSpin, qOverload<int>(&QSpinBox::valueChanged),
            this, &SettingsPage::terminalPaddingChanged);
    connect(tabTitleButton, &QPushButton::clicked,
            this, &SettingsPage::editTabTitleSettingsRequested);
    sections_->addTab(appearancePage, tr("Appearance"));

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
    sidePanelWidthSpin_->setSuffix(tr(" px"));
    sidePanelWidthSpin_->setValue(210);
    tabsForm->addRow(tr("Side panel width"), sidePanelWidthSpin_);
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
}

void SettingsPage::setTerminalPadding(int padding)
{
    if (auto *spin = findChild<QSpinBox *>(QStringLiteral("terminalPaddingSpin"))) {
        const QSignalBlocker blocker(spin);
        spin->setValue(padding);
    }
}

void SettingsPage::setSidePanelWidth(int width)
{
    const QSignalBlocker blocker(sidePanelWidthSpin_);
    sidePanelWidthSpin_->setValue(qBound(80, width, 800));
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
    settings.animationDurationMs = quakeAnimationSpin_->value();
    settings.geometryStep = quakeGeometryStepSpin_->value();
    settings.geometryStepUnit = static_cast<QuakeModeSettings::DimensionUnit>(
        quakeGeometryStepUnitCombo_->currentData().toInt());
    return settings;
}
