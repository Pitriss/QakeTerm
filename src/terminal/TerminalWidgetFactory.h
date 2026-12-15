#pragma once

#include "../config/TerminalProfile.h"

class QPalette;
class QTermWidget;
class QWidget;

class TerminalWidgetFactory
{
public:
    // Returns a configured, not-yet-started terminal. Connect lifecycle signals before starting it.
    static QTermWidget *create(const TerminalProfile &profile,
                               QWidget *parent = nullptr,
                               QString *error = nullptr);
    // Create and start a fresh terminal. Return null if its shell cannot start.
    static QTermWidget *createStarted(const TerminalProfile &profile,
                                      QWidget *parent = nullptr,
                                      QString *error = nullptr);
    static bool applyRuntimeProfile(QTermWidget *terminal,
                                    const TerminalProfile &profile,
                                    const QPalette &palette,
                                    QString *error = nullptr);
    static bool applySystemTheme(QTermWidget *terminal,
                                 const QPalette &palette,
                                 QString *error = nullptr);
};
