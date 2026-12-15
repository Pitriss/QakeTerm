# Terminal profiles

Profiles are stored in `${XDG_CONFIG_HOME:-~/.config}/qaketerm/profiles.ini` using Qt INI settings.

Each profile contains:

| Field | Meaning |
| --- | --- |
| Name | Default tab title when the profile is used |
| Shell executable | Program started for the terminal |
| Shell arguments | Arguments split into an argv list, not interpreted by a shell |
| Working directory | Initial directory for the shell |
| Environment overrides | One `NAME=VALUE` assignment per line |
| Color scheme | System theme by default (active Qt `Text` / `Base` palette), explicit QTermWidget default, or a QTermWidget/Konsole `.colorscheme` palette; imported files are stored in the user data directory |
| Background image | Optional explicit image file path; when empty, QakeTerm uses a valid `Wallpaper=` image from the selected `.colorscheme`, if present |
| Background image mode | Original size (QTermWidget `None`), Stretch, Zoom, Fit or Center; Zoom is the default when an image is selected |
| Font family / size | Terminal font settings |
| Scrollback | `-1` keeps unlimited history, `0` disables history, and a positive value sets the maximum number of lines |

The profile selector in the toolbar controls the profile used by the next new tab. A tab context menu provides **Change profile**, and right-clicking inside the terminal provides **Profile**, for that individual tab. The selected profile immediately updates its color scheme, background image, font and scrollback without recreating the QTermWidget or restarting its shell. The tab title and profile-based tooltip fields follow the newly selected profile.

Shell executable, shell arguments, initial working directory and environment are launch-time settings. Changing profile on an existing tab does not alter those values or restart the running process; they take effect when a new terminal is created. The toolbar selector remains independent and continues to choose the profile for the next new tab.

The terminal context menu also contains **Full profile**, with the same list of
profiles. Unlike Profile, Full profile asks for confirmation before replacing the
current session in the same tab. It starts a fresh shell with the selected
profile's executable, arguments, initial directory, environment and runtime
settings. The existing session remains until the replacement shell has started;
a failed launch leaves the original terminal intact. A successful replacement
terminates the old session and discards its terminal contents and scrollback.
The ordinary Profile action remains non-restarting.

The terminal context menu also provides **Change font** (the complete Qt font
picker), **Scrollback settings** (unlimited, limited, or disabled), Copy and
Paste. Font and scrollback changes affect only that running terminal; they do not
modify the saved profile or restart the shell. Changing to another profile
reapplies that profile's runtime settings. Reducing or changing the history mode
can discard old history.

Profiles do not store or replay an arbitrary previous command. If a future startup-command feature is added, it must be explicit, separately configurable and must not be used for crash recovery.


## Terminal tab lifecycle

- A terminal tab is removed automatically when its shell process finishes.
- Middle-clicking a tab closes that tab, including over a visible close button, independently of the close button display preference. The same close path is used by the tab close button and the File menu.
- A terminal is configured before it is started so the application can connect its lifecycle signals before a short-lived command exits.


## Color scheme compatibility

QakeTerm discovers QTermWidget color schemes and Konsole `.colorscheme` files in
XDG data locations. The profile editor can import a `.colorscheme` file into
`${XDG_DATA_HOME:-~/.local/share}/qaketerm/color-schemes/` and shows a palette
preview before it is used. Imported file paths are stored in the profile so the
selected scheme remains resolvable even if QTermWidget has already cached its
system scheme list during the current process.

QTermWidget reads the standard foreground/background and ANSI palette entries
from the Konsole format. QTermWidget 2.1.0 does not apply the Konsole
`[General] Wallpaper=` entry itself, so QakeTerm reads and validates that
optional image path and passes it to QTermWidget through its public background
image API. Blur and other Konsole-specific display effects remain unsupported.
KDE Frameworks are not required for discovery, import or parsing.

When a profile uses **System theme**, QakeTerm generates a small runtime
`.colorscheme` file from the active Qt application palette (`Text` as terminal
foreground and `Base` as terminal background). Existing system-theme terminals
are updated when the application palette changes. Selecting an explicit
QTermWidget or Konsole scheme overrides the system palette. The separate
**QTermWidget default** entry retains the widget's built-in white-on-black
palette.

## Side tab layout

