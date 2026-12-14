#include "SettingsPage.h"
#include "TerminalTabWidget.h"

#include <QCheckBox>
#include <QComboBox>
#include <QPushButton>
#include <QSignalSpy>
#include <QSpinBox>
#include <QTabWidget>
#include <QtTest>

class SettingsPageTests final : public QObject
{
    Q_OBJECT

private slots:
    void exposesSettingsSections()
    {
        SettingsPage page(static_cast<int>(QTabWidget::West), true,
                          static_cast<int>(TerminalTabWidget::CloseButtonMode::OnHover),
                          true, 6);
        QTabWidget *sections = page.findChild<QTabWidget *>(QStringLiteral("settingsSections"));
        QVERIFY(sections);
        QCOMPARE(sections->count(), 6);
        QCOMPARE(sections->tabText(0), QStringLiteral("Profiles"));
        QCOMPARE(sections->tabText(1), QStringLiteral("Quake mode"));
        QCOMPARE(sections->tabText(2), QStringLiteral("Keyboard shortcuts"));
        QCOMPARE(sections->tabText(3), QStringLiteral("Appearance"));
        QCOMPARE(sections->tabText(4), QStringLiteral("Tabs"));
        QCOMPARE(sections->tabText(5), QStringLiteral("General"));
    }

    void settingsControlsEmitChanges()
    {
        SettingsPage page(static_cast<int>(QTabWidget::West), false,
                          static_cast<int>(TerminalTabWidget::CloseButtonMode::OnHover),
                          true, 6);
        QSignalSpy positionSpy(&page, &SettingsPage::tabPositionChanged);
        QSignalSpy layoutSpy(&page, &SettingsPage::sideTabLayoutChanged);
        QSignalSpy closeModeSpy(&page, &SettingsPage::tabCloseButtonModeChanged);
        QSignalSpy pasteSpy(&page, &SettingsPage::confirmMultilinePasteChanged);
        QSignalSpy paddingSpy(&page, &SettingsPage::terminalPaddingChanged);

        auto *position = page.findChild<QComboBox *>(QStringLiteral("tabPositionCombo"));
        auto *layout = page.findChild<QComboBox *>(QStringLiteral("sideTabLayoutCombo"));
        auto *closeMode = page.findChild<QComboBox *>(QStringLiteral("tabCloseButtonModeCombo"));
        auto *paste = page.findChild<QCheckBox *>(QStringLiteral("confirmMultilinePasteCheck"));
        auto *padding = page.findChild<QSpinBox *>(QStringLiteral("terminalPaddingSpin"));
        QVERIFY(position && layout && closeMode && paste && padding);

        position->setCurrentIndex(position->findData(static_cast<int>(QTabWidget::East)));
        QCOMPARE(positionSpy.count(), 1);
        QCOMPARE(positionSpy.takeFirst().at(0).toInt(), static_cast<int>(QTabWidget::East));
        layout->setCurrentIndex(layout->findData(true));
        QCOMPARE(layoutSpy.count(), 1);
        QCOMPARE(layoutSpy.takeFirst().at(0).toBool(), true);
        closeMode->setCurrentIndex(closeMode->findData(
            static_cast<int>(TerminalTabWidget::CloseButtonMode::Always)));
        QCOMPARE(closeModeSpy.count(), 1);
        QCOMPARE(closeModeSpy.takeFirst().at(0).toInt(),
                 static_cast<int>(TerminalTabWidget::CloseButtonMode::Always));
        paste->setChecked(false);
        QCOMPARE(pasteSpy.count(), 1);
        QCOMPARE(pasteSpy.takeFirst().at(0).toBool(), false);
        padding->setValue(12);
        QCOMPARE(paddingSpy.count(), 1);
        QCOMPARE(paddingSpy.takeFirst().at(0).toInt(), 12);
    }

    void quakeSettingsControlsEmitAndRestoreValues()
    {
        qRegisterMetaType<QuakeModeSettings>();
        SettingsPage page(static_cast<int>(QTabWidget::West), false,
                          static_cast<int>(TerminalTabWidget::CloseButtonMode::OnHover),
                          true, 6);
        QSignalSpy quakeSpy(&page, &SettingsPage::quakeModeSettingsChanged);
        auto *enabled = page.findChild<QCheckBox *>(QStringLiteral("quakeEnabledCheck"));
        auto *width = page.findChild<QSpinBox *>(QStringLiteral("quakeWidthSpin"));
        auto *followMouse = page.findChild<QCheckBox *>(QStringLiteral("quakeFollowMouseCheck"));
        QVERIFY(enabled && width && followMouse);
        enabled->setChecked(true);
        QCOMPARE(quakeSpy.count(), 1);
        QCOMPARE(qvariant_cast<QuakeModeSettings>(quakeSpy.takeFirst().at(0)).enabled, true);
        width->setValue(80);
        QCOMPARE(quakeSpy.count(), 1);
        QuakeModeSettings updated = qvariant_cast<QuakeModeSettings>(quakeSpy.takeFirst().at(0));
        QCOMPARE(updated.width, 80);
        followMouse->setChecked(true);
        QCOMPARE(quakeSpy.count(), 1);
        updated = qvariant_cast<QuakeModeSettings>(quakeSpy.takeFirst().at(0));
        QVERIFY(updated.followMouse);

        updated.height = 65;
        updated.animationDurationMs = 250;
        page.setQuakeModeSettings(updated);
        QCOMPARE(page.quakeModeSettings().height, 65);
        QCOMPARE(page.quakeModeSettings().animationDurationMs, 250);
    }

    void settingsActionsAreExposed()
    {
        SettingsPage page(static_cast<int>(QTabWidget::West), false,
                          static_cast<int>(TerminalTabWidget::CloseButtonMode::OnHover),
                          true, 6);
        QSignalSpy profilesSpy(&page, &SettingsPage::manageProfilesRequested);
        QSignalSpy shortcutsSpy(&page, &SettingsPage::editKeyboardShortcutsRequested);
        QSignalSpy appearanceSpy(&page, &SettingsPage::editTabTitleSettingsRequested);

        auto *profiles = page.findChild<QPushButton *>(QStringLiteral("manageProfilesButton"));
        auto *shortcuts = page.findChild<QPushButton *>(
            QStringLiteral("editKeyboardShortcutsButton"));
        auto *appearance = page.findChild<QPushButton *>(
            QStringLiteral("tabTitleSettingsButton"));
        QVERIFY(profiles && shortcuts && appearance);

        profiles->click();
        shortcuts->click();
        appearance->click();
        QCOMPARE(profilesSpy.count(), 1);
        QCOMPARE(shortcutsSpy.count(), 1);
        QCOMPARE(appearanceSpy.count(), 1);
    }
};

QTEST_MAIN(SettingsPageTests)

#include "tst_settings_page.moc"
