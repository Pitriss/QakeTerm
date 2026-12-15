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
- Foreground process and working directory discovery from QTermWidget's foreground process group and Linux `/proc`; Bash also emits OSC 0 titles. Session-local manual rename with F2, double-click or context menu takes precedence over automatic titles.
- Horizontal side-panel buttons contain their own close button; the close button is not a separate adjacent column.
- Optional Quake mode: frameless always-on-top drop-down window, top-edge slide animation on X11, global toggle through X11 root-key grabs or XDG Desktop Portal GlobalShortcuts on Wayland, configurable width/height units, alignment, monitor selection, Follow mouse, animation duration, hide on focus loss and geometry adjustment shortcuts. If global registration fails, QakeTerm stays visible. On Wayland the compositor controls placement, so top-edge geometry and slide animation are not guaranteed.
- System Qt theme/style inheritance; no forced application-wide stylesheet.

Quake geometry and animation have been tested locally under Plasma/X11. Hosted package jobs and other desktop environments require separate verification. The following are planned but **not implemented yet**: persistent PTY/session runtime, crash recovery, persistent tab rename, close lock (including Ctrl+D/EOF), read-only mode, CPU/RAM monitoring and optional system-tray behavior.
There is no workspace manager in the initial scope. Named workspaces are deferred to a low-priority future milestone. Konsole KPart and kitty are also deferred; they are not build or runtime dependencies.

## Architecture priorities

1. Complete and validate the Quake-mode drop-down workflow, including monitor behavior and global shortcut fallback.
2. Add optional system-tray integration with click-to-toggle behavior.
3. Verify Debian 13 and Devuan 6 native amd64 and arm64 package/test CI on GitHub Actions.
4. Separate session/process lifetime from the GUI and terminal renderer, then prove crash recovery with a PTY/session-runtime PoC.
5. Complete tab controls: persistent rename, close lock, Ctrl+D/EOF guard and read-only mode.
6. Add process resource monitoring and consider split views.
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
The compiler images and caches are reused. The two tested packages are
uploaded as workflow artifacts for explicit release publication. See [CI](docs/CI.md).

## Configuration

Profiles are stored in `${XDG_CONFIG_HOME:-~/.config}/qaketerm/profiles.ini`. The profile editor is available from **Settings -> Profiles**. A profile describes how a new terminal is started; it does not store or replay a previous command.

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
