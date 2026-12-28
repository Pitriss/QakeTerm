#include "QuakeModeSettings.h"

#include <QSettings>

bool QuakeModeSettings::isValid(QString *error) const
{
    if (error) {
        error->clear();
    }

    const auto fail = [error](const QString &message) {
        if (error) {
            *error = message;
        }
        return false;
    };

    if (widthUnit == DimensionUnit::Percent) {
        if (width < 20 || width > 100) {
            return fail(QStringLiteral("Quake width percentage must be between 20 and 100."));
        }
    } else if (widthUnit == DimensionUnit::Pixels) {
        if (width < 320 || width > 10000) {
            return fail(QStringLiteral("Quake width must be between 320 and 10000 pixels."));
        }
    } else {
        return fail(QStringLiteral("Invalid Quake width unit."));
    }

    if (heightUnit == DimensionUnit::Percent) {
        if (height < 10 || height > 100) {
            return fail(QStringLiteral("Quake height percentage must be between 10 and 100."));
        }
    } else if (heightUnit == DimensionUnit::Pixels) {
        if (height < 120 || height > 10000) {
            return fail(QStringLiteral("Quake height must be between 120 and 10000 pixels."));
        }
    } else {
        return fail(QStringLiteral("Invalid Quake height unit."));
    }

    if (alignment != HorizontalAlignment::Left
        && alignment != HorizontalAlignment::Center
        && alignment != HorizontalAlignment::Right) {
        return fail(QStringLiteral("Invalid Quake horizontal alignment."));
    }
    if (animationDurationMs < 0 || animationDurationMs > 1000) {
        return fail(QStringLiteral("Quake animation duration must be between 0 and 1000 ms."));
    }
    if (geometryStepUnit == DimensionUnit::Pixels) {
        if (geometryStep < 1 || geometryStep > 500) {
            return fail(QStringLiteral("Quake geometry step must be between 1 and 500 pixels."));
        }
    } else if (geometryStepUnit == DimensionUnit::Percent) {
        if (geometryStep < 1 || geometryStep > 100) {
            return fail(QStringLiteral("Quake geometry step must be between 1 and 100 percent."));
        }
    } else {
        return fail(QStringLiteral("Invalid Quake geometry step unit."));
    }
    return true;
}


QRect QuakeModeSettings::geometryForDisplay(const QRect &display) const
{
    if (display.isEmpty() || !isValid()) {
        return {};
    }
    const int widthPixels = widthUnit == DimensionUnit::Percent
        ? qRound(display.width() * width / 100.0) : width;
    const int heightPixels = heightUnit == DimensionUnit::Percent
        ? qRound(display.height() * height / 100.0) : height;
    const int boundedWidth = qBound(qMin(320, display.width()), widthPixels, display.width());
    const int boundedHeight = qBound(qMin(120, display.height()), heightPixels, display.height());

    int x = display.left();
    switch (alignment) {
    case HorizontalAlignment::Left:
        break;
    case HorizontalAlignment::Center:
        x += (display.width() - boundedWidth) / 2;
        break;
    case HorizontalAlignment::Right:
        x += display.width() - boundedWidth;
        break;
    }
    return QRect(x, display.top(), boundedWidth, boundedHeight);
}

int QuakeModeSettings::geometryStepPixelsForDisplay(int displaySize) const
{
    if (displaySize <= 0) {
        return 0;
    }
    if (geometryStepUnit == DimensionUnit::Percent) {
        return qMax(1, qRound(displaySize * geometryStep / 100.0));
    }
    return geometryStep;
}

QuakeModeSettings QuakeModeSettings::defaults()
{
    return {};
}

QuakeModeSettings QuakeModeSettings::load(QSettings &settings)
{
    QuakeModeSettings value = defaults();
    settings.beginGroup(QStringLiteral("quake"));
    value.enabled = settings.value(QStringLiteral("enabled"), value.enabled).toBool();
    value.width = settings.value(QStringLiteral("width"), value.width).toInt();
    value.widthUnit = static_cast<DimensionUnit>(settings.value(
        QStringLiteral("widthUnit"), static_cast<int>(value.widthUnit)).toInt());
    value.height = settings.value(QStringLiteral("height"), value.height).toInt();
    value.heightUnit = static_cast<DimensionUnit>(settings.value(
        QStringLiteral("heightUnit"), static_cast<int>(value.heightUnit)).toInt());
    value.alignment = static_cast<HorizontalAlignment>(settings.value(
        QStringLiteral("alignment"), static_cast<int>(value.alignment)).toInt());
    value.monitorName = settings.value(QStringLiteral("monitorName"), value.monitorName).toString();
    value.followMouse = settings.value(QStringLiteral("followMouse"), value.followMouse).toBool();
    value.hideOnFocusLoss = settings.value(QStringLiteral("hideOnFocusLoss"),
                                          value.hideOnFocusLoss).toBool();
    value.alwaysOnTop = settings.value(QStringLiteral("alwaysOnTop"), value.alwaysOnTop).toBool();
    value.showInTaskbar = settings.value(QStringLiteral("showInTaskbar"), value.showInTaskbar).toBool();
    value.raiseInactiveOnToggle = settings.value(QStringLiteral("raiseInactiveOnToggle"),
                                               value.raiseInactiveOnToggle).toBool();
    value.animationDurationMs = settings.value(
        QStringLiteral("animationDurationMs"), value.animationDurationMs).toInt();
    value.geometryStep = settings.value(
        QStringLiteral("geometryStep"),
        settings.value(QStringLiteral("geometryStepPx"), value.geometryStep)).toInt();
    value.geometryStepUnit = static_cast<DimensionUnit>(settings.value(
        QStringLiteral("geometryStepUnit"), static_cast<int>(value.geometryStepUnit)).toInt());
    settings.endGroup();

    if (!value.isValid()) {
        return defaults();
    }
    return value;
}

bool QuakeModeSettings::save(QSettings &settings, const QuakeModeSettings &value)
{
    if (!value.isValid()) {
        return false;
    }

    settings.beginGroup(QStringLiteral("quake"));
    settings.setValue(QStringLiteral("enabled"), value.enabled);
    settings.setValue(QStringLiteral("width"), value.width);
    settings.setValue(QStringLiteral("widthUnit"), static_cast<int>(value.widthUnit));
    settings.setValue(QStringLiteral("height"), value.height);
    settings.setValue(QStringLiteral("heightUnit"), static_cast<int>(value.heightUnit));
    settings.setValue(QStringLiteral("alignment"), static_cast<int>(value.alignment));
    settings.setValue(QStringLiteral("monitorName"), value.monitorName);
    settings.setValue(QStringLiteral("followMouse"), value.followMouse);
    settings.setValue(QStringLiteral("hideOnFocusLoss"), value.hideOnFocusLoss);
    settings.setValue(QStringLiteral("alwaysOnTop"), value.alwaysOnTop);
    settings.setValue(QStringLiteral("showInTaskbar"), value.showInTaskbar);
    settings.setValue(QStringLiteral("raiseInactiveOnToggle"), value.raiseInactiveOnToggle);
    settings.setValue(QStringLiteral("animationDurationMs"), value.animationDurationMs);
    settings.setValue(QStringLiteral("geometryStep"), value.geometryStep);
    settings.setValue(QStringLiteral("geometryStepUnit"), static_cast<int>(value.geometryStepUnit));
    settings.remove(QStringLiteral("geometryStepPx"));
    settings.endGroup();
    settings.sync();
    return settings.status() == QSettings::NoError;
}
