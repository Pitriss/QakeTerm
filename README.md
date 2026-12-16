# QakeTerm

QakeTerm is a standalone Qt 6 terminal manager focused on reliable, profile-driven terminal sessions. It is inspired by drop-down terminals such as Yakuake, but the application core does not depend on KDE Frameworks.

## Current implementation

The current functional slice provides:

- QTermWidget as the only terminal backend.
- A single tab collection with movable tabs. Drag-and-drop reordering works in the native tab bar and the horizontal side-button panel.
- Application settings open as a closable **Settings** tab from the bottom gear button. The Settings tab is kept before terminal tabs, can be closed, and is reopened at the first position when requested again. Its internal sections include Profiles, Quake mode, Keyboard shortcuts, Appearance, Tabs and General.
- Keyboard shortcuts are configurable from **Settings -> Keyboard shortcuts**. Defaults include `Ctrl+T` for a new tab, `Ctrl+Tab` / `Ctrl+Shift+Tab` for terminal-tab navigation, `Ctrl+Shift+W` to close the current tab and `F2` to rename it. When Quake mode is enabled, its default global toggle is `F12`, with `Ctrl+Alt+Arrow` geometry shortcuts and `Ctrl+Alt+0` to reset geometry. Settings is excluded from Ctrl+Tab navigation. The close shortcut deliberately does not use `Ctrl+W`, which remains available for terminal word editing.
- Multiline paste is confirmed by default. The paste dialog offers **Do not ask again**; confirmation can be re-enabled from **Settings -> General**.
- Left, bottom or right tab navigation. Both side positions can use a resizable
  horizontal button panel; the panel moves to the selected side. Vertical side
  tabs and bottom tabs use the native QTabBar.
- Editable terminal profiles with shell, arguments, working directory, environment, font, color scheme, automatic `.colorscheme` wallpaper detection (with an explicit profile image override) and scrollback. A terminal context menu can switch appearance and scrollback without restarting the shell, or restart the session in place using Full profile after confirmation. The menu also offers font and scrollback settings.
- Configurable tab titles: working directory plus foreground process or shell, OSC title, foreground process, shell or profile name. Global defaults can be overridden per profile; tooltip fields are independently selectable.
- Foreground process and working directory discovery from QTermWidget's foreground process group and Linux `/proc`; Bash also emits OSC 0 titles. Manual rename with F2, double-click or context menu takes precedence over automatic titles and is retained in the saved session.
- Horizontal side-panel buttons contain their own close button; the close button is not a separate adjacent column.
- Optional automatic save and restore of one terminal session (enabled by default), including tab order, active tab, local shell working directories, launch and appearance profiles, manual names, font, scrollback limits and lock state. Disable it in **Settings -> General**. Ordinary local interactive shells are restarted; custom commands and SSH profiles require an explicit start. Running processes and terminal contents are not preserved.
- Tab locks replace the close cross with a colored lock indicator, reject normal close actions and Ctrl+D, and prevent Full profile restarts and application quit while locked. Supported interactive local Bash shells also guard ordinary `exit` and `logout`. The lock is not protection against arbitrary process termination; a stopped locked tab is retained for explicit restart.
- Opt-in CPU/RAM overlay for the active terminal's local process tree, toggled per tab with a configurable shortcut (default `Ctrl+Shift+R`, also available in View). Its corner is configurable in **Settings -> Appearance**. Sampling runs every two seconds only while the opted-in terminal is active and visible. CPU is per logical core; RAM is approximate RSS. No new runtime dependencies.
- Optional Quake mode: frameless always-on-top drop-down window, top-edge slide animation on X11, global toggle through X11 root-key grabs or XDG Desktop Portal GlobalShortcuts on Wayland, configurable width/height units, alignment, monitor selection, Follow mouse, animation duration, hide on focus loss and geometry adjustment shortcuts. If global registration fails, hiding requires a usable system tray icon. On Wayland the compositor controls placement, so top-edge geometry and slide animation are not guaranteed.
- Optional system tray with click-to-toggle, a context menu and separately configurable close-to-tray behavior. Explicit Quit still checks tab locks. Both preferences are off by default.
- System Qt theme/style inheritance; no forced application-wide stylesheet.

