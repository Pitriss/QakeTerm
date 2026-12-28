# SSH provider and qts-cli

Configure with QAKETERM_BUILD_SSH_PROVIDER=ON. The release package
qaketerm-provider-ssh installs the provider, qts-cli and its AskPass helper.

Create an SSH entry in Session Manager with server, login, port, optional
password and a terminal profile selected by name (stored as its stable ID).
An optional Display hostname supplies a short label for hostname-based
automatic tab titles without changing the SSH destination, credentials or
arguments. It replaces only the hostname portion of formatted and recognized
OSC titles, preserving paths and application titles. The original detected hostname remains in the tooltip when
the hostname tooltip field is enabled. For connections opened from an
ordinary shell, an alias is applied on detection only if saved profiles
matching the explicit SSH endpoint agree on the label.

If a remote Bash shell does not emit title sequences, enable Automatic remote
titles (Bash) in Advanced SSH options. Reconnect to load a temporary prompt
and command hook through the SSH PTY. It does not write or modify remote shell
startup files; the transient interactive Bash reads the usual login startup
files before installing the hook. It is not a true Bash login shell, and
existing DEBUG traps are left intact (so command reporting may be unavailable).
Only simple command names are reported, not command arguments. This option is
off by default because it uses an explicit remote command. Non-Bash login
shells retain their own shell without the hook. SSH1, custom clients, forwarding
or no-PTY sessions, and SSH configurations with an existing remote command or
noninteractive session type continue to use their normal launch path.
A server of user@host fills the login automatically; a blank login and
the default port selection leave the choice to the SSH configuration.
The Advanced SSH options dialog contains protocol, custom client, key and
certificate file pickers, forwarding and additional flags. Quick connections
may also be saved. SSH opens in a native terminal tab and returns to the
selected local shell when disconnected. Restoring a terminal session starts
only the local shell.

CLI:
    qts-cli ssh list
    qts-cli ssh open "Group/Connection name"
    qts-cli ssh pick
    qts-cli ssh tab "Group/Connection name"
    qts-cli ssh pick-tab
    qts-cli sessions list
    qts-cli alias add qts
    qts-cli alias list
    qts-cli alias remove qts

The terminal context menu offers a searchable saved SSH picker for new
tabs and the current terminal. Session Manager also opens saved connections. The current-terminal
action stages an ID-based command at a supported local shell without
sending Enter or clearing existing input; execute it from an empty prompt.
It refuses to send input to a different foreground process. The CLI
`qts-cli ssh pick` opens the same picker directly from a local shell and
executes the chosen SSH connection in that terminal. Use `qts-cli ssh tab`
with a saved name, group path or UUID to open it in a new QakeTerm tab, or
`qts-cli ssh pick-tab` to choose it graphically. These commands require the
running QakeTerm instance and session D-Bus; they never start a second GUI
or insert commands into another terminal. Only the saved UUID is routed,
and the running GUI reloads and validates the connection before opening it.

Aliases are optional symlinks under ~/.local/bin, never overwrite unrelated
files, and require that directory on PATH.

For old SSH2 servers, Advanced SSH options has a per-connection Legacy
support checkbox (off by default). It appends RSA/SHA-1 host-key and public
key algorithms, group14/group1 SHA-1 key exchange, AES-128-CBC/3DES-CBC
ciphers and HMAC-SHA1 to the client's defaults. Only use it on connections
that require those older algorithms. Explicit additional SSH -o settings
override individual preset options. No SSH configuration files are changed,
host-key verification stays enabled.
The preset requires an OpenSSH-compatible SSH2 client that supports these
algorithm names; DSA-only devices need separately configured compatible clients
and options. SSH1 requires an explicitly configured compatible executable. Modern OpenSSH cannot use SSH1.

OpenSSH chooses its authentication normally, including keys and the SSH
agent. Existing forced authentication settings are ignored. A password in
the form is stored in Secret Service as an unclassified secret. The first
recognized prompt can use it after user confirmation, and the helper can
remember the login and private key passphrase separately. Exact recognized
login prompts can subsequently use the corresponding saved password.
Generic keyboard-interactive password prompts and key passphrase prompts require
confirmation because AskPass cannot reliably
distinguish local key prompts from keyboard-interactive text supplied by a
remote server. Unknown prompts (including OTP) are never auto-answered.
Host-key confirmations are never auto-answered. SSH1 clients and headless
CLI invocations may prompt in the terminal. No password is stored in
connections.json or placed in process arguments or environment variables.

Extra args are parsed with QProcess::splitCommand (double quotes for grouping),
not shell evaluation. Supported extra switches include -4/-6, -v, -C, -X/-Y,
-A, -J, -L/-R/-D, -N/-T/-t and selected -o compatibility and connection options.
Destination, alternative key and certificate paths have dedicated fields;
hidden host/credential overrides are rejected.


## Import a running SSH session

Right-click the terminal running SSH and choose Import running SSH
connection. The importer examines only the
foreground process group of that terminal and reads command-line arguments
only from an identified SSH client owned by the current user. It never
reads terminal contents, shell history, process environment, private key
contents or password-wrapper arguments. The existing editor opens for review
and save without disconnecting the live session.

Standard OpenSSH destination, login, port, explicit key/certificate paths,
legacy protocol and supported flags can be imported. Relative identity paths
are resolved from the running client's current directory. SSH configuration
itself is not copied. Unsupported flags, multiple key paths and remote
commands are omitted with a notice; unrecognized ambiguous switches,
rewritten process titles and unsupported SSH clients require manual entry.
Passwords must be supplied separately if desired.

## Groups and subgroups

Use New group to create a group (including an empty group) and select its
parent. Select an existing group and use Edit group to rename or move it.
All subgroups and connections move together; existing IDs and options do not
change. Groups cannot be moved into themselves or an existing group with the
same name. Drag connections and groups to move them through the hierarchy.
Only empty groups can be removed. Connection editors and quick
save expose group paths, and the SSH picker displays their hierarchy.

Group paths use slash-separated names. Existing ordinary group names are
unchanged; existing valid paths display as nested groups. Empty and explicit
groups are recorded in the optional groups array in connections.json.
Older QakeTerm builds can still read sessions, but if they rewrite the file
they may discard empty-group metadata.
