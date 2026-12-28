#pragma once

#include <QtGlobal>

class QWidget;

// Returns true if KWin will perform the configured slide on show/hide.
// A false result leaves the application in charge of the animation.
bool configureQuakeX11Animation(QWidget *window, bool enabled, int durationMs);

// Keep the Quake window out of X11 task lists without changing its window type.
// A false value restores normal taskbar behavior. No-op on other platforms.
void configureQuakeX11Taskbar(QWidget *window, bool enabled);

// Request activation using the timestamp of a real global shortcut key press.
void requestQuakeX11Activation(QWidget *window, quint32 timestamp);
