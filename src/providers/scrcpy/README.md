# Android scrcpy provider (experimental)

This optional Qt module integrates the tested v8 scrcpy/X11 PoC into ordinary
QakeTerm session tabs. The original PoC is retained unchanged for comparison.
It requires an X11 Qt session, XCB, XTest, scrcpy (tested PoC: 5.1) and ADB.
Neither the core nor this module downloads or installs a scrcpy distribution.

Build from the project root using `-DQAKETERM_BUILD_SCRCPY_PROVIDER=ON`.
The resulting module is in `session-providers/` in the build tree. For a local
test set `QAKETERM_PROVIDER_PATH` to that directory. Optionally set
`QAKETERM_SCRCPY_PATH` to the executable of a portable distribution, or select
it in the Android dialog. The dialog remembers the last executable and device
serial in Qt application settings. ADB is selected from the explicit ADB
environment variable, then beside scrcpy, then PATH. A local scrcpy-server is
used when present unless SCRCPY_SERVER_PATH was explicitly set. No credentials
or device contents are saved. The module lists authorized devices; an open tab
reserves its serial within this QakeTerm process until the tab is destroyed.

Open New session > Android (scrcpy), choose a device and press Open session.
Press Start scrcpy inside the tab. Display off/on uses the tested shortcuts;
Audio starts/stops a separate windowless scrcpy process. Switching or hiding
tabs does not stop either process. Closing a tab stops its own processes; the
provider refuses closure if they cannot be stopped. No global ADB kill-server
or process-name kill is used. A unique window title identifies each launch.

The tested 2500 ms initial embedding delay is retained with a 30 s timeout.
A standalone SDL window may briefly be visible during initial startup; audio
toggling never recreates it. X11 tab switching/Quake behavior still needs
runtime verification in the integrated app. No provider session persistence,
automatic reconnect, Wayland support or Debian package is implemented yet.
To install just the provider after building, use CMake's `scrcpy-provider`
install component. It is excluded from a normal core install.
