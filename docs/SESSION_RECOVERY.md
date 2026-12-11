# Persistent session recovery

## Requirement

A QakeTerm GUI crash must not terminate a shell/session that the user expects to persist. Restoring tab labels, profiles and working directories alone does not satisfy this requirement.

## Current limitation

The initial QTermWidget integration starts and owns its terminal process/PTY. It has not been proven to survive forced GUI termination or to support reattachment by a fresh QakeTerm process. Treat crash recovery as not implemented.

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
