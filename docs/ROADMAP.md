# Roadmap and priorities

## P0: usable terminal and reliable sessions

1. QTermWidget-based Qt 6 terminal window.
2. Editable profiles and profile-based creation of new tabs.
3. Tab bar placement left, bottom and right.
4. Persist manual tab titles and add close lock across every close path.
5. Ctrl+D/EOF protection while locked; a separate read-only mode.
6. Persistent PTY/session runtime and verified GUI crash recovery.

The current baseline implements profile-driven QTermWidget terminals, tab placement,
horizontal side-button-panel navigation on both edges, profile background images and automatic
shell-title display. Persistent PTY ownership, crash recovery, tab lock/EOF
protection and read-only mode remain P0 work.

## P1: desktop integration and monitoring

- Plasma 6 D-Bus API, global shortcut and Yakuake-style drop-down behavior.
- System tray and optional autostart.
- CPU/RAM tooltip based on the complete verified process tree.
- Split terminal views.

## Low priority / deferred

- Named workspaces and workspace switching.
- Konsole KPart.
- kitty integration (external provider only, if ever implemented).
- Other terminal providers.

These items must not delay the profile-driven QTermWidget baseline or persistent session work.
