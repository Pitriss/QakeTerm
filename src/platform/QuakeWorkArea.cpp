#include "QuakeWorkArea.h"

#include <QGuiApplication>
#include <QScreen>
#include <QtMath>

#ifdef QAKETERM_HAVE_XCB_WORKAREA
#include "X11WorkArea.h"
#endif

QRect quakeWorkArea(const QScreen *screen)
{
    if (!screen) {
        return {};
    }
    const QRect full = screen->geometry();
    const QRect available = screen->availableGeometry().intersected(full);
    const QRect fallback = available.isValid() ? available : full;
#ifdef QAKETERM_HAVE_XCB_WORKAREA
    if (QGuiApplication::platformName() == QStringLiteral("xcb")) {
        // On X11 Qt scales screen sizes but keeps screen origins in native
        // desktop coordinates. Convert only screen-local lengths and offsets.
        const qreal scale = screen->devicePixelRatio();
        if (scale > 0) {
            const qaketerm::x11::Rect native{
                full.x(), full.y(), qRound(full.width() * scale), qRound(full.height() * scale)};
            if (const auto area = qaketerm::x11::queryWorkArea(native)) {
                const int left = qCeil((area->x - native.x) / scale);
                const int top = qCeil((area->y - native.y) / scale);
                const int right = qCeil((native.width - area->width - (area->x - native.x)) / scale);
                const int bottom = qCeil((native.height - area->height - (area->y - native.y)) / scale);
                const QRect logical = full.adjusted(left, top, -right, -bottom);
                if (logical.isValid()) {
                    return logical;
                }
            }
        }
    }
#endif
    return fallback;
}