When tabs are placed on either side, **View → Side tab layout** offers vertical
native tabs or horizontal buttons. Horizontal buttons use the same scrollable
panel of native `QToolButton` controls on the selected side of the QTabWidget,
separated by a user-resizable QSplitter. The panel width is shared between the
left and right positions and persisted in `ui.ini`. Each row fills the available
panel width and takes its natural height from the active Qt style and font. Long
titles are elided for display while the full title remains in the tooltip.

The panel supports activation, drag reordering, middle-click close, close-button
visibility modes, context-menu rename and F2/double-click rename. Its buttons,
close icons, scrollbar and splitter use the active Qt style and palette. Bottom
tabs continue to use the native QTabBar. The horizontal/vertical side-layout
preference is stored separately from tab placement and remains available when
the tab bar is moved between the left and right edges.

## Terminal appearance preferences

The **View → Terminal padding…** preference sets the terminal's inner margin
on all sides in logical pixels (0–30, default 6). It applies to all existing
and new terminals immediately, without changing their profiles or colors.

**View → Tab close buttons** offers Hidden, On hover (default), and Always.
Each tab keeps a fixed-size close-button slot, including when its glyph is
hidden, so hovering and selecting tabs do not shift their labels or resize
rows. The middle mouse button closes tabs in all three modes and positions.
Both preferences are global UI settings persisted in `ui.ini`.


## System theme

The System theme profile choice uses the active Qt widget palette: `QPalette::Text`
for terminal foreground and `QPalette::Base` for terminal background. The generated
QTermWidget scheme is versioned and validated before reuse. Existing System-theme
terminals are updated when the application palette or Qt style changes. Explicit
QTermWidget or Konsole schemes are not overwritten.


## Terminal background images

A profile can select an explicit image file for the terminal background. If the
profile image path is empty and an explicit `.colorscheme` is selected, QakeTerm
looks for `Wallpaper=` in its `[General]` section. Absolute paths, `~/` paths,
`file://` URLs and paths relative to the `.colorscheme` file are supported. The
image must exist, be readable and be decodable by Qt. An explicit profile image
always takes precedence over the scheme wallpaper.

QakeTerm passes the resolved image to QTermWidget's
`setTerminalBackgroundImage()` API. The profile display mode is passed through
`setTerminalBackgroundMode()` using QTermWidget's original-size (`None`), Stretch,
Zoom, Fit and Center modes. The default stored mode is Zoom. A missing, unreadable
or unsupported wallpaper is reported and ignored without invalidating the color
scheme or replacing its terminal palette. System theme and QTermWidget default
have no automatic wallpaper unless a profile image is explicitly selected.

## Automatic terminal titles

QakeTerm can use the title reported by QTermWidget (OSC 0/1/2) as one of its
selectable tab-label sources. For Bash profiles, the launch environment appends
a small command to the existing `PROMPT_COMMAND`. It emits
`user@host:working-directory` before each prompt and preserves the previous
`PROMPT_COMMAND` and its exit status. Other shells can provide their own OSC
title. QakeTerm does not scrape terminal output or parse `PS1`.

F2, double-click or the tab context menu can set a manual title. A manual title
suppresses automatic updates until **Use automatic title** is selected from the
context menu. If the selected source is not available yet, the profile name is
used as a fallback.


## Tab appearance

Global tab-title settings are available from **Settings -> Appearance** and
are stored in `ui.ini`. They select the button/tab label source, path format and
which fields appear in the tooltip. Supported label sources are:

- Working directory plus foreground process (default)
- Working directory plus shell
- Terminal title (OSC 0/1/2)
- Foreground process only
- Shell only
- Profile name

Path formats are home-relative (`~/project`), directory name only, relative to
home, and absolute. Tooltip fields can independently include the full working
directory, foreground process, shell, profile name, hostname and OSC title.

Each profile inherits the global tab-title settings by default. Disabling
**Inherit global tab title settings** enables a profile-specific source, path
format and tooltip field selection. These settings affect tabs created from
that profile; editing a profile does not change already-running terminals.

The foreground process is identified from QTermWidget's foreground process
group. QakeTerm reads the process name and current directory from Linux `/proc`;
it does not scrape terminal output or parse the shell prompt. Bash also emits
an OSC title before each prompt. A manual tab title remains in effect until
**Use automatic title** is selected from the tab context menu.
