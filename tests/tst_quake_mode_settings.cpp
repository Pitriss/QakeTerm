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
        QCOMPARE(settings.width, 100);
        QCOMPARE(settings.widthUnit, QuakeModeSettings::DimensionUnit::Percent);
        QCOMPARE(settings.height, 50);
        QCOMPARE(settings.heightUnit, QuakeModeSettings::DimensionUnit::Percent);
        QCOMPARE(settings.animationDurationMs, 180);
        QCOMPARE(settings.geometryStepPx, 40);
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
        settings.geometryStepPx = 0;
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
        expected.animationDurationMs = 325;
        expected.geometryStepPx = 55;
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
        QCOMPARE(actual.animationDurationMs, expected.animationDurationMs);
        QCOMPARE(actual.geometryStepPx, expected.geometryStepPx);
    }
};

QTEST_MAIN(QuakeModeSettingsTests)

#include "tst_quake_mode_settings.moc"