Quake geometry and animation have been tested locally under Plasma/X11. Native amd64 and arm64 packages from v0.1.0 passed installation and startup tests on Debian 13 and Devuan 6. Other desktop environments require separate verification. The following are planned but **not implemented yet**: persistent PTY ownership and live process recovery after a GUI crash, GNU Screen integration, read-only mode and split views.
There is no workspace manager in the initial scope. Named workspaces are deferred to a low-priority future milestone. Konsole KPart and kitty are also deferred; they are not build or runtime dependencies.

## Architecture priorities

1. Complete and validate the Quake-mode drop-down workflow, including monitor behavior and global shortcut fallback.
2. Validate the optional tray on the target desktops.
3. Keep the two native architecture packages and Debian 13 / Devuan 6 installation tests passing for each release.
4. Separate session/process lifetime from the GUI and terminal renderer, then prove crash recovery with a PTY/session-runtime PoC.
5. Complete tab controls with a separate read-only mode.
6. Consider split views and further process-monitoring improvements.
7. Revisit workspaces and alternative terminal providers only when there is a concrete need.

Restoring tab metadata is not the same as preserving a running process. QakeTerm must not claim crash-safe sessions until a shell and foreground process demonstrably survive forced GUI termination and can be reattached without replaying commands.

## Dependencies

On Debian 13 (Trixie) and Devuan 6 (Excalibur):

```sh
sudo apt install build-essential cmake qt6-base-dev libx11-dev libxcb1-dev libqtermwidget-dev libutf8proc-dev
```

The Debian development package is `libqtermwidget-dev`; the runtime library is `libqtermwidget6-2`. QTermWidget is the Qt 6 embeddable terminal widget from LXQt. It is the only terminal backend used by this initial implementation.

## Build and test

The managed project workspace provides `.tmp/` and `.log/`; use those paths directly.

```sh
cmake -S . -B .tmp/build -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=ON
cmake --build .tmp/build --parallel 4
ctest --test-dir .tmp/build --output-on-failure
```

Or run the project helper:

```sh
bash tools/ci/check.sh
```

GitHub Actions builds two native packages on version tags, one for `amd64`
and one for `arm64`. Both are built on Debian 13 and the identical package
bytes are installed and started in clean Debian 13 and Devuan 6 containers.
The compiler images and caches are reused. After both architecture jobs pass,
CI verifies the two packages again and automatically publishes the GitHub Release
with both DEBs and their SHA256 manifests. See [CI](docs/CI.md).

## Configuration

Profiles are stored in `${XDG_CONFIG_HOME:-~/.config}/qaketerm/profiles.ini`. The profile editor is available from **Settings -> Profiles**. A profile describes how a new terminal is started; it does not store or replay a previous command. Session metadata is stored in `session.json` in the same directory, and application preferences in `ui.ini`. See [Session recovery](docs/SESSION_RECOVERY.md) and [Settings](docs/SETTINGS.md) for limitations and controls.

## Project documentation

- [Architecture](docs/ARCHITECTURE.md)
- [Terminal profiles and appearance](docs/TERMINAL_PROFILES.md)
- [Keyboard shortcuts](docs/KEYBOARD_SHORTCUTS.md)
- [Settings](docs/SETTINGS.md)
- [Debian CI](docs/CI.md)
- [Session recovery](docs/SESSION_RECOVERY.md)
- [Roadmap](docs/ROADMAP.md)
- [Project context](.ai/PROJECT_CONTEXT.md)

## License

QakeTerm's own source code is released under the WTFPL, version 2. See [LICENSE](LICENSE). QTermWidget is a separate third-party dependency distributed under its own GPL-2.0-or-later licensing; it is not vendored in this repository.
