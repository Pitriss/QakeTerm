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
- **Appearance** contains terminal padding, tab title source, path format and
  tooltip fields. Changes are saved automatically.
- **Tabs** controls tab position, horizontal side-button layout, side-panel width
  and close-button visibility. Width changes and splitter drags save immediately.
- **General** controls multiline-paste confirmation.

Profile and shortcut drafts are retained while navigating between settings
sections, but must be applied before closing the Settings tab to persist them.

Application preferences are persisted in the existing `ui.ini`; terminal
profiles remain in `profiles.ini`. The refactor does not reset existing
preferences.

See [Quake mode](QUAKE_MODE.md) for global-shortcut and display-system details.
