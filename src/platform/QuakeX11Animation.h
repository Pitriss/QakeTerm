#pragma once

class QWidget;

// Returns true if KWin will perform the configured slide on show/hide.
// A false result leaves the application in charge of the animation.
bool configureQuakeX11Animation(QWidget *window, bool enabled, int durationMs);
