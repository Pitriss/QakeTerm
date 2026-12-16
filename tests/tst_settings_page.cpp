#include "SettingsPage.h"
#include "TerminalTabWidget.h"
#include "ProfileDialog.h"
#include "ShortcutSettingsDialog.h"
#include "TabTitleSettingsWidget.h"

#include <QCheckBox>
#include <QComboBox>
#include <QPushButton>
#include <QKeySequenceEdit>
#include <QLineEdit>
#include <QListWidget>
#include <QStandardPaths>
#include <QSignalSpy>
#include <QSpinBox>
#include <QTabWidget>
#include <QtTest>

class SettingsPageTests final : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
    }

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

    void sessionPersistenceCanBeDisabledAndRestored()
    {
        SettingsPage page(static_cast<int>(QTabWidget::West), false,
                          static_cast<int>(TerminalTabWidget::CloseButtonMode::OnHover),
                          true, 6);
        auto *check = page.findChild<QCheckBox *>(QStringLiteral("sessionPersistenceCheck"));
        QVERIFY(check);
        QVERIFY(check->isChecked());
        QSignalSpy spy(&page, &SettingsPage::sessionPersistenceChanged);
        check->setChecked(false);
        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.takeFirst().at(0).toBool(), false);
        page.setSessionPersistenceEnabled(true);
        QVERIFY(check->isChecked());
        QCOMPARE(spy.count(), 0);
    }

    void trayPreferencesEmitAndRestoreWithoutFeedback()
    {
        SettingsPage page(static_cast<int>(QTabWidget::West), false,
                          static_cast<int>(TerminalTabWidget::CloseButtonMode::OnHover),
                          true, 6);
        auto *enabled = page.findChild<QCheckBox *>(QStringLiteral("trayEnabledCheck"));
        auto *close = page.findChild<QCheckBox *>(QStringLiteral("closeToTrayCheck"));
        QVERIFY(enabled && close);
        QVERIFY(!enabled->isChecked());
        QVERIFY(!close->isChecked());
        QVERIFY(!close->isEnabled());
        QSignalSpy spy(&page, &SettingsPage::traySettingsChanged);
        enabled->setChecked(true);
        QVERIFY(close->isEnabled());
        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.first().at(0).toBool(), true);
        QCOMPARE(spy.takeFirst().at(1).toBool(), false);
        close->setChecked(true);
        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.first().at(0).toBool(), true);
        QCOMPARE(spy.takeFirst().at(1).toBool(), true);
        enabled->setChecked(false);
        QVERIFY(!close->isEnabled());
        QVERIFY(close->isChecked());
        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.first().at(0).toBool(), false);
        QCOMPARE(spy.takeFirst().at(1).toBool(), true);
        page.setTraySettings(true, false);
        QVERIFY(enabled->isChecked());
        QVERIFY(close->isEnabled());
        QVERIFY(!close->isChecked());
        QCOMPARE(spy.count(), 0);
    }

    void resourceOverlayPositionEmitsAndRestores()
    {
        SettingsPage page(static_cast<int>(QTabWidget::West), true,
                          static_cast<int>(TerminalTabWidget::CloseButtonMode::OnHover),
                          true, 6);
        auto *position = page.findChild<QComboBox *>(QStringLiteral("resourceOverlayPositionCombo"));
        QVERIFY(position);
        QCOMPARE(position->count(), 4);
        QCOMPARE(position->currentData().toInt(), 0);
        QSignalSpy spy(&page, &SettingsPage::resourceOverlayPositionChanged);
        position->setCurrentIndex(position->findData(2));
        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.takeFirst().at(0).toInt(), 2);
        page.setResourceOverlayPosition(3);
        QCOMPARE(position->currentData().toInt(), 3);
        QCOMPARE(spy.count(), 0);
    }

    void sidePanelWidthControlEmitsAndRestores()
    {
        SettingsPage page(static_cast<int>(QTabWidget::West), true,
                          static_cast<int>(TerminalTabWidget::CloseButtonMode::OnHover),
                          true, 6);
        QSignalSpy widthSpy(&page, &SettingsPage::sidePanelWidthChanged);
        auto *width = page.findChild<QSpinBox *>(QStringLiteral("sidePanelWidthSpin"));
        QVERIFY(width);
        QCOMPARE(width->minimum(), 80);
        QCOMPARE(width->maximum(), 800);

        width->setValue(360);
        QCOMPARE(widthSpy.count(), 1);
        QCOMPARE(widthSpy.takeFirst().at(0).toInt(), 360);

        page.setSidePanelWidth(425);
        QCOMPARE(width->value(), 425);
        QCOMPARE(widthSpy.count(), 0);

        // The MainWindow saves and echoes the setting synchronously. Typing
        // must still complete without Enter or an explicit Apply button.
        connect(&page, &SettingsPage::sidePanelWidthChanged,
                &page, &SettingsPage::setSidePanelWidth);
        page.showSection(SettingsPage::Section::Tabs);
        page.show();
        auto *line = width->findChild<QLineEdit *>();
        QVERIFY(line);
        line->setFocus();
        line->selectAll();
        QTest::keyClicks(line, QStringLiteral("360"));
        QCOMPARE(width->value(), 360);
        QVERIFY(widthSpy.count() >= 1);
        QCOMPARE(widthSpy.last().at(0).toInt(), 360);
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
        auto *hideOnFocusLoss = page.findChild<QCheckBox *>(
            QStringLiteral("quakeHideOnFocusLossCheck"));
        QVERIFY(hideOnFocusLoss);
        QVERIFY(!hideOnFocusLoss->isChecked());
        auto *step = page.findChild<QSpinBox *>(QStringLiteral("quakeGeometryStepSpin"));
        auto *stepUnit = page.findChild<QComboBox *>(
            QStringLiteral("quakeGeometryStepUnitCombo"));
        QVERIFY(enabled && width && followMouse && step && stepUnit);
        enabled->setChecked(true);
        QCOMPARE(quakeSpy.count(), 1);
        QCOMPARE(qvariant_cast<QuakeModeSettings>(quakeSpy.takeFirst().at(0)).enabled, true);
        width->setValue(80);
        QCOMPARE(quakeSpy.count(), 1);
        QuakeModeSettings updated = qvariant_cast<QuakeModeSettings>(quakeSpy.takeFirst().at(0));
        QCOMPARE(updated.width, 80);

        stepUnit->setCurrentIndex(stepUnit->findData(
            static_cast<int>(QuakeModeSettings::DimensionUnit::Percent)));
        QCOMPARE(quakeSpy.count(), 1);
        updated = qvariant_cast<QuakeModeSettings>(quakeSpy.takeFirst().at(0));
        QCOMPARE(updated.geometryStepUnit, QuakeModeSettings::DimensionUnit::Percent);
        QCOMPARE(step->suffix(), QStringLiteral(" %"));
        step->setValue(7);
        QCOMPARE(quakeSpy.count(), 1);
        updated = qvariant_cast<QuakeModeSettings>(quakeSpy.takeFirst().at(0));
        QCOMPARE(updated.geometryStep, 7);

        followMouse->setChecked(true);
        QCOMPARE(quakeSpy.count(), 1);
        updated = qvariant_cast<QuakeModeSettings>(quakeSpy.takeFirst().at(0));
        QVERIFY(updated.followMouse);
        hideOnFocusLoss->setChecked(true);
        QCOMPARE(quakeSpy.count(), 1);
        updated = qvariant_cast<QuakeModeSettings>(quakeSpy.takeFirst().at(0));
        QVERIFY(updated.hideOnFocusLoss);

        updated.height = 65;
        updated.animationDurationMs = 250;
        page.setQuakeModeSettings(updated);
        QCOMPARE(page.quakeModeSettings().height, 65);
        QVERIFY(page.quakeModeSettings().hideOnFocusLoss);
        QCOMPARE(quakeSpy.count(), 0);
        QCOMPARE(page.quakeModeSettings().animationDurationMs, 250);
        QCOMPARE(page.quakeModeSettings().geometryStep, 7);
        QCOMPARE(page.quakeModeSettings().geometryStepUnit,
                 QuakeModeSettings::DimensionUnit::Percent);
    }

    void editorsAreEmbeddedAndSaveOrRevert()
    {
        TerminalProfile original = TerminalProfile::defaultProfile();
        original.name = QStringLiteral("Original profile");
        SettingsPage page(static_cast<int>(QTabWidget::West), true,
                          static_cast<int>(TerminalTabWidget::CloseButtonMode::OnHover),
                          true, 6, nullptr, {}, {}, {original});
        QVERIFY(!page.findChild<QPushButton *>(QStringLiteral("manageProfilesButton")));
        QVERIFY(!page.findChild<QPushButton *>(QStringLiteral("editKeyboardShortcutsButton")));
        QVERIFY(!page.findChild<QPushButton *>(QStringLiteral("tabTitleSettingsButton")));
        auto *profileEditor = page.findChild<ProfileEditor *>();
        auto *shortcutEditor = page.findChild<ShortcutSettingsEditor *>();
        auto *appearanceEditor = page.findChild<TabTitleSettingsWidget *>(
            QStringLiteral("globalTabTitleSettingsEditor"));
        QVERIFY(profileEditor && shortcutEditor && appearanceEditor);
        QVERIFY(!profileEditor->isWindow());
        QVERIFY(!shortcutEditor->isWindow());

        auto *name = profileEditor->findChild<QLineEdit *>(QStringLiteral("profileNameEdit"));
        auto *applyProfiles = page.findChild<QPushButton *>(QStringLiteral("applyProfilesButton"));
        auto *revertProfiles = page.findChild<QPushButton *>(QStringLiteral("revertProfilesButton"));
        QVERIFY(name && applyProfiles && revertProfiles);
        QList<TerminalProfile> appliedProfiles;
        connect(&page, &SettingsPage::profilesApplyRequested, &page,
                [&](const QList<TerminalProfile> &profiles) {
            appliedProfiles = profiles;
            page.markProfilesSaved(profiles);
        });
        QCOMPARE(name->text(), original.name);
        name->setText(QStringLiteral("Saved profile"));
        applyProfiles->click();
        QCOMPARE(appliedProfiles.size(), 1);
        QCOMPARE(appliedProfiles.first().name, QStringLiteral("Saved profile"));
        name->setText(QStringLiteral("Unsaved"));
        revertProfiles->click();
        QCOMPARE(name->text(), QStringLiteral("Saved profile"));
        name->clear();
        QList<TerminalProfile> invalidProfiles;
        QString error;
        QVERIFY(!profileEditor->collectProfiles(invalidProfiles, &error));
        QVERIFY(!error.isEmpty());
        revertProfiles->click();

        auto *applyShortcuts = page.findChild<QPushButton *>(QStringLiteral("applyShortcutsButton"));
        auto *revertShortcuts = page.findChild<QPushButton *>(QStringLiteral("revertShortcutsButton"));
        auto *closeEditor = shortcutEditor->findChild<QKeySequenceEdit *>(
            QStringLiteral("shortcutEditor_closeCurrentTab"));
        QVERIFY(applyShortcuts && revertShortcuts && closeEditor);
        QHash<QString, QKeySequence> appliedShortcuts;
        connect(&page, &SettingsPage::shortcutsApplyRequested, &page,
                [&](const QHash<QString, QKeySequence> &shortcuts) {
            appliedShortcuts = shortcuts;
            page.markShortcutsSaved(shortcuts);
        });
        closeEditor->setKeySequence(QKeySequence(QStringLiteral("Ctrl+T")));
        QVERIFY(!applyShortcuts->isEnabled());
        closeEditor->setKeySequence(QKeySequence(QStringLiteral("Alt+W")));
        QVERIFY(applyShortcuts->isEnabled());
        applyShortcuts->click();
        QCOMPARE(appliedShortcuts.value(QStringLiteral("closeCurrentTab")),
                 QKeySequence(QStringLiteral("Alt+W")));
        closeEditor->clear();
        revertShortcuts->click();
        QCOMPARE(closeEditor->keySequence(), QKeySequence(QStringLiteral("Alt+W")));

        int titleChanges = 0;
        connect(&page, &SettingsPage::tabTitleSettingsChanged, &page,
                [&](const TabTitleSettings &) { ++titleChanges; });
        const auto controls = appearanceEditor->findChildren<QCheckBox *>();
        QVERIFY(!controls.isEmpty());
        controls.first()->setChecked(!controls.first()->isChecked());
        QCOMPARE(titleChanges, 1);
        page.setTabTitleSettings(TabTitleSettings{});
        QCOMPARE(titleChanges, 1);
    }
    void autostartPreferenceEmitsAndRestoresWithoutFeedback()
    {
        SettingsPage page(static_cast<int>(QTabWidget::West), false,
                          static_cast<int>(TerminalTabWidget::CloseButtonMode::OnHover),
                          true, 6);
        auto *check = page.findChild<QCheckBox *>(QStringLiteral("autostartCheck"));
        QVERIFY(check);
        QVERIFY(!check->isChecked());
        QSignalSpy spy(&page, &SettingsPage::autostartChanged);
        check->setChecked(true);
        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.takeFirst().at(0).toBool(), true);
        page.setAutostartEnabled(false);
        QVERIFY(!check->isChecked());
        QCOMPARE(spy.count(), 0);
    }
};

QTEST_MAIN(SettingsPageTests)

#include "tst_settings_page.moc"
