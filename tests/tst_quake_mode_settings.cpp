#include "QuakeModeSettings.h"

#include <QSettings>
#include <QTemporaryDir>
#include <QtTest>

class QuakeModeSettingsTests final : public QObject
{
    Q_OBJECT

private slots:
    void defaultsAreValid()
    {
        const QuakeModeSettings settings = QuakeModeSettings::defaults();
        QVERIFY(settings.isValid());
        QVERIFY(!settings.enabled);
        QVERIFY(!settings.hideOnFocusLoss);
        QVERIFY(!settings.showInTaskbar);
        QVERIFY(settings.raiseInactiveOnToggle);
        QCOMPARE(settings.width, 100);
        QCOMPARE(settings.widthUnit, QuakeModeSettings::DimensionUnit::Percent);
        QCOMPARE(settings.height, 50);
        QCOMPARE(settings.heightUnit, QuakeModeSettings::DimensionUnit::Percent);
        QCOMPARE(settings.animationDurationMs, 180);
        QCOMPARE(settings.geometryStep, 40);
        QCOMPARE(settings.geometryStepUnit, QuakeModeSettings::DimensionUnit::Pixels);
    }

    void toggleRaisesInactiveBeforeHiding()
    {
        QuakeModeSettings settings;
        QVERIFY(!settings.shouldHideOnToggle(false, false, false));
        QVERIFY(!settings.shouldHideOnToggle(true, false, false));
        QVERIFY(settings.shouldHideOnToggle(true, true, false));
        QVERIFY(!settings.shouldHideOnToggle(true, false, true));
        settings.raiseInactiveOnToggle = false;
        QVERIFY(settings.shouldHideOnToggle(true, false, false));
        QVERIFY(!settings.shouldHideOnToggle(false, false, false));
        QVERIFY(!settings.shouldHideOnToggle(true, false, true));
    }

    void rejectsOutOfRangeValues()
    {
        QuakeModeSettings settings;
        QString error;
        settings.width = 19;
        QVERIFY(!settings.isValid(&error));
        QVERIFY(!error.isEmpty());

        settings = QuakeModeSettings::defaults();
        settings.animationDurationMs = 1001;
        QVERIFY(!settings.isValid());

        settings = QuakeModeSettings::defaults();
        settings.geometryStep = 0;
        QVERIFY(!settings.isValid());

        settings = QuakeModeSettings::defaults();
        settings.geometryStep = 101;
        settings.geometryStepUnit = QuakeModeSettings::DimensionUnit::Percent;
        QVERIFY(!settings.isValid());
    }

    void computesPercentAndPixelGeometry()
    {
        QuakeModeSettings settings;
        const QRect display(1920, 0, 1080, 1920);
        QCOMPARE(settings.geometryForDisplay(display), QRect(1920, 0, 1080, 960));

        settings.width = 700;
        settings.widthUnit = QuakeModeSettings::DimensionUnit::Pixels;
        settings.height = 600;
        settings.heightUnit = QuakeModeSettings::DimensionUnit::Pixels;
        settings.alignment = QuakeModeSettings::HorizontalAlignment::Right;
        QCOMPARE(settings.geometryForDisplay(display), QRect(2300, 0, 700, 600));

        settings.alignment = QuakeModeSettings::HorizontalAlignment::Left;
        QCOMPARE(settings.geometryForDisplay(display), QRect(1920, 0, 700, 600));
    }

    void geometryForDisplayUsesAvailableArea()
    {
        QuakeModeSettings settings;
        settings.width = 100;
        settings.height = 100;
        const QRect availableArea(0, 32, 1920, 1048);
        QCOMPARE(settings.geometryForDisplay(availableArea), availableArea);
    }

    void geometryShortcutStepUsesSelectedUnit()
    {
        QuakeModeSettings settings;
        settings.geometryStep = 5;
        settings.geometryStepUnit = QuakeModeSettings::DimensionUnit::Percent;
        QCOMPARE(settings.geometryStepPixelsForDisplay(1920), 96);
        QCOMPARE(settings.geometryStepPixelsForDisplay(1080), 54);
        QCOMPARE(settings.geometryStepPixelsForDisplay(0), 0);

        settings.geometryStep = 40;
        settings.geometryStepUnit = QuakeModeSettings::DimensionUnit::Pixels;
        QCOMPARE(settings.geometryStepPixelsForDisplay(1920), 40);
    }

