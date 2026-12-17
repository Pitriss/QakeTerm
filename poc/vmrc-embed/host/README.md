# VMware Remote Console embedding PoC (X11)

This standalone Qt 6 Widgets executable tests embedding an already open VMware
Remote Console (VMRC) X11 client window. It does not modify QakeTerm's production
code, register a URI handler, launch VMRC, or handle connection credentials.

## Build

From the QakeTerm repository root on Debian 13 (Qt 6, X11/XCB):

```sh
cmake -S poc/vmrc-embed/host -B .tmp/vmrc-host -DCMAKE_BUILD_TYPE=Debug && cmake --build .tmp/vmrc-host --parallel 4
```

Dependencies: CMake, C++17, Qt6 Widgets development files, pkg-config, libxcb1-dev.
No Q_OBJECT/AUTOMOC is required. The build directory may be a symlink.

## Test

1. Open a VM console normally from vSphere or VMRC and wait for the guest display.
2. Start `.tmp/vmrc-host/qaketerm-vmrc-host` in the same X11 session.
3. Refresh the list, select the actual console (not a login dialog), then Embed.
   If the default VMware/VMRC title/class filter misses it, use Show all windows.
4. Check for an embedded guest display and the X11 ancestry verification message.
5. Click the guest display, test keyboard, mouse, and resizing. Check whether
   VMRC toolbars or dialogs remain outside the host.
6. Click Detach and check that VMRC remains accessible as a separate window.
   Embed again and close the host; verify the external console survives.

The host does not terminate external processes. This is intentional because the
first PoC attaches to an existing session, whose process may own other consoles.
Window IDs are discovered from the X11 window manager's _NET_CLIENT_LIST. The
actual embedding is via QWindow::fromWinId and QWidget::createWindowContainer.
The host independently checks native X11 parentage with XCB. Detachment is an
experimental operation; a clean exit attempts to reparent and remap the window.
A forced host termination is not guaranteed to preserve the external window.
VMRC compatibility, rendering, focus, guest input and lifecycle are runtime tests.
