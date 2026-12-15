#pragma once

#include "../config/TabTitleSettings.h"

#include <QWidget>

class QCheckBox;
class QComboBox;

class TabTitleSettingsWidget final : public QWidget
{
    Q_OBJECT

public:
    explicit TabTitleSettingsWidget(QWidget *parent = nullptr);

    TabTitleSettings settings() const;
    void setSettings(const TabTitleSettings &settings);

signals:
    void settingsChanged(const TabTitleSettings &settings);

private:
    QComboBox *sourceCombo_ = nullptr;
    QComboBox *pathFormatCombo_ = nullptr;
    QCheckBox *workingDirectoryCheck_ = nullptr;
    QCheckBox *foregroundProcessCheck_ = nullptr;
    QCheckBox *shellCheck_ = nullptr;
    QCheckBox *profileNameCheck_ = nullptr;
    QCheckBox *hostnameCheck_ = nullptr;
    QCheckBox *terminalTitleCheck_ = nullptr;
};
