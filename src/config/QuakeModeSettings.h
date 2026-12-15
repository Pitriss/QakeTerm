#pragma once

#include <QMetaType>
#include <QRect>
#include <QString>

class QSettings;

struct QuakeModeSettings
{
    enum class DimensionUnit { Pixels = 0, Percent = 1 };
    enum class HorizontalAlignment { Left = 0, Center = 1, Right = 2 };

    bool enabled = false;
    int width = 100;
    DimensionUnit widthUnit = DimensionUnit::Percent;
    int height = 50;
    DimensionUnit heightUnit = DimensionUnit::Percent;
    HorizontalAlignment alignment = HorizontalAlignment::Center;
    QString monitorName;
    bool followMouse = false;
    bool hideOnFocusLoss = false;
    int animationDurationMs = 180;
    int geometryStep = 40;
    DimensionUnit geometryStepUnit = DimensionUnit::Pixels;

    bool isValid(QString *error = nullptr) const;
    QRect geometryForDisplay(const QRect &display) const;
    int geometryStepPixelsForDisplay(int displaySize) const;
    static QuakeModeSettings defaults();
    static QuakeModeSettings load(QSettings &settings);
    static bool save(QSettings &settings, const QuakeModeSettings &value);
};

Q_DECLARE_METATYPE(QuakeModeSettings)
