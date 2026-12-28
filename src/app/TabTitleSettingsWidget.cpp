#include "TabTitleSettingsWidget.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QGridLayout>
#include <QSignalBlocker>
#include <QVBoxLayout>

TabTitleSettingsWidget::TabTitleSettingsWidget(QWidget *parent)
    : QWidget(parent)
{
    sourceCombo_ = new QComboBox(this);
    sourceCombo_->addItem(tr("Working directory + foreground process"),
        static_cast<int>(TabTitleSettings::Source::WorkingDirectoryAndForegroundProcess));
    sourceCombo_->addItem(tr("Working directory + shell"),
        static_cast<int>(TabTitleSettings::Source::WorkingDirectoryAndShell));
    sourceCombo_->addItem(tr("Terminal title (OSC)"),
        static_cast<int>(TabTitleSettings::Source::TerminalTitle));
    sourceCombo_->addItem(tr("Foreground process only"),
        static_cast<int>(TabTitleSettings::Source::ForegroundProcessOnly));
    sourceCombo_->addItem(tr("Shell only"),
        static_cast<int>(TabTitleSettings::Source::ShellOnly));
    sourceCombo_->addItem(tr("Profile name"),
        static_cast<int>(TabTitleSettings::Source::ProfileName));
    sourceCombo_->addItem(tr("Hostname + working directory"),
        static_cast<int>(TabTitleSettings::Source::WorkingDirectoryAndHostname));
    sourceCombo_->addItem(tr("Hostname + foreground process"),
        static_cast<int>(TabTitleSettings::Source::ForegroundProcessAndHostname));

    pathFormatCombo_ = new QComboBox(this);
    pathFormatCombo_->addItem(tr("Home-relative (~/project)"),
        static_cast<int>(TabTitleSettings::PathFormat::HomeRelative));
    pathFormatCombo_->addItem(tr("Directory name only"),
        static_cast<int>(TabTitleSettings::PathFormat::DirectoryName));
    pathFormatCombo_->addItem(tr("Relative to home"),
        static_cast<int>(TabTitleSettings::PathFormat::RelativeToHome));
    pathFormatCombo_->addItem(tr("Absolute path"),
        static_cast<int>(TabTitleSettings::PathFormat::Absolute));

    auto *form = new QFormLayout;
    form->addRow(tr("Button text"), sourceCombo_);
    form->addRow(tr("Path format"), pathFormatCombo_);

    auto *tooltipGroup = new QGroupBox(tr("Tooltip contents"), this);
    auto *tooltipLayout = new QGridLayout(tooltipGroup);
    workingDirectoryCheck_ = new QCheckBox(tr("Full working directory"), tooltipGroup);
    foregroundProcessCheck_ = new QCheckBox(tr("Foreground process"), tooltipGroup);
    shellCheck_ = new QCheckBox(tr("Shell"), tooltipGroup);
    profileNameCheck_ = new QCheckBox(tr("Profile name"), tooltipGroup);
    hostnameCheck_ = new QCheckBox(tr("Hostname"), tooltipGroup);
    terminalTitleCheck_ = new QCheckBox(tr("Terminal title (OSC)"), tooltipGroup);
    tooltipLayout->addWidget(workingDirectoryCheck_, 0, 0);
    tooltipLayout->addWidget(foregroundProcessCheck_, 0, 1);
    tooltipLayout->addWidget(shellCheck_, 1, 0);
    tooltipLayout->addWidget(profileNameCheck_, 1, 1);
    tooltipLayout->addWidget(hostnameCheck_, 2, 0);
    tooltipLayout->addWidget(terminalTitleCheck_, 2, 1);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addLayout(form);
    layout->addWidget(tooltipGroup);
    layout->addStretch(1);

    setSettings(TabTitleSettings{});
    const auto notify = [this] { emit settingsChanged(settings()); };
    connect(sourceCombo_, &QComboBox::currentIndexChanged, this, notify);
    connect(pathFormatCombo_, &QComboBox::currentIndexChanged, this, notify);
    for (QCheckBox *check : {workingDirectoryCheck_, foregroundProcessCheck_, shellCheck_,
                            profileNameCheck_, hostnameCheck_, terminalTitleCheck_}) {
        connect(check, &QCheckBox::toggled, this, notify);
    }
}

TabTitleSettings TabTitleSettingsWidget::settings() const
{
    TabTitleSettings result;
    result.source = static_cast<TabTitleSettings::Source>(sourceCombo_->currentData().toInt());
    result.pathFormat = static_cast<TabTitleSettings::PathFormat>(
        pathFormatCombo_->currentData().toInt());
    result.tooltipFields.clear();
    if (workingDirectoryCheck_->isChecked()) {
        result.tooltipFields.append(QStringLiteral("workingDirectory"));
    }
    if (foregroundProcessCheck_->isChecked()) {
        result.tooltipFields.append(QStringLiteral("foregroundProcess"));
    }
    if (shellCheck_->isChecked()) {
        result.tooltipFields.append(QStringLiteral("shell"));
    }
    if (profileNameCheck_->isChecked()) {
        result.tooltipFields.append(QStringLiteral("profileName"));
    }
    if (hostnameCheck_->isChecked()) {
        result.tooltipFields.append(QStringLiteral("hostname"));
    }
    if (terminalTitleCheck_->isChecked()) {
        result.tooltipFields.append(QStringLiteral("terminalTitle"));
    }
    return result;
}

void TabTitleSettingsWidget::setSettings(const TabTitleSettings &settings)
{
    const QSignalBlocker widgetBlocker(this);
    const QSignalBlocker sourceBlocker(sourceCombo_);
    const QSignalBlocker pathBlocker(pathFormatCombo_);
    const int sourceIndex = sourceCombo_->findData(static_cast<int>(settings.source));
    const int pathIndex = pathFormatCombo_->findData(static_cast<int>(settings.pathFormat));
    sourceCombo_->setCurrentIndex(sourceIndex >= 0 ? sourceIndex : 0);
    pathFormatCombo_->setCurrentIndex(pathIndex >= 0 ? pathIndex : 0);
    workingDirectoryCheck_->setChecked(settings.tooltipFields.contains(
        QStringLiteral("workingDirectory")));
    foregroundProcessCheck_->setChecked(settings.tooltipFields.contains(
        QStringLiteral("foregroundProcess")));
    shellCheck_->setChecked(settings.tooltipFields.contains(QStringLiteral("shell")));
    profileNameCheck_->setChecked(settings.tooltipFields.contains(QStringLiteral("profileName")));
    hostnameCheck_->setChecked(settings.tooltipFields.contains(QStringLiteral("hostname")));
    terminalTitleCheck_->setChecked(settings.tooltipFields.contains(
        QStringLiteral("terminalTitle")));
}
