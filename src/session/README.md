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
