#include "ShortcutSettings.h"
#include "ShortcutSettingsDialog.h"

#include <QDialog>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QSettings>
#include <QTemporaryDir>
#include <QtTest>

class ShortcutSettingsTests final : public QObject
{
    Q_OBJECT

private slots:
    void defaultsPreserveExistingApplicationShortcuts()
    {
        const auto values = ShortcutSettings::defaults();
        QCOMPARE(values.value(QStringLiteral("newTab")),
                 QKeySequence(QStringLiteral("Ctrl+T")));
        QCOMPARE(values.value(QStringLiteral("closeCurrentTab")),
                 QKeySequence(QStringLiteral("Ctrl+Shift+W")));
        QCOMPARE(values.value(QStringLiteral("nextTab")),
                 QKeySequence(QStringLiteral("Ctrl+Tab")));
        QCOMPARE(values.value(QStringLiteral("previousTab")),
                 QKeySequence(QStringLiteral("Ctrl+Shift+Tab")));
        QCOMPARE(values.value(QStringLiteral("renameCurrentTab")),
                 QKeySequence(Qt::Key_F2));
        QCOMPARE(values.value(QStringLiteral("quitApplication")),
                 QKeySequence(QKeySequence::Quit));
        QVERIFY(values.value(QStringLiteral("manageProfiles")).isEmpty());
        QCOMPARE(values.value(QStringLiteral("toggleQuakeMode")),
                 QKeySequence(Qt::Key_F12));
        QVERIFY(values.value(QStringLiteral("toggleQuakeModeSecondary")).isEmpty());
        QCOMPARE(values.value(QStringLiteral("quakeIncreaseHeight")),
                 QKeySequence(QStringLiteral("Ctrl+Alt+Up")));
        QCOMPARE(values.value(QStringLiteral("quakeDecreaseHeight")),
                 QKeySequence(QStringLiteral("Ctrl+Alt+Down")));
        QCOMPARE(values.value(QStringLiteral("quakeIncreaseWidth")),
                 QKeySequence(QStringLiteral("Ctrl+Alt+Right")));
        QCOMPARE(values.value(QStringLiteral("quakeDecreaseWidth")),
                 QKeySequence(QStringLiteral("Ctrl+Alt+Left")));
        QCOMPARE(values.value(QStringLiteral("quakeResetGeometry")),
                 QKeySequence(QStringLiteral("Ctrl+Alt+0")));
        QCOMPARE(values.value(QStringLiteral("toggleResourceOverlay")),
                 QKeySequence(QStringLiteral("Ctrl+Shift+R")));
        QVERIFY(ShortcutSettings::validate(values));
    }

