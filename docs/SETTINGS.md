# Application settings

Application-wide settings live in a dedicated **Settings** tab. The gear button
in the bottom toolbar opens the page. Clicking the button again activates the
existing page instead of creating duplicates.

The Settings tab is closable. When closed, its page is destroyed; opening it again
creates a fresh page at the first tab position. It is kept before terminal tabs
when users reorder tabs and is excluded from `Ctrl+Tab` / `Ctrl+Shift+Tab`
navigation. It does not own or start a terminal process.

## Sections

- **Profiles** contains the complete terminal profile editor. Apply saves validated
  profiles; Revert changes restores the last saved profiles.
- **Quake mode** enables the top-edge drop-down window, monitor selection,
  Follow mouse, optional hide on focus loss, geometry, animation duration and
  geometry adjustment step.
- **Keyboard shortcuts** contains the shortcut editor directly, including the
  global Quake toggle and geometry actions. Apply is unavailable for conflicting
  shortcuts; Revert changes restores the last saved shortcuts.
- **Appearance** contains terminal padding, tab title source, path format,
  tooltip fields and the position of the optional CPU/RAM overlay. Changes
  are saved automatically.
- **Tabs** controls tab position, horizontal side-button layout, side-panel width
  and close-button visibility. Width changes and splitter drags save immediately.
- **General** controls multiline-paste confirmation and **Save and restore
  terminal session**. Disabling session persistence leaves existing terminals
  and locks untouched, stops snapshot updates and starts fresh next time.
  **Show system tray icon** and **Close window to tray** are independent,
  off-by-default preferences.

Profile and shortcut drafts are retained while navigating between settings
sections, but must be applied before closing the Settings tab to persist them.

Application preferences are persisted in the existing `ui.ini`; terminal
profiles remain in `profiles.ini`. The refactor does not reset existing
preferences.

## System tray

Enable **General -> Show system tray icon** to add the Qt system tray icon.
Left-click toggles the existing window, using the existing slide animation
in Quake mode. Its context menu offers Show / hide, New terminal, Settings
and Quit. The New terminal submenu lists saved profiles and updates whenever
profiles are saved. Selecting a profile opens a new tab using its full launch
and appearance settings without changing the toolbar's selected profile.
Hiding preserves the shell processes, tabs and locks. The resource overlay
pauses while the window is hidden.

Enable **Close window to tray** separately to hide on an ordinary window
close. The option only takes effect when the tray icon is usable. It does
not change explicit Quit (including the configured Quit shortcut), which
continues to require unlocking every locked tab. A rejected Quit from the
tray reveals the locked tab. With the tray disabled or unavailable, ordinary
close behavior remains unchanged. Disabling the tray preserves the close-to-
tray preference but makes it inactive.

A usable tray can also act as the recovery path for Quake mode when the global
shortcut is unavailable. Startup still hides automatically only after global
shortcut registration. If the tray is the only recovery path and its host
vanishes while QakeTerm is hidden, a two-second availability check restores
the window. This timer is inactive during normal visible use and does not
exist with the tray disabled. Tray and activation support depend on the
actual desktop environment; no additional KF or systemd dependencies are
introduced. Autostart is not part of this feature.

## Terminal resource overlay

Use `Ctrl+Shift+R` (configurable in Keyboard shortcuts), or **View -> Terminal
resource overlay**, to toggle the overlay for the current terminal tab.
Each tab remembers its opt-in only for the current QakeTerm run. The default
is off after startup, including restored session tabs. The configured corner
in **Appearance -> Resource overlay position** is saved in `ui.ini`.

Only the active, visible terminal is sampled, immediately on activation and
then every two seconds. Switching tabs, hiding/minimizing QakeTerm, selecting
Settings, or stopping the shell suspends that tab's sampler. Disabling the
overlay destroys its timer and sampler. There are no helper processes,
background threads, smaps/PSS scans or new runtime dependencies.

The Linux `/proc` snapshot includes the terminal's local shell/command and
its current descendants. CPU is the change in user+system ticks divided by
monotonic elapsed time (100% per fully busy logical CPU); the first CPU value
is unavailable until the second sample. RAM is the sum of resident pages
(RSS), not unique memory. Shared pages may be counted more than once. Very
short-lived or reparented jobs may escape sampling; remote SSH resource use
is not measured. Neither QakeTerm's own memory nor unrelated processes are
charged to the tab. Work scales with the number of visible local processes
while monitoring is active; a single `/proc` sweep is shared by the tree,
not repeated for individual descendants.

See [Quake mode](QUAKE_MODE.md) for global-shortcut and display-system details.
