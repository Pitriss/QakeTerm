# Native VNC provider (V10, experimental)

Optional Qt6 Widgets session provider; it does not launch a viewer or embed
another application's window. It works independently of X11 reparenting.
The VNC desktop is rendered directly in a QWidget in the normal QakeTerm tab.

## Building

From the repository root, configure the existing build directory with
`-DQAKETERM_BUILD_VNC_PROVIDER=ON`; defaults remain unchanged when OFF.
Requires Qt6 Network as well as Widgets, a C/C++ toolchain, git, and zlib
development headers. JPEG support is optional when detected by upstream.
No distribution libvncclient/libvncserver package or external VNC viewer is
needed. The CMake build fetches LibVNCServer at the immutable post-0.9.15 upstream commit
`f4c879641719d4d88c6fbc8ffbd4ac8790a97ac6` (2026-12-17), compiles the client as a PIC
static library and links it into the provider. The upstream server, examples,
tests and install rules are excluded. This is a source-bundled build at
configure time, not a checked-in copy of the upstream tree. The pin contains
upstream fixes for CVE-2026-44988 and CVE-2026-50538, which are missing from
the 0.9.15 release. This is not a security audit.

For an offline build, obtain and verify that revision beforehand and configure
with `-DFETCHCONTENT_SOURCE_DIR_QAKETERM_LIBVNCSERVER=/absolute/path/to/source`.
That explicit override trusts the supplied source tree. Normal configuration
requires GitHub access once and reuses the downloaded tree.

The module is written to `<build>/session-providers/`.
Use `cmake --install <build> --component vnc-provider` for separate installation.
It is not part of the ordinary core-only install. The module statically links
GPL-2.0-or-later LibVNCClient; distribute the module in compliance with the GPL,
including corresponding source/build instructions and license notices.
The install component includes the upstream COPYING document.

## Connecting

Choose New session > Remote Desktop (VNC), or add an entry in Session manager.
Host and real TCP port are separate fields (5900 default; display :1 usually
uses 5901). IPv4, IPv6 and DNS hostnames are supported. Usual profiles contain
only host, port, authentication mode, view-only, clipboard and display mode.

Initial support is for **unencrypted classic RFB**: VNC password authentication
or explicit no authentication. No TLS/VeNCrypt, SASL, username authentication,
SSH tunnel creation or certificate verification is provided in V10.
Use only a trusted network or a separately established authenticated VPN/SSH
tunnel to the server. Classic VNC password authentication is weak and does
not encrypt framebuffer, keyboard, mouse or clipboard traffic. A password is
limited to 1–8 UTF-8 bytes; the client rejects longer passwords instead of
silently truncating them. RFB 3.3 can select its own security scheme; mismatches
are rejected after negotiation before displaying the desktop.

The password editor uses the V9c Secret Service backend (`secret-tool`,
available in Debian/Devuan's libsecret-tools). KeePassXC can supply this
service if its Secret Service integration is enabled. Saving is explicit;
passwords are not placed in the profile, process argv or logs. Credential keys
are scoped by QakeTerm configuration path and normalized host/port, so
profiles for the same endpoint share the stored credential. Leave a profile
password blank to keep it, or select Remove stored password on Save.
Failure to access the store does not silently fall back to plaintext.
After a connection failure, Connect prompts for a new password so an invalid
stored password does not prevent reconnecting.

The connection has a dedicated worker thread. Host lookup is asynchronous,
TCP connection attempts have an overall five-second deadline, and a duplicate
socket allows cancellation of stalled reads/writes. The GUI receives the
latest copied frame, not an unbounded queue of frame events. Remote size
changes are accepted within a 16384-pixel dimension / 32-Mpixel limit.

Fit preserves aspect ratio; uncheck Fit to window for 1:1 scrolling. Keyboard,
mouse and wheel are sent while the canvas has focus (desktop-global shortcut
interception and composed IME input are not supported). Held inputs are
released when focus is lost or the tab is hidden. View-only disables all
outgoing input and clipboard transfer. Optional clipboard transfer is
explicit via buttons, not automatic: UTF-8 when negotiated, otherwise classic
Latin-1. A separate full-screen mode is not included in this initial version.

## Tests

With BUILD_TESTING enabled, CTest includes VNC options/form/input mapping,
Qt plugin ABI loading and a small localhost RFB peer testing actual frame
delivery, basic password challenge/response, keyboard/mouse messages,
view-only suppression, classic clipboard exchange and cancellation during an incomplete handshake.
The synthetic peer is not a replacement for interoperability testing against
the user's real VNC server or a real Secret Service installation.
