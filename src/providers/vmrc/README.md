# VMware Remote Console provider (experimental)

This optional Qt module integrates the tested standalone VMRC/X11 embedding
PoC. It does not modify the terminal backend or install VMware software. Build with `-DQAKETERM_BUILD_VMRC_PROVIDER=ON`.
The module requires the Qt xcb platform and libxcb development files.

For a local test set `QAKETERM_PROVIDER_PATH` to the build's `session-providers`
directory. Open a console normally in VMRC, wait for the guest display, then
choose New session > VMware Remote Console (VMRC). Refresh, select the console
and click Embed. The optional Show all windows checkbox exposes other desktop
windows; choose only an intended console. Already attached XIDs are reserved
across all VMRC tabs in this process. The automatic tab title follows the
console's title; known VMRC product-name decorations are removed and [VMRC]
is appended to meaningful console names.

Switch tabs and hide/show QakeTerm without stopping the VMRC process. Detach
releases the foreign window and returns it to the desktop; closing the tab or
quitting QakeTerm uses the same detach path. Failure to detach safely vetoes
ordinary closure. An externally closed console returns the tab to its selector.
An abnormal host crash is not guaranteed to preserve the external window.
No external VMRC process is terminated by this module.

## URI handler

The optional module can launch a console with `qaketerm --vmrc <URI>`.
A secondary handler invocation forwards the request to the first QakeTerm
instance using the same configuration directory over the session D-Bus;
if no instance exists, it starts one. A rejected or ambiguous D-Bus call is
not retried because VMRC tickets may be single-use. The actual VMware
executable is found on PATH or via `QAKETERM_VMRC_PATH`; it is invoked directly
with the original URI as one argument, without a shell or recursive xdg-open.
The core and provider do not log or persist the URI or its ticket. As with
ordinary VMRC CLI launches, the URI may be visible in local process arguments
or D-Bus traffic; do not paste actual tickets into shell history or bug reports.

Automatic embedding snapshots the WM client list before launch (including
minimized windows). It considers only new, normal, non-transient VMRC windows
with a meaningful title and PID associated with the launched process or its
live descendants. The candidate must remain unique for 1.6 seconds. A new
unassociated window, ambiguity, a missing WM snapshot, or a 90-second timeout
falls back to manual selection. An existing/reused VMRC process or a launcher
that exits before the child is identifiable may require manual attachment.
Automatic selection waits while its QakeTerm tab is hidden. Manual selection
cancels the automatic attempt without stopping the VMware process. Concurrent
URI launches are rejected while one automatic attempt is pending; a fresh link
can be opened once the previous attempt completes. VMRC remains an independent
process and detaching/closing the tab does not terminate it.

The `vmrc-provider` install component installs the module and a desktop
association `io.github.pitriss.qaketerm.vmrc.desktop`. It is excluded from a
normal core install. It does not set the system default handler. For a test
build, run `bash tools/qaketerm-vmrc-dev-handler.sh` from the project root.
It creates a separate user-local desktop entry with the development binary,
provider path and isolated test configuration. Explicitly select it using
`xdg-mime default io.github.pitriss.qaketerm.vmrc-dev.desktop x-scheme-handler/vmrc`
after recording the previous default using `xdg-mime query default
x-scheme-handler/vmrc`. Restore the original default after testing if needed.
Session persistence, separate Debian packages and Wayland remain future work.
