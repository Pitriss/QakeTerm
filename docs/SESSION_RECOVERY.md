# Persistent session recovery

## Requirement

A QakeTerm GUI crash must not terminate a shell/session that the user expects to persist. Restoring tab labels, profiles and working directories alone does not satisfy this requirement.

## Single saved session (metadata)

QakeTerm saves one versioned `session.json` in its normal config directory.
The file contains the terminal tabs in visual order, stable tab IDs, the
active terminal, manual names, last known **local shell** working directory,
terminal kind, launch profile ID, appearance profile ID, shell program name,
font, scrollback limit, lock state and running/stopped state. The Settings
page is not a terminal and is not saved. Environment values, last commands,
process IDs, terminal contents and scrollback text are not persisted.

The file is written atomically, on explicit changes and at the existing
750 ms title refresh, only when metadata changes. A lifetime lock prevents
concurrent GUI instances from overwriting the same session. Invalid or
unsupported files are not overwritten. If all terminal tabs were closed,
the restored session is empty. A missing profile or working directory does
not silently launch a different profile or path.

Ordinary interactive local shells are restarted from the saved launch
profile and CWD; the saved appearance profile and font/scrollback are
applied separately. Edited profile definitions are read from profiles.ini.
Custom programs, SSH profiles and command arguments other than common
interactive/login flags require an explicit Start terminal action after
restoration. A stopped locked tab also requires explicit restart. No old
foreground command is reconstructed or replayed. A remote host's CWD is not
available through the local shell's /proc entry.

## Enable or disable session persistence

**Settings -> General -> Save and restore terminal session** is enabled by
default. Turning it off immediately stops both reading and writing the saved
session; existing tabs, locks and the last on-disk snapshot remain untouched.
The next launch opens a fresh terminal. Turning it on again saves the current
layout (after validating the old snapshot), rather than reopening old tabs in
the running GUI. The preference is saved in `ui.ini`. An unavailable or corrupt
session file is not overwritten. Close locking is independent of persistence.

## Close lock

Lock tab is available in the terminal and tab context menus. The lock glyph
replaces the cross in the same button slot and remains visible even when
unlocked close buttons are hidden. The glyph is a non-closing indicator;
use the context menu to unlock. A locked tab rejects middle click, close-tab
shortcuts, Ctrl+D key input anywhere in its terminal, and live Full profile
restarts. Normal application quit/window close is refused while any tab is
locked. Hiding the Quake window remains possible.

For supported interactive local Bash profiles, the launch environment defines
Bash exit/logout functions which consult an owner-private, per-terminal lock
marker containing the original shell PID. Ordinary `exit` and `logout` are
refused without restarting that Bash process. Unlocking restores their normal
operation. No commands are injected into a running foreground program and no
shell startup file or system setting is changed. The PID check leaves nested
shells, scripts and subshells free to exit.

This is protection against ordinary close actions, not a security boundary or
persistent PTY ownership. Other shells, direct SSH/command profiles, user startup
code that replaces the guard, explicit builtin bypasses, exec, signals, process
crashes and external termination can still stop the process. A terminal that
terminates despite the lock leaves a stopped tab with an explicit Start terminal
button; the old process is never silently replaced or replayed. The tooltip
identifies whether the local Bash guard is configured.

## Current limitation

The initial QTermWidget integration starts and owns its terminal process/PTY.
Metadata recovery is not persistent PTY recovery. A GUI crash can terminate
its direct shell and jobs. GNU Screen can host independent sessions from the
start. Migrating a live PTY using reptyr is experimental and needs a separate
proof that the shell survives disposal of the original QTermWidget. Do not
modify system ptrace policy or require root to enable a transfer. No Screen
provider or migration action is enabled in this metadata-only stage.

## Proof-of-concept acceptance tests

1. Start a shell through the candidate session runtime.
2. Start a long-running foreground process and record its verified process identity.
3. Kill the GUI with SIGKILL.
4. Confirm the shell and foreground process remain alive.
5. Start a fresh GUI and reconnect to the exact same session generation.
6. Verify input, output, resize, scrollback and process monitoring.
7. Repeat with provider failure and concurrent reconnect attempts.
8. Verify that a reboot restores workspace metadata but does not replay the previous command automatically.

## Candidates

Compare a small unprivileged QakeTerm PTY broker with an existing persistent session manager such as tmux. Do not select one based on assumptions. Keep provider-owned PTYs for sessions that do not request persistence.
