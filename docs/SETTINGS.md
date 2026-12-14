# Application settings

Application-wide settings live in a dedicated **Settings** tab. The gear button
in the bottom toolbar opens the page. Clicking the button again activates the
existing page instead of creating duplicates.

The Settings tab is closable. When closed, its page is destroyed; opening it again
creates a fresh page at the first tab position. It is kept before terminal tabs
when users reorder tabs and is excluded from `Ctrl+Tab` / `Ctrl+Shift+Tab`
navigation. It does not own or start a terminal process.

## Sections

- **Profiles** opens the terminal profile editor.
- **Quake mode** enables the top-edge drop-down window, monitor selection,
  Follow mouse, geometry, animation duration and geometry adjustment step.
- **Keyboard shortcuts** opens the configurable application shortcut editor,
  including the global Quake toggle and geometry actions.
- **Appearance** contains terminal padding and tab-title settings.
- **Tabs** controls tab position, horizontal side-button layout and close-button
  visibility.
- **General** controls multiline-paste confirmation.

Application preferences are persisted in the existing `ui.ini`; terminal
profiles remain in `profiles.ini`. The refactor does not reset existing
preferences.

See [Quake mode](QUAKE_MODE.md) for global-shortcut and display-system details.
