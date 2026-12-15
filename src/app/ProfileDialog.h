#pragma once

#include "../config/TerminalProfile.h"
#include "TabTitleSettingsWidget.h"

#include <QDialog>
#include <QList>

class ColorSchemePreview;
class QCheckBox;
class QComboBox;
class QFontComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;

class ProfileEditor final : public QWidget
{
    Q_OBJECT

public:
    explicit ProfileEditor(QList<TerminalProfile> profiles, QWidget *parent = nullptr);
    QList<TerminalProfile> profiles() const;
    void setProfiles(const QList<TerminalProfile> &profiles);
    bool collectProfiles(QList<TerminalProfile> &profiles, QString *error = nullptr);

private slots:
    void handleProfileSelection(int row);
    void addProfile();
    void removeProfile();
    void importColorScheme();
    void browseBackgroundImage();
    void clearBackgroundImage();

private:
    bool saveCurrentProfile();
    void loadProfile(int row);
    void updateHistoryControls();
    void updateFontPreview();
    void refreshColorSchemeChoices(const QString &preferredReference = {});
    void updateColorSchemePreview();
    void updateBackgroundImagePreview();
    QString currentColorSchemeReference() const;

    QList<TerminalProfile> profiles_;
    QListWidget *profileList_ = nullptr;
    QLineEdit *nameEdit_ = nullptr;
    QLineEdit *shellEdit_ = nullptr;
    QLineEdit *argumentsEdit_ = nullptr;
    QLineEdit *workingDirectoryEdit_ = nullptr;
    QPlainTextEdit *environmentEdit_ = nullptr;
    QComboBox *colorSchemeCombo_ = nullptr;
    QPushButton *importColorSchemeButton_ = nullptr;
    ColorSchemePreview *colorSchemePreview_ = nullptr;
    QLineEdit *backgroundImagePathEdit_ = nullptr;
    QComboBox *backgroundImageModeCombo_ = nullptr;
    QLabel *backgroundImagePreviewLabel_ = nullptr;
    QFontComboBox *fontFamilyCombo_ = nullptr;
    QLabel *fontPreviewLabel_ = nullptr;
    QSpinBox *fontSizeSpin_ = nullptr;
    QComboBox *historyModeCombo_ = nullptr;
    QSpinBox *historyLinesSpin_ = nullptr;
    QCheckBox *inheritGlobalTabTitleSettingsCheck_ = nullptr;
    TabTitleSettingsWidget *tabTitleSettingsWidget_ = nullptr;
    int currentProfileIndex_ = -1;
};

// Compatibility wrapper; application settings embed ProfileEditor directly.
class ProfileDialog final : public QDialog
{
    Q_OBJECT

public:
    explicit ProfileDialog(QList<TerminalProfile> profiles, QWidget *parent = nullptr);
    QList<TerminalProfile> profiles() const;
    void accept() override;

private:
    ProfileEditor *editor_ = nullptr;
};
