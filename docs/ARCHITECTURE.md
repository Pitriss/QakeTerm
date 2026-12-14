# Architecture

## Current baseline

QakeTerm is a standalone Qt 6 Widgets application. KDE Frameworks, Plasma and systemd are not core dependencies. The current terminal implementation uses QTermWidget only.

The initial code separates:

- `config/`: terminal profile data and persistent profile storage;
- `terminal/`: QTermWidget-specific construction and configuration;
- `app/`: main window, tabs and profile editor.

The core should continue to own profile, tab and session policy. QTermWidget-specific calls should remain behind the terminal adapter/factory so a future session runtime can be introduced without spreading engine dependencies through the UI.


## Quake mode and desktop global shortcuts

Quake mode reuses the main `QMainWindow`, tab widget and existing terminal
pages. It changes the top-level window flags to frameless and always-on-top,
then animates the window geometry above the selected display and back on X11.
Hiding the window does not remove tabs or stop their shell processes.

Application settings for Quake mode are stored in the `quake` group of the
existing `ui.ini`: enabled state, width and height values/units, horizontal
alignment, monitor name, Follow mouse, animation duration and geometry step.
The selected display is resolved when the window is shown. Follow mouse does
not move a visible window when the pointer crosses displays.

The global toggle uses XGrabKey on X11 and
`org.freedesktop.portal.GlobalShortcuts` over the session D-Bus on Wayland. The
portal is optional at runtime and does not add a KDE Frameworks dependency. If
neither backend can register the shortcut, QakeTerm keeps the window visible so
the user cannot lose the only way to reveal it. Geometry shortcuts are ordinary
window-scoped Qt actions and are configurable alongside the global toggle in
`ui.ini`.

On Wayland, the compositor controls top-level window placement. QakeTerm can
still show/hide the window and request activation, but ordinary Qt APIs cannot
guarantee top-edge positioning or a slide animation. X11 provides the geometry
control required for the full drop-down effect.

## Terminal profiles

A profile defines shell executable, argument vector, working directory, environment overrides, terminal color scheme, optional background image and display mode, font and scrollback. If the profile does not specify an image, QakeTerm detects the optional `Wallpaper=` entry in the selected `.colorscheme` file. An explicit profile image takes precedence. Arguments are tokenized into an argv list; do not concatenate them into a shell command string. Environment overrides are merged with the current process environment.

The toolbar profile selector chooses defaults for newly created tabs. A tab context-menu action can apply another profile to an existing terminal: color scheme, background image, font and scrollback are updated in place. The existing shell, its arguments, working directory and environment are not restarted or changed; those launch settings apply only to new terminals. Profile metadata and automatic tab-title settings are updated for the selected tab. Tabs using the System theme continue to follow later application palette changes; explicit QTermWidget/Konsole schemes are not overwritten by those changes.

## Settings page

Application-wide configuration is grouped into a closable Settings page inside the
main tab collection. A persistent gear action in the bottom toolbar opens the
page; if it is already open, the action activates it. Reopening a closed Settings
page inserts it at index zero. The page is marked as a special tab so Ctrl+Tab and
Ctrl+Shift+Tab skip it, and tab reordering restores it to the first position.
The horizontal side-button panel keeps the Settings page represented as its own
first row while the bottom gear remains available as the stable entry point.

The Settings page uses internal sections for Profiles, Quake mode, Keyboard
shortcuts, Appearance, Tabs and General. Existing profile and shortcut editors remain
reusable components while their entry points move out of the main menu and into
this settings surface. Settings and terminal pages share the same outer tab
collection, but Settings never owns or starts a terminal process.

## Multiline paste confirmation

QTermWidget owns the multiline-paste confirmation dialog. QakeTerm adds a
checkbox to that specific dialog through an application event filter, without
replacing the terminal's clipboard or bracketed-paste implementation. Selecting
**Do not ask again** and accepting the paste disables future prompts and stores
`ui/confirmMultilinePaste=false` in `ui.ini`. Declining the paste does not change
the preference. The **Settings -> General** checkbox re-enables or disables confirmation for
all existing terminals and controls newly created terminals. Confirmation is
enabled by default.

