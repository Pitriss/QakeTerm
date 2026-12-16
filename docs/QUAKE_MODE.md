# Quake mode

Quake mode turns the main QakeTerm window into an optional frameless,
always-on-top terminal that drops from the top edge of the selected display.
It reuses the existing main window, tab collection and QTermWidget instances;
hiding the window does not close or recreate terminal tabs or their shells.

## Enable and toggle

Enable **Settings -> Quake mode -> Enable Quake mode**. The preferred global
toggle is `F12`. On X11 QakeTerm grabs the key on the root window and accounts
for Caps Lock and Num Lock. On Wayland it registers the shortcut through the
XDG Desktop Portal `org.freedesktop.portal.GlobalShortcuts` interface over the
session D-Bus. The first Wayland binding may ask the desktop to approve or
configure the shortcut. When Quake mode is enabled at startup, QakeTerm hides
the window only after global registration succeeds. While a portal request is
pending or registration fails, startup leaves the window visible. A usable,
opt-in system tray icon can subsequently show or hide the Quake window even
without a registered global shortcut. Without either recovery path QakeTerm
refuses to hide. It does not pretend a window-scoped shortcut is global.

The Wayland portal is optional at runtime. QakeTerm registers the reverse-DNS
application ID `io.github.pitriss.qaketerm` before constructing `QApplication`,
using the matching installed desktop entry. This is required by newer
`xdg-desktop-portal` releases for unsandboxed host applications. The portal's
activation token is passed to Qt when requesting window activation. The
compositor still controls placement and may decline activation or geometry
requests. QakeTerm has no mandatory KDE Frameworks dependency. The portal
integration uses Qt DBus, supplied by Debian's `qt6-base-dev` build dependency
and the `libqt6dbus6` runtime library.
The X11 backend uses the optional Xlib development/runtime libraries.

## Hide on focus loss

Enable **Settings -> Quake mode -> Hide when focus leaves the window** to
roll up the Quake window when another application receives focus. It is off
by default. The existing slide/hide mechanism is used, preserving every
terminal session. Own popups, context menus and modal dialogs do not trigger
auto-hide; the window also remains visible unless either its global toggle or
a usable tray icon can restore it.
The feature follows window activation, not a global mouse grab, so clicking a
panel that deliberately leaves focus unchanged does not necessarily hide it.

## Geometry

Settings control width and height independently in pixels or percent, horizontal
alignment (left, center or right), the selected monitor, and **Follow mouse**.
Follow mouse selects the display under the pointer each time the window is
shown; it does not move an already visible window when the pointer crosses
displays.

The animation duration is configurable from 0 to 1000 ms. Zero disables the
slide animation. Geometry shortcuts adjust the current width or height by a
configurable step in pixels or percent. A percentage step is calculated from
the available width or height of the selected display, independently for each
axis. Reset geometry restores full width, half height and center alignment.
The monitor selection and Follow mouse preference are kept.

On X11, sizing and positioning use `QScreen::availableGeometry()`, not the full
screen rectangle. The Quake window therefore stays within the usable desktop
area reported by the window manager and does not cover reserved panels. Percent
sizes and geometry shortcut steps are relative to that available area.

## Shortcuts

| Action | Default |
| --- | --- |
| Toggle Quake mode (global) | `F12` |
| Increase height | `Ctrl+Alt+Up` |
| Decrease height | `Ctrl+Alt+Down` |
| Increase width | `Ctrl+Alt+Right` |
| Decrease width | `Ctrl+Alt+Left` |
| Reset geometry | `Ctrl+Alt+0` |

All shortcuts are editable in **Settings -> Keyboard shortcuts**. Geometry
shortcuts are window-scoped and active only while QakeTerm is enabled and its
window is active. The toggle is registered globally with XGrabKey on X11 or the
desktop portal on Wayland.

## Display-system limitations

On X11, QakeTerm controls the top-level window geometry and animates it above the
selected display before sliding it into view.

On Wayland, the compositor owns top-level window placement. QakeTerm can still
register the global shortcut through the portal and show or hide the window,
but ordinary Qt top-level window APIs cannot guarantee top-edge placement or a
slide animation. QakeTerm reports this limitation rather than pretending that a
compositor-controlled position was applied.

### Usable screen area on X11

Width and height percentages are relative to the selected monitor's usable
area. A height of 100% fills that area, leaving reserved panels uncovered.
On X11 with XCB support, QakeTerm reads EWMH panel struts (including their
partial edge ranges) to calculate a separate usable rectangle for each monitor.
On other platforms, or when those properties cannot be read, it falls back to
Qt's available screen geometry. Both normal geometry and geometry shortcuts
use the same calculation.
