#pragma once

#include <QRect>

class QScreen;

// Usable logical coordinates of the selected screen, excluding reserved panels.
QRect quakeWorkArea(const QScreen *screen);
