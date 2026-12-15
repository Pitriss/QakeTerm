# Keyboard shortcuts

Application shortcuts can be edited from the **Settings -> Keyboard shortcuts** section.
The editor shows the current sequence for each action, provides a per-action
Clear button, and can restore all defaults. Empty sequences disable their
associated action. Application shortcuts take precedence over terminal input
while the QakeTerm window is active, so avoid assigning combinations that you
want the shell or a terminal application to receive.

## Defaults

| Action | Default shortcut |
| --- | --- |
| New tab | `Ctrl+T` |
| Close current tab | `Ctrl+Shift+W` |
| Next tab | `Ctrl+Tab` |
| Previous tab | `Ctrl+Shift+Tab` |
| Rename current tab | `F2` |
| Toggle terminal resource overlay | `Ctrl+Shift+R` |
| Quit application | Platform-standard Quit shortcut |
| Manage profiles | None |
| Toggle multiline paste confirmation | None |
| Tab title settings | None |
| Terminal padding | None |
| Keyboard shortcuts | None |

`Ctrl+W` is intentionally not the default close-tab shortcut because terminal
applications use it for word editing. `Ctrl+Shift+W` closes the current tab.

Shortcuts use Qt's portable `QKeySequence` text representation and are stored
in the `shortcuts` group of the existing `ui.ini` file. Existing installations
without shortcut entries receive the defaults. An explicitly empty value stays
disabled. The editor rejects duplicate sequences and prefix conflicts before
saving. Window-scoped shortcuts remain available while a terminal child widget
has focus.

The platform-standard Quit shortcut is resolved by Qt for the current desktop
platform; it is not forced to a hard-coded key combination.