## Application theme inheritance

All visible application controls must follow the active Qt desktop style and
palette. Use standard Qt widgets, `QStyle` metrics and primitives, `QPalette`,
and theme icons. Do not impose a global stylesheet, fixed colors, fixed frame
reliefs or hard-coded border widths. Custom containers such as terminal pages
must use style-aware frames (`QFrame::StyledPanel`) and leave their relief and
metrics to the active style. A style or palette change must update existing
widgets as well as newly created ones.

The terminal is the one intentional palette adapter: when a profile selects
System theme, map the active widget palette's Text and Base roles into a
QTermWidget color scheme. An explicitly selected terminal color scheme always
takes precedence over the application palette.

## Tab presentation and shell titles

The native QTabBar remains responsible for bottom tabs and vertical side tabs.
Horizontal labels on either side use the same scrollable button panel beside the
QTabWidget, separated by a user-resizable QSplitter. The splitter order is
reversed when the panel is placed on the right. This avoids applying vertical
QTabBar geometry to horizontal rows. Button rows use QToolButton and
style-derived close-button metrics; their size follows the active style and
available panel width. The panel width is shared between both sides and
persisted in the UI settings.

Both tab presentations reorder the same QTabWidget collection. The native
QTabBar emits `tabMoved`, which QTabWidget uses to move the associated page in
its stack. The horizontal side panel maps a dropped source and target to their
page widgets, then requests the native tab-bar move after the Drop event has
finished. This keeps page identity and running terminal state attached to the
tab while the panel follows the resulting `tabMoved` signal. Window-scoped
actions create and cycle tabs even when focus is inside a terminal widget or
the sibling side-button panel. Application shortcuts are editable from the **Settings -> Keyboard shortcuts**
section and stored in the `shortcuts` group of
`ui.ini` using portable `QKeySequence` text. The defaults are `Ctrl+T` for a
new tab, `Ctrl+Tab` / `Ctrl+Shift+Tab` for next/previous tab, `Ctrl+Shift+W`
to close the current tab and `F2` to rename it. `Ctrl+W` remains available to
the terminal for word editing. Empty shortcuts disable their action; identical
and prefix-conflicting sequences are rejected before saving.

Tab titles are formatted by a separate configuration model. Global settings
choose the source (working directory plus foreground process/shell, OSC title,
foreground process, shell or profile name), path format and tooltip fields.
Profiles inherit those settings by default and may override them independently.
The foreground process group comes from QTermWidget; process name and working
directory are read from Linux `/proc`. Bash profiles append an OSC 0 title
emitter to the inherited PROMPT_COMMAND, preserving existing commands and the
previous command status. Other shells may emit OSC 0/1/2 titles themselves.
Manual titles override automatic updates until the user selects the automatic
title action. The horizontal side panel's close button is a child of its main
QToolButton, so the label and close control share one themed button surface.

## Terminal color palette

The default profile follows the active Qt application palette: `QPalette::Text`
becomes the terminal foreground and `QPalette::Base` becomes its background.
QakeTerm writes this palette as a generated `.colorscheme` under the runtime
or cache directory and loads it through QTermWidget's public color-scheme API.
Generated schemes are not exposed in the user scheme list. An explicitly
selected QTermWidget or Konsole scheme takes precedence. Existing system-theme
terminals are refreshed when the application palette changes.

## Session lifetime is separate from rendering

The current QTermWidget integration starts its own shell/PTY. This is a usable initial baseline, not a persistent-session implementation. A GUI crash may terminate the shell or make its PTY unusable.

The next architectural milestone is a persistent PTY/session runtime that can outlive the GUI and be attached by a new terminal view. Do not assume `startTerminalTeletype()` alone proves reconnect support. The exact broker/session-manager design remains open until the PoC passes the acceptance tests in [SESSION_RECOVERY.md](SESSION_RECOVERY.md).

## Deferred components

- Konsole KPart: deferred; not discovered or linked by the current build.
- kitty: deferred external-provider idea; not an embedded QWidget backend.
- Workspaces: not required in the initial product scope and low priority.
- Plasma integration: optional desktop adapter, to be added after the core terminal/session behavior is stable.
