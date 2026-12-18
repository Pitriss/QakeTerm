# RDP provider (experimental)

Optional X11 provider for FreeRDP 3. The RDP client is a separate process;
QakeTerm does not implement RDP itself or link to a particular FreeRDP SDK.
On Debian 13/Devuan 6 install `freerdp3-x11` (`xfreerdp3`). The older,
unmaintained `rdesktop` client is not used by this provider. The executable
may be overridden for local testing using an absolute `QAKETERM_RDP_PATH`.
The provider itself requires Qt6 Widgets and XCB development files only.

Configure from the project root using `-DQAKETERM_BUILD_RDP_PROVIDER=ON`.
The module is produced in the build tree's `session-providers/` directory.
It is excluded from a normal core install. To install it separately, use
`cmake --install <build-directory> --component rdp-provider`.

Choose New session > Remote Desktop (RDP) for a one-off connection, or add
an RDP profile in the Session manager. Durable fields are host, port,
username, optional domain, keyboard layout (empty for automatic or an RDP
hexadecimal layout ID such as `0x00000405` for Czech), certificate policy,
local audio and clipboard sharing (`on` or `off`, default `off`). Both the
quick connection dialog and saved profile editor use checkboxes for audio and
clipboard, radio buttons for certificate policy, a numeric port control and
an editable keyboard layout selector (Automatic, Czech, English US, or a
custom hexadecimal ID). The stored profile keys and values are unchanged.

For Windows domain credentials, enter `DOMAIN\login` in Username and leave
Domain empty, or enter `login` and `DOMAIN` in the separate fields. Both forms
are normalized to `/u:login` and `/d:DOMAIN`. A matching duplicate domain is
accepted; conflicting domains are rejected. `login@domain` is also accepted
with an empty Domain field and passed unchanged to FreeRDP. The profile UI
hints use a separate optional interface; existing providers retain their text
fields and their original ABI.

## Passwords

The direct connection dialog and the saved-profile editor contain a masked
Password field and a Remember password checkbox. Entering a password in the
direct connection dialog avoids a second password prompt. A saved connection
can use an existing password or ask for one on first connection. If the
password is remembered, subsequent connections use the password store; a failed
connection prompts again on manual retry. A password is never part of profile
options or `connections.json`.

Install the optional runtime dependency `libsecret-tools` to remember passwords.
It uses the active freedesktop Secret Service implementation, e.g. KeePassXC
with its Secret Service integration enabled and an exposed, unlocked database
group, or a compatible desktop keyring. QakeTerm does not select or change the
system's Secret Service provider. In KeePassXC, unlock the database and allow
access if prompted. Normal one-time password entry does not require the helper.
No insecure fallback is available. The operation has a 60-second timeout and
can be cancelled; a failed/cancelled request does not confirm whether the store
performed the operation. KeePassXC can request access confirmation for each
helper invocation.

A SHA-256 reference is derived from the configuration directory, RDP host,
port, normalized domain and username. Equivalent DOMAIN\login and separate
domain/user fields share the credential. Profiles with the same identity share
one credential; different configuration directories and account identities are
isolated. A blank password in the profile editor retains the existing secret;
select Remember password and enter a new password to update it. To remove it,
use the Remove stored password on Save checkbox or the Forget password button
in a tab. Unlock the password store before removal. Removing a connection
profile itself does not delete shared credentials. Changing the host/account
selects a different credential; old credentials remain in the password store.
Password-store writes on profile edit occur after saving the non-secret profile;
if the write fails, the connection is still saved and a separate error is shown.
Empty passwords and control characters are not supported by FreeRDP's line-based
argument protocol.

Certificate policy `deny` rejects untrusted/mismatching certificates. To
connect to a self-signed server without an established trust relationship,
`tofu` is an explicit choice with a confirmation before connecting. It
accepts the first certificate unverified and refuses later changes according
to FreeRDP's certificate store. `ignore` is deliberately not available.
Legacy standard RDP security is disabled; TLS and NLA remain negotiable.
Do not use TOFU on an untrusted network without independently checking the
server. Client certificate storage is managed by FreeRDP, not QakeTerm.

The only actual process argument is `/args-from:stdin`; the provider sends
one FreeRDP option per line via QProcess stdin, including the credential,
then closes the pipe. QakeTerm never writes a password into a configuration
file, command line or application log. The optional credential helper receives
passwords through stdin and retrieves them through stdout; it persists them
only through Secret Service. Transient password copies are cleared where
possible; this is not a guarantee of erasure from all process memory. Raw FreeRDP output
is consumed but not logged or displayed; only fixed known diagnostic codes
and the exit code are exposed in the session. No shell is used.

FreeRDP is started using `/parent-window` and a private native X11 host.
The provider validates the direct child and `_NET_WM_PID` before resizing
it to fit the host. Smart sizing scales the initial desktop resolution;
server-side dynamic resolution is not enabled. Mouse entry into the RDP
window requests focus when the QakeTerm window is active; use Focus desktop
if necessary. No global keyboard/mouse grabs or fullscreen toggles are
requested. Switching or hiding the tab does not intentionally disconnect
it. Closing the tab stops only its own client. If a native host ID changes
(e.g. when window mode is recreated), the client is stopped and the tab
allows manual reconnect rather than attempting to adopt another window.

This first implementation does not support Wayland, a gateway, smart cards,
automatic reconnect or restoration of open RDP sessions after QakeTerm exits.
The XCB helper has an isolated synthetic-window test (registered when
xvfb-run and xauth are available); the parameter test needs Qt6 Core. Live
FreeRDP login, mouse/keyboard input, resizing and Quake mode must be tested
on an actual RDP server before declaring the provider production-ready.
