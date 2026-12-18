# Session provider API (experimental v1)

QakeTerm continues to use its existing QTermWidget implementation and terminal
session store. The optional provider API adds ordinary, movable non-terminal
widgets without introducing X11, ADB, VMRC, RDP or VNC dependencies into the core.

A trusted Qt module implements `SessionProvider` using `Q_INTERFACES` and
`Q_PLUGIN_METADATA(IID QAKETERM_SESSION_PROVIDER_IID)`. It supplies a stable ID,
a display name and a new QWidget for each requested session. Keep all device,
protocol and process handling inside the provider. The core manages tab
placement, activation, titles, close locks and lifecycle. Set the widget's
window title to update the automatic tab title; never expose credentials or
short-lived connection tickets in a title or log.

The core sends the content widget a close event when the user closes its tab
or quits. A provider may ignore that event if safe cleanup is not possible.
Its destructor must also clean up owned resources on forced shutdown. Hiding
the application or changing tabs is not a request to stop the session. On quit,
locked tabs are checked first; if a provider refuses to close, previously
closed providers remain closed and the application stays open. Do not delete
the content widget or its parent from provider code. No hot-unload is supported.

Modules are searched in the configured installation library directory under
`qaketerm/providers`. The explicit `QAKETERM_PROVIDER_PATH` environment variable
replaces this directory for local development. Only trusted, ABI-compatible
plugins should be placed there. The ABI is experimental; build modules against
the matching core version and Qt toolchain.

The test-only Demo module is built with BUILD_TESTING and is not installed.
Point QAKETERM_PROVIDER_PATH at `tests/session-providers` inside the build tree
to exercise the New session menu and toolbar button. Try changing the provider
title, manually renaming a tab, reordering it, locking it, switching tabs and
refusing closure through the demo checkbox. Without installed providers, the
menu/button is absent and the ordinary terminal UI is unchanged.

Provider tabs are intentionally not saved or restored by the terminal session
store in this phase. The working PoCs remain unmodified.

The optional `SessionUriProvider` interface extends the existing ABI without
adding virtual methods to `SessionProvider`. `--vmrc` requests are accepted
only by the VMRC provider via the configuration-scoped session D-Bus router.
The original URI is validated and passed as a single string without logging
or storing it. A provider with no URI extension remains usable via New session.

## Saved connections (Session manager)

Open New session > Session manager. This is a regular, closable tab; it is
available even when optional providers are not installed. Use New to choose a
provider, name the connection and optionally assign a group. Double-click a
saved entry or select Open. Edit and Remove change only the saved definition,
not an already running session. Reload rereads the file after an external edit.

Profiles live in `connections.json` in QakeTerm's existing config directory.
They do not change terminal `session.json`. The versioned JSON file is written
atomically under a lock, and invalid or concurrently modified files are never
silently replaced. Missing providers do not cause saved entries to disappear.

The optional `SessionProfileProvider` extension supplies its own settings fields
and validation and creates a session from those values. It does not change the
existing provider or URI ABI. Fields are for durable non-secret settings only.
This version supports an Android device serial and optional scrcpy executable,
and an existing VMRC console name. Android Open attempts to start the selected
serial. A VMRC bookmark attaches only if an exact, unique eligible open console
is found; otherwise it opens a session with manual selection. It cannot create a
new vSphere connection without a fresh URI. No URI tickets or passwords are
stored, and connections are not automatically launched at application startup.

## Instance ownership and VMRC startup

One GUI instance owns each QakeTerm configuration directory. A normal second
launch activates the primary via the session D-Bus router; an isolated
`XDG_CONFIG_HOME` remains independent. A lifetime `instance.lock` also protects
against concurrent use of the same configuration without D-Bus. Without a
working session bus the primary can run, but activation and VMRC URI forwarding
are unavailable. Quit old development builds before upgrading the router.

The `--vmrc` invocation copies and clears its URI argument, starts a detached
GUI **without the URI** if needed, waits for the router to be ready and sends the
request once to the resolved unique bus owner. The main process never receives
the URI in its command line. The unchanged proprietary VMRC client still needs
the URI as its own launch argument. Other local processes with appropriate
permissions may be able to observe the initial launcher/client arguments or
D-Bus traffic; this is not a guarantee of system-wide ticket secrecy.

## Optional RDP provider

Enable `QAKETERM_BUILD_RDP_PROVIDER` to add FreeRDP 3/X11 remote desktop tabs
and saved RDP connections. See [RDP provider](../providers/rdp/README.md) for
runtime requirements, certificate policy and the initial integration limits.

## VNC provider

The optional native VNC module is built with
`-DQAKETERM_BUILD_VNC_PROVIDER=ON` using pinned LibVNCClient source, with no
external viewer. It implements the existing profile, UI-hints and transient
credential interfaces. See [VNC provider](../providers/vnc/README.md) for
build, separate installation, authentication and transport limitations.
