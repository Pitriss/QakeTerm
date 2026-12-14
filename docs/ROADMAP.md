# Roadmap and priorities

## P0: usable terminal and reliable sessions

1. QTermWidget-based Qt 6 terminal window.
2. Editable profiles and profile-based creation of new tabs.
3. Tab bar placement left, bottom and right.
4. Persist manual tab titles and add close lock across every close path.
5. Ctrl+D/EOF protection while locked; a separate read-only mode.
6. Persistent PTY/session runtime and verified GUI crash recovery.

The current baseline implements profile-driven QTermWidget terminals, tab placement,
horizontal side-button-panel navigation on both edges, profile background images,
automatic shell-title display, a closable Settings tab and configurable shortcuts.
Persistent PTY ownership, crash recovery, tab lock/EOF protection and read-only
mode remain P0 work.

## P0: Quake mode and desktop workflow

- [x] Refactor application configuration into the closable Settings tab with internal sections.
- [x] Animated top-edge drop-down mode on X11 with an X11 global key grab; Wayland uses XDG Desktop Portal for the global toggle and remains compositor-positioned.
- [x] Configurable geometry, animation speed, monitor selection and Follow mouse behavior.
- [x] Geometry adjustment shortcuts.
- [ ] Optional system-tray integration with click-to-toggle behavior.
- [x] Debian 13 amd64 and arm64 package/test CI configuration; hosted runs still require verification.

## P1: desktop integration and monitoring

- System tray and optional autostart.
- CPU/RAM tooltip based on the complete verified process tree.
- Split terminal views.

## Low priority / deferred

- Named workspaces and workspace switching.
- Konsole KPart.
- kitty integration (external provider only, if ever implemented).
- Other terminal providers.

These items must not delay the profile-driven QTermWidget baseline or persistent session work.
