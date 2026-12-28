#include "QuakeX11Animation.h"

#include <QGuiApplication>
#include <QWidget>

#ifdef QAKETERM_HAVE_X11
#if QT_CONFIG(xcb)
#define QAKETERM_QUAKE_X11_NATIVE 1
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <algorithm>
#include <vector>
#endif
#endif

#ifdef QAKETERM_QUAKE_X11_NATIVE
namespace {

// EWMH: set the initial property on an unmapped window; ask the WM to
// change its state via ClientMessage once mapped. Never replace unrelated
// states such as ABOVE, STICKY or FULLSCREEN.
void setSkipTaskbar(Display *display, Window window, bool enabled)
{
    XWindowAttributes attributes{};
    if (!XGetWindowAttributes(display, window, &attributes)) {
        return;
    }
    const Atom stateAtom = XInternAtom(display, "_NET_WM_STATE", False);
    const Atom skipAtom = XInternAtom(display, "_NET_WM_STATE_SKIP_TASKBAR", False);
    if (attributes.map_state != IsUnmapped) {
        XEvent event{};
        event.xclient.type = ClientMessage;
        event.xclient.display = display;
        event.xclient.window = window;
        event.xclient.message_type = stateAtom;
        event.xclient.format = 32;
        event.xclient.data.l[0] = enabled ? 1 : 0; // EWMH ADD / REMOVE
        event.xclient.data.l[1] = static_cast<long>(skipAtom);
        event.xclient.data.l[3] = 1; // source: normal application
        XSendEvent(display, attributes.root, False,
                   SubstructureRedirectMask | SubstructureNotifyMask, &event);
        XFlush(display);
        return;
    }

    Atom type = None;
    int format = 0;
    unsigned long count = 0;
    unsigned long remaining = 0;
    unsigned char *data = nullptr;
    const int result = XGetWindowProperty(display, window, stateAtom, 0, 1024,
        False, XA_ATOM, &type, &format, &count, &remaining, &data);
    if (result != Success || remaining != 0
        || (type != None && (type != XA_ATOM || format != 32))
        || (count != 0 && !data)) {
        if (data) {
            XFree(data);
        }
        return;
    }
    std::vector<Atom> states;
    if (count != 0) {
        const auto *atoms = reinterpret_cast<const Atom *>(data);
        states.assign(atoms, atoms + count);
    }
    if (data) {
        XFree(data);
    }
    const auto existing = std::find(states.begin(), states.end(), skipAtom);
    if (enabled == (existing != states.end())) {
        return;
    }
    if (enabled) {
        states.push_back(skipAtom);
    } else {
        states.erase(std::remove(states.begin(), states.end(), skipAtom), states.end());
    }
    if (states.empty()) {
        XDeleteProperty(display, window, stateAtom);
    } else {
        XChangeProperty(display, window, stateAtom, XA_ATOM, 32, PropModeReplace,
            reinterpret_cast<const unsigned char *>(states.data()),
            static_cast<int>(states.size()));
    }
    XFlush(display);
}

bool hasSlidingPopups(Display *display, Atom slideAtom)
{
    Atom type = None;
    int format = 0;
    unsigned long items = 0;
    unsigned long remaining = 0;
    unsigned char *data = nullptr;
    const int result = XGetWindowProperty(display, DefaultRootWindow(display),
        slideAtom, 0, 0, False, AnyPropertyType, &type, &format,
        &items, &remaining, &data);
    if (data) {
        XFree(data);
    }
    return result == Success && type != None;
}

bool configureWindow(Display *display, Window window, bool enabled, int durationMs)
{
    const Atom slideAtom = XInternAtom(display, "_KDE_SLIDE", False);
    const Atom skipAtom = XInternAtom(display, "_KDE_NET_WM_SKIP_CLOSE_ANIMATION", False);

    if (!enabled) {
        XDeleteProperty(display, window, slideAtom);
        XDeleteProperty(display, window, skipAtom);
        XFlush(display);
        return false;
    }

    if (durationMs > 0 && hasSlidingPopups(display, slideAtom)) {
        // KWin's X11 slide protocol: automatic edge offset, north edge,
        // separate in/out durations, and a slide length larger than any window.
        // KWin clamps the length to the window height. This avoids its default
        // short slide with opacity interpolation on tall windows.
        const unsigned long duration = static_cast<unsigned long>(durationMs);
        const unsigned long values[] = {0xffffffffUL, 1UL, duration, duration, 0x7fffffffUL};
        XDeleteProperty(display, window, skipAtom);
        XChangeProperty(display, window, slideAtom, slideAtom, 32, PropModeReplace,
            reinterpret_cast<const unsigned char *>(values), 5);
        XFlush(display);
        return true;
    }

    // No KWin slide effect is available, or animation was disabled. The
    // application handles movement. Do not let KWin add a close/scale effect.
    XDeleteProperty(display, window, slideAtom);
    const unsigned long skipClose = 1;
    XChangeProperty(display, window, skipAtom, XA_CARDINAL, 32, PropModeReplace,
        reinterpret_cast<const unsigned char *>(&skipClose), 1);
    XFlush(display);
    return false;
}

} // namespace
#endif

bool configureQuakeX11Animation(QWidget *window, bool enabled, int durationMs)
{
#ifdef QAKETERM_QUAKE_X11_NATIVE
    if (!window || !qGuiApp) {
        return false;
    }
    auto *x11 = qGuiApp->nativeInterface<QNativeInterface::QX11Application>();
    if (!x11 || !x11->display()) {
        return false;
    }
    const Window id = static_cast<Window>(window->winId());
    return id != 0 && configureWindow(x11->display(), id, enabled, durationMs);
#else
    static_cast<void>(window);
    static_cast<void>(enabled);
    static_cast<void>(durationMs);
    return false;
#endif
}

void configureQuakeX11Taskbar(QWidget *window, bool enabled)
{
#ifdef QAKETERM_QUAKE_X11_NATIVE
    if (!window || !qGuiApp) {
        return;
    }
    auto *x11 = qGuiApp->nativeInterface<QNativeInterface::QX11Application>();
    if (!x11 || !x11->display()) {
        return;
    }
    const Window id = static_cast<Window>(window->winId());
    if (id != 0) {
        setSkipTaskbar(x11->display(), id, enabled);
    }
#else
    static_cast<void>(window);
    static_cast<void>(enabled);
#endif
}

void requestQuakeX11Activation(QWidget *window, quint32 timestamp)
{
#ifdef QAKETERM_QUAKE_X11_NATIVE
    if (!window || !timestamp || !qGuiApp) return;
    auto *x11 = qGuiApp->nativeInterface<QNativeInterface::QX11Application>();
    if (!x11 || !x11->display()) return;
    Display *display = x11->display();
    const Window id = static_cast<Window>(window->winId());
    XWindowAttributes attributes{};
    if (!id || !XGetWindowAttributes(display, id, &attributes)) return;
    XEvent event{};
    event.xclient.type = ClientMessage;
    event.xclient.display = display;
    event.xclient.window = id;
    event.xclient.message_type = XInternAtom(display, "_NET_ACTIVE_WINDOW", False);
    event.xclient.format = 32;
    event.xclient.data.l[0] = 1; // Normal application, acting on user input.
    event.xclient.data.l[1] = static_cast<long>(timestamp);
    XSendEvent(display, attributes.root, False,
               SubstructureRedirectMask | SubstructureNotifyMask, &event);
    XFlush(display);
#else
    Q_UNUSED(window)
    Q_UNUSED(timestamp)
#endif
}
