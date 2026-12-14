# QakeTerm project context

Project ID: `qaketerm`.

## Purpose

QakeTerm is a standalone Qt 6 terminal application inspired by Yakuake. The goal is a practical, profile-driven terminal manager with reliable session handling, created to avoid relying on unstable desktop-terminal integration. The application must remain usable outside KDE.

## Accepted technical decisions

- Qt 6 Widgets and C++20; CMake build.
- No mandatory KDE Frameworks or systemd dependency.
- QTermWidget is the only terminal backend in the current implementation and the default backend for the first milestones.
- Konsole KPart and kitty are deferred. kitty would be an external provider, not an embedded QWidget, if it is ever added.
- One main collection of tabs. A workspace manager is not needed in the initial scope and is low priority.
- Terminal profiles define shell executable, arguments, working directory, environment overrides, font, color scheme, optional QTermWidget background image/mode and scrollback.
- Existing tabs can switch profile in place for color scheme, background image, font and scrollback. Shell, arguments, initial working directory and environment remain tied to the running process and are applied only to newly created terminals.
- Every visible application element should follow the active Qt style and palette. Avoid forced stylesheets, hard-coded UI colors, frame reliefs and border widths. Terminal pages use a style-aware frame; the terminal's System theme maps the active widget palette, while an explicit terminal scheme takes precedence.
- Tab navigation supports left, bottom or right placement. Horizontal navigation on either side uses the same resizable QToolButton panel, which moves to the selected side; vertical side tabs and bottom tabs use the native QTabBar.
- Tabs can be reordered through drag and drop in both the native QTabBar and horizontal side-button panel. Application shortcuts are configurable in Settings; defaults include `Ctrl+T` for a new tab, `Ctrl+Tab` / `Ctrl+Shift+Tab` for tab navigation, `Ctrl+Shift+W` to close the active tab and `F2` to rename it. They work across the active application window, including when a terminal widget has focus.
- Multiline paste confirmation is enabled by default. Its dialog offers a persistent **Do not ask again** option; confirmation can be re-enabled from Settings and applies to all existing and new terminals.
- Application settings are grouped in a closable Settings page opened by a persistent bottom gear button. It is inserted at the first tab position, can be closed, and is excluded from terminal-tab Ctrl+Tab navigation. Sections include Profiles, Quake mode, Keyboard shortcuts, Appearance, Tabs and General.
- Optional Quake mode reuses the main window and terminal tabs, uses a frameless always-on-top window, X11 root-window global key grabs or XDG Desktop Portal GlobalShortcuts over Qt DBus on Wayland, X11 top-edge slide animation, monitor-aware geometry, Follow mouse and configurable geometry shortcuts. On Wayland, compositor-controlled placement and animation are not guaranteed. If the global shortcut cannot be registered, the app must remain visible.
- Debian 13 CI builds, tests and packages amd64 and arm64 artifacts; actual hosted runs must be checked before release.
- Current tab behavior includes configurable global/profile-specific title sources, Linux foreground-process and working-directory discovery, OSC titles, selectable tooltip fields, and session-local manual rename (F2, double-click and context menu). Persistent tab rename, lock against every close path including Ctrl+D/EOF, and a separate read-only mode remain planned.
- Planned crash recovery requires a PTY/session runtime independent of the GUI. No command may be automatically replayed after a crash or reboot.
- Plasma 6 integration is optional and belongs in a desktop adapter.
- Primary target: Debian 13 (Trixie), KDE Plasma 6, initially X11. Wayland behavior requires separate validation.
- CI builds, runs tests and packages Debian 13 binaries for both amd64 and arm64.

## Current implementation status

The current source includes a QTermWidget-based terminal window, profile storage/editor, tab creation, tab placement, a resizable horizontal side-button panel on either edge, Bash OSC title integration, manual tab titles, profile-based terminal background images, runtime profile switching for existing tabs, tab reordering/navigation, configurable multiline-paste confirmation, a closable Settings page and optional Quake mode with X11 global key grabs and XDG portal global-shortcut registration on Wayland. X11 geometry animation is implemented in source; the local build, interactive behavior and hosted CI still require verification. Wayland placement and animation remain compositor-controlled. The system tray, persistent PTY ownership, crash recovery, tab lock/EOF protection, read-only mode and resource monitoring are not implemented. Do not claim those features until implemented and tested.

## Priority order

1. Complete Quake mode, global shortcut and geometry behavior across supported display systems.
2. Optional system-tray integration and click-to-toggle behavior.
3. Debian 13 amd64 and arm64 CI/package verification.
4. Persistent session runtime and crash-recovery proof of concept.
5. Persistent tab rename, lock/EOF protection and read-only mode.
6. CPU/RAM monitoring and split views.
7. Workspaces and alternative terminal providers remain low priority.
