#include "QuakeX11Animation.h"

#include <QGuiApplication>
#include <QWidget>

#ifdef QAKETERM_HAVE_X11
#if QT_CONFIG(xcb)
#define QAKETERM_QUAKE_X11_NATIVE 1
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#endif
#endif

#ifdef QAKETERM_QUAKE_X11_NATIVE
namespace {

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
