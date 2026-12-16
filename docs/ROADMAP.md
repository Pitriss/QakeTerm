# Roadmap and priorities

## P0: usable terminal and reliable sessions

1. QTermWidget-based Qt 6 terminal window.
2. Editable profiles and profile-based creation of new tabs.
3. Tab bar placement left, bottom and right.
4. Single-session metadata recovery, persistent manual names and close locking (implemented).
5. Ctrl+D protection and ordinary local Bash exit/logout guard (implemented); separate read-only mode remains open.
6. Persistent PTY/session runtime and verified GUI crash recovery.

The current baseline implements profile-driven QTermWidget terminals, tab placement,
horizontal side-button-panel navigation on both edges, profile background images,
automatic shell-title display, a closable Settings tab and configurable shortcuts.
Single-session metadata recovery, persistent manual names and close locking
are implemented. Locked tabs block normal close paths and Ctrl+D; ordinary
local Bash exit/logout is guarded without restarting the shell. Abnormal process
termination retains a stopped tab for explicit restart. Persistent PTY ownership,
verified process recovery, optional Screen integration/migration and read-only
mode remain open. Screen work is deferred for now.

## P0: Quake mode and desktop workflow

- [x] Refactor application configuration into the closable Settings tab with internal sections.
- [x] Animated top-edge drop-down mode on X11 with an X11 global key grab; Wayland uses XDG Desktop Portal for the global toggle and remains compositor-positioned.
- [x] Configurable geometry, animation speed, monitor selection and Follow mouse behavior.
- [x] Geometry adjustment shortcuts.
- [x] Optional system-tray integration, click-to-toggle and close-to-tray; desktop validation pending.
- [x] Native amd64 and arm64 package/test CI; v0.1.0 passed on Debian 13 and Devuan 6.

## P1: desktop integration and monitoring

- Optional autostart.
- [x] Opt-in CPU/RAM overlay for the active visible terminal, with configurable position and two-second sampling.
- Optional further process-monitoring improvements.
- Split terminal views.

## Low priority / deferred

- Named workspaces and workspace switching.
- Konsole KPart.
- kitty integration (external provider only, if ever implemented).
- Other terminal providers.

These items must not delay the profile-driven QTermWidget baseline or persistent session work.