    void loadsLegacyPixelStepSetting()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        QSettings output(directory.filePath(QStringLiteral("ui.ini")), QSettings::IniFormat);
        output.setValue(QStringLiteral("quake/geometryStepPx"), 55);
        output.sync();

        QSettings input(directory.filePath(QStringLiteral("ui.ini")), QSettings::IniFormat);
        const QuakeModeSettings settings = QuakeModeSettings::load(input);
        QCOMPARE(settings.geometryStep, 55);
        QCOMPARE(settings.geometryStepUnit, QuakeModeSettings::DimensionUnit::Pixels);
    }

    void focusLossDefaultsOffForExistingConfiguration()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        QSettings settings(directory.filePath(QStringLiteral("ui.ini")), QSettings::IniFormat);
        settings.setValue(QStringLiteral("quake/enabled"), true);
        settings.sync();
        QVERIFY(!QuakeModeSettings::load(settings).hideOnFocusLoss);
    }

    void fullPercentUsesEntireAvailableArea()
    {
        QuakeModeSettings settings;
        settings.width = 100;
        settings.height = 100;
        settings.widthUnit = QuakeModeSettings::DimensionUnit::Percent;
        settings.heightUnit = QuakeModeSettings::DimensionUnit::Percent;
        const QRect landscapeWorkArea(0, 840, 1920, 1012);
        QCOMPARE(settings.geometryForDisplay(landscapeWorkArea), landscapeWorkArea);
        const QRect portraitWorkArea(1920, 0, 1080, 1920);
        QCOMPARE(settings.geometryForDisplay(portraitWorkArea), portraitWorkArea);
    }

    void persistsAllSettings()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.filePath(QStringLiteral("ui.ini"));
        QSettings output(path, QSettings::IniFormat);

        QuakeModeSettings expected;
        expected.enabled = true;
        expected.width = 1440;
        expected.widthUnit = QuakeModeSettings::DimensionUnit::Pixels;
        expected.height = 60;
        expected.heightUnit = QuakeModeSettings::DimensionUnit::Percent;
        expected.alignment = QuakeModeSettings::HorizontalAlignment::Right;
        expected.monitorName = QStringLiteral("DP-2-3-3");
        expected.followMouse = true;
        expected.hideOnFocusLoss = true;
        expected.showInTaskbar = true;
        expected.raiseInactiveOnToggle = false;
        expected.animationDurationMs = 325;
        expected.geometryStep = 5;
        expected.geometryStepUnit = QuakeModeSettings::DimensionUnit::Percent;
        QVERIFY(QuakeModeSettings::save(output, expected));

        QSettings input(path, QSettings::IniFormat);
        const QuakeModeSettings actual = QuakeModeSettings::load(input);
        QCOMPARE(actual.enabled, expected.enabled);
        QCOMPARE(actual.width, expected.width);
        QCOMPARE(actual.widthUnit, expected.widthUnit);
        QCOMPARE(actual.height, expected.height);
        QCOMPARE(actual.heightUnit, expected.heightUnit);
        QCOMPARE(actual.alignment, expected.alignment);
        QCOMPARE(actual.monitorName, expected.monitorName);
        QCOMPARE(actual.followMouse, expected.followMouse);
        QCOMPARE(actual.hideOnFocusLoss, expected.hideOnFocusLoss);
        QCOMPARE(actual.showInTaskbar, expected.showInTaskbar);
        QCOMPARE(actual.raiseInactiveOnToggle, expected.raiseInactiveOnToggle);
        QCOMPARE(actual.animationDurationMs, expected.animationDurationMs);
        QCOMPARE(actual.geometryStep, expected.geometryStep);
        QCOMPARE(actual.geometryStepUnit, expected.geometryStepUnit);
    }
};

QTEST_MAIN(QuakeModeSettingsTests)

#include "tst_quake_mode_settings.moc"
