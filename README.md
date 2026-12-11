# QakeTerm

QakeTerm is a standalone Qt 6 terminal manager focused on reliable, profile-driven terminal sessions. It is inspired by drop-down terminals such as Yakuake, but the application core does not depend on KDE Frameworks.

## Current implementation

The current functional slice provides:

- QTermWidget as the only terminal backend.
- A single tab collection with movable tabs. Drag-and-drop reordering works in the native tab bar and the horizontal side-button panel.
- Keyboard shortcuts are configurable from **Settings -> Keyboard shortcuts…**. Defaults are `Ctrl+T` for a new tab, `Ctrl+Tab` / `Ctrl+Shift+Tab` for tab navigation, `Ctrl+Shift+W` to close the current tab and `F2` to rename it. The close shortcut deliberately does not use `Ctrl+W`, which remains available for terminal word editing.
- Multiline paste is confirmed by default. The paste dialog offers **Do not ask again**; confirmation can be re-enabled from **Settings -> Confirm multiline paste**.
- Left, bottom or right tab navigation. Both side positions can use a resizable
  horizontal button panel; the panel moves to the selected side. Vertical side
  tabs and bottom tabs use the native QTabBar.
- Editable terminal profiles with shell, arguments, working directory, environment, font, color scheme, automatic `.colorscheme` wallpaper detection (with an explicit profile image override) and scrollback. A tab context menu can switch the active terminal to another profile; appearance and scrollback update immediately while shell launch settings remain unchanged.
- Configurable tab titles: working directory plus foreground process or shell, OSC title, foreground process, shell or profile name. Global defaults can be overridden per profile; tooltip fields are independently selectable.
- Foreground process and working directory discovery from QTermWidget's foreground process group and Linux `/proc`; Bash also emits OSC 0 titles. Session-local manual rename with F2, double-click or context menu takes precedence over automatic titles.
- Horizontal side-panel buttons contain their own close button; the close button is not a separate adjacent column.
- System Qt theme/style inheritance; no forced application-wide stylesheet.

The following are planned but **not implemented yet**: persistent PTY/session runtime, crash recovery, persistent tab rename, close lock (including Ctrl+D/EOF), read-only mode, CPU/RAM monitoring, Plasma D-Bus integration, a desktop global shortcut and drop-down window behavior.
There is no workspace manager in the initial scope. Named workspaces are deferred to a low-priority future milestone. Konsole KPart and kitty are also deferred; they are not build or runtime dependencies.

## Architecture priorities

1. Make a profile-driven QTermWidget terminal usable.
2. Separate session/process lifetime from the GUI and terminal renderer, then prove crash recovery with a PTY/session-runtime PoC.
3. Complete tab controls: persistent rename, close lock, Ctrl+D/EOF guard and read-only mode.
4. Add Plasma integration and process resource monitoring.
5. Consider split views and other convenience features.
6. Revisit workspaces and alternative terminal providers only when there is a concrete need.

Restoring tab metadata is not the same as preserving a running process. QakeTerm must not claim crash-safe sessions until a shell and foreground process demonstrably survive forced GUI termination and can be reattached without replaying commands.

## Dependencies

On Debian 13 (Trixie):

```sh
sudo apt install build-essential cmake qt6-base-dev libqtermwidget-dev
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

## Configuration

Profiles are stored in `${XDG_CONFIG_HOME:-~/.config}/qaketerm/profiles.ini`. The profile editor is available from the toolbar and the Profiles menu. A profile describes how a new terminal is started; it does not store or replay a previous command.

## Project documentation

- [Architecture](docs/ARCHITECTURE.md)
- [Terminal profiles and appearance](docs/TERMINAL_PROFILES.md)
- [Keyboard shortcuts](docs/KEYBOARD_SHORTCUTS.md)
- [Session recovery](docs/SESSION_RECOVERY.md)
- [Roadmap](docs/ROADMAP.md)
- [Project context](.ai/PROJECT_CONTEXT.md)

## License

QakeTerm's own source code is released under the WTFPL, version 2. See [LICENSE](LICENSE). QTermWidget is a separate third-party dependency distributed under its own GPL-2.0-or-later licensing; it is not vendored in this repository.