    void newResourceShortcutDoesNotOverrideExistingBinding()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        QSettings settings(directory.filePath(QStringLiteral("ui.ini")), QSettings::IniFormat);
        settings.setValue(QStringLiteral("shortcuts/newTab"), QStringLiteral("Ctrl+Shift+R"));
        const auto loaded = ShortcutSettings::load(settings);
        QCOMPARE(loaded.value(QStringLiteral("newTab")), QKeySequence(QStringLiteral("Ctrl+Shift+R")));
        QVERIFY(loaded.value(QStringLiteral("toggleResourceOverlay")).isEmpty());
        QVERIFY(ShortcutSettings::validate(loaded));
    }

    void missingSettingsUseDefaults()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        QSettings settings(directory.filePath(QStringLiteral("ui.ini")),
                           QSettings::IniFormat);
        const auto loaded = ShortcutSettings::load(settings);
        QVERIFY(loaded == ShortcutSettings::defaults());
    }

    void explicitEmptyShortcutRemainsDisabled()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        QSettings settings(directory.filePath(QStringLiteral("ui.ini")),
                           QSettings::IniFormat);
        settings.beginGroup(QStringLiteral("shortcuts"));
        settings.setValue(QStringLiteral("newTab"), QString());
        settings.endGroup();
        settings.sync();

        const auto loaded = ShortcutSettings::load(settings);
        QVERIFY(loaded.value(QStringLiteral("newTab")).isEmpty());
        QCOMPARE(loaded.value(QStringLiteral("nextTab")),
                 QKeySequence(QStringLiteral("Ctrl+Tab")));
    }

    void settingsRoundTripInPortableFormat()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        QSettings settings(directory.filePath(QStringLiteral("ui.ini")),
                           QSettings::IniFormat);
        auto values = ShortcutSettings::defaults();
        values.insert(QStringLiteral("newTab"), QKeySequence(QStringLiteral("Alt+N")));
        values.insert(QStringLiteral("nextTab"), QKeySequence(QStringLiteral("Alt+Right")));
        values.insert(QStringLiteral("previousTab"), QKeySequence(QStringLiteral("Alt+Left")));
        values.insert(QStringLiteral("manageProfiles"), QKeySequence());

        QVERIFY(ShortcutSettings::save(settings, values));
        const auto loaded = ShortcutSettings::load(settings);
        QVERIFY(loaded == values);
        QCOMPARE(settings.value(QStringLiteral("shortcuts/newTab")).toString(),
                 QStringLiteral("Alt+N"));
    }

    void duplicateAndPrefixConflictsAreRejected()
    {
        auto values = ShortcutSettings::defaults();
        values.insert(QStringLiteral("closeCurrentTab"),
                      QKeySequence(QStringLiteral("Ctrl+T")));
        QString error;
        QVERIFY(!ShortcutSettings::validate(values, &error));
        QVERIFY(error.contains(QStringLiteral("New tab")));
        QVERIFY(error.contains(QStringLiteral("Close current tab")));

        values = ShortcutSettings::defaults();
        values.insert(QStringLiteral("newTab"), QKeySequence(QStringLiteral("Ctrl+K")));
        values.insert(QStringLiteral("closeCurrentTab"),
                      QKeySequence(QStringLiteral("Ctrl+K, Ctrl+C")));
        QVERIFY(!ShortcutSettings::validate(values, &error));
        QVERIFY(!error.isEmpty());

        values.insert(QStringLiteral("newTab"),
                      QKeySequence(QStringLiteral("Ctrl+K, Ctrl+C")));
        values.insert(QStringLiteral("closeCurrentTab"), QKeySequence(QStringLiteral("Ctrl+K")));
        QVERIFY(!ShortcutSettings::validate(values, &error));
    }

    void globalShortcutMustBeSingleChord()
    {
        auto values = ShortcutSettings::defaults();
        values.insert(QStringLiteral("toggleQuakeMode"),
                      QKeySequence(QStringLiteral("Ctrl+K, Ctrl+Q")));
        QString error;
        QVERIFY(!ShortcutSettings::validate(values, &error));
        QVERIFY(error.contains(QStringLiteral("single key combination")));
    }

    void secondaryQuakeShortcutRoundTripAndValidation()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        QSettings settings(directory.filePath(QStringLiteral("ui.ini")), QSettings::IniFormat);
        auto values = ShortcutSettings::defaults();
        const QString primary = QStringLiteral("toggleQuakeMode");
        const QString secondary = QStringLiteral("toggleQuakeModeSecondary");
        values[secondary] = QKeySequence(QStringLiteral("Ctrl+Space"));
        QVERIFY(ShortcutSettings::save(settings, values));
        QVERIFY(ShortcutSettings::load(settings) == values);
        values[primary] = QKeySequence();
        QVERIFY(ShortcutSettings::save(settings, values));
        QVERIFY(ShortcutSettings::load(settings) == values);
        values[primary] = QKeySequence(Qt::Key_F12);
        values[secondary] = values[primary];
        QVERIFY(!ShortcutSettings::validate(values));
        values[secondary] = QKeySequence(QStringLiteral("Ctrl+K, Ctrl+Q"));
        QVERIFY(!ShortcutSettings::validate(values));
        settings.setValue(QStringLiteral("shortcuts/toggleQuakeMode"), QStringLiteral("F12"));
        settings.setValue(QStringLiteral("shortcuts/toggleQuakeModeSecondary"), QStringLiteral("F12"));
        const auto loaded = ShortcutSettings::load(settings);
        QCOMPARE(loaded.value(primary), QKeySequence(Qt::Key_F12));
        QVERIFY(loaded.value(secondary).isEmpty());
    }

    void emptyShortcutsDoNotConflict()
    {
        auto values = ShortcutSettings::defaults();
        values.insert(QStringLiteral("manageProfiles"), QKeySequence());
        values.insert(QStringLiteral("toggleMultilinePasteConfirmation"), QKeySequence());
        QString error;
        QVERIFY(ShortcutSettings::validate(values, &error));
        QVERIFY(error.isEmpty());
    }

    void editorCanCaptureCtrlTab()
    {
        ShortcutSettingsDialog dialog(ShortcutSettings::defaults());
        auto *editor = dialog.findChild<QKeySequenceEdit *>(
            QStringLiteral("shortcutEditor_nextTab"));
        QVERIFY(editor);
        editor->setFocus();
        QTest::keyClick(editor, Qt::Key_Tab, Qt::ControlModifier);
        QCOMPARE(editor->keySequence(), QKeySequence(QStringLiteral("Ctrl+Tab")));
    }

    void dialogRejectsConflictsAndAllowsClearing()
    {
        auto values = ShortcutSettings::defaults();
        ShortcutSettingsDialog dialog(values);
        auto *newTabEditor = dialog.findChild<QKeySequenceEdit *>(
            QStringLiteral("shortcutEditor_newTab"));
        auto *closeTabEditor = dialog.findChild<QKeySequenceEdit *>(
            QStringLiteral("shortcutEditor_closeCurrentTab"));
        auto *validation = dialog.findChild<QLabel *>(
            QStringLiteral("shortcutValidationMessage"));
        QVERIFY(newTabEditor);
        QVERIFY(closeTabEditor);
        QVERIFY(validation);

        closeTabEditor->setKeySequence(QKeySequence(QStringLiteral("Ctrl+T")));
        QVERIFY(!validation->text().isEmpty());
        dialog.accept();
        QCOMPARE(dialog.result(), 0);

        closeTabEditor->setKeySequence(QKeySequence());
        QVERIFY(validation->text().isEmpty());
        dialog.accept();
        QCOMPARE(dialog.result(), static_cast<int>(QDialog::Accepted));
        QVERIFY(dialog.shortcuts().value(QStringLiteral("closeCurrentTab")).isEmpty());
    }
};

QTEST_MAIN(ShortcutSettingsTests)

#include "tst_shortcut_settings.moc"
