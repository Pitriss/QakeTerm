#pragma once
#include <QKeyEvent>
#include <QPoint>
#include <QRect>
#include <QSize>
#include <rfb/keysym.h>
#include <algorithm>
#include <cstdint>

namespace VncInput {
inline QRect imageRect(QSize widget, QSize image, bool fit)
{
    if (image.isEmpty() || widget.isEmpty())
        return {};
    QSize target = fit ? image.scaled(widget, Qt::KeepAspectRatio) : image;
    return QRect(QPoint((widget.width() - target.width()) / 2,
                         (widget.height() - target.height()) / 2), target);
}
inline QPoint remotePoint(const QPointF &point, const QRect &target, QSize image)
{
    if (image.isEmpty() || target.isEmpty())
        return {};
    return {std::clamp(int((point.x() - target.x()) * image.width() / target.width()), 0, image.width()-1),
            std::clamp(int((point.y() - target.y()) * image.height() / target.height()), 0, image.height()-1)};
}
inline int mouseMask(Qt::MouseButtons buttons)
{
    return ((buttons & Qt::LeftButton) ? 1 : 0) |
           ((buttons & Qt::MiddleButton) ? 2 : 0) |
           ((buttons & Qt::RightButton) ? 4 : 0);
}
inline uint32_t keysym(const QKeyEvent &event)
{
    const int key = event.key();
    if (key >= Qt::Key_F1 && key <= Qt::Key_F35)
        return XK_F1 + key - Qt::Key_F1;
    switch (key) {
    case Qt::Key_Escape: return XK_Escape;
    case Qt::Key_Tab: return XK_Tab;
    case Qt::Key_Backtab: return XK_ISO_Left_Tab;
    case Qt::Key_Backspace: return XK_BackSpace;
    case Qt::Key_Return: return XK_Return;
    case Qt::Key_Enter: return XK_KP_Enter;
    case Qt::Key_Insert: return XK_Insert;
    case Qt::Key_Delete: return XK_Delete;
    case Qt::Key_Home: return XK_Home;
    case Qt::Key_End: return XK_End;
    case Qt::Key_Left: return XK_Left;
    case Qt::Key_Right: return XK_Right;
    case Qt::Key_Up: return XK_Up;
    case Qt::Key_Down: return XK_Down;
    case Qt::Key_PageUp: return XK_Page_Up;
    case Qt::Key_PageDown: return XK_Page_Down;
    case Qt::Key_Shift: return XK_Shift_L;
    case Qt::Key_Control: return XK_Control_L;
    case Qt::Key_Alt: return XK_Alt_L;
    case Qt::Key_AltGr: return XK_ISO_Level3_Shift;
    case Qt::Key_Meta: case Qt::Key_Super_L: return XK_Super_L;
    case Qt::Key_Super_R: return XK_Super_R;
    case Qt::Key_CapsLock: return XK_Caps_Lock;
    case Qt::Key_NumLock: return XK_Num_Lock;
    case Qt::Key_ScrollLock: return XK_Scroll_Lock;
    case Qt::Key_Print: return XK_Print;
    case Qt::Key_Pause: return XK_Pause;
    case Qt::Key_Menu: return XK_Menu;
    case Qt::Key_Dead_Grave: return XK_dead_grave;
    case Qt::Key_Dead_Acute: return XK_dead_acute;
    case Qt::Key_Dead_Circumflex: return XK_dead_circumflex;
    case Qt::Key_Dead_Tilde: return XK_dead_tilde;
    case Qt::Key_Dead_Diaeresis: return XK_dead_diaeresis;
    case Qt::Key_Dead_Caron: return XK_dead_caron;
    default: break;
    }
    const auto text = event.text().toUcs4();
    uint32_t cp = text.size() == 1 ? text.front() : 0;
    if (cp < 32 || cp == 127) {
        // Ctrl+A etc. have control-character text; send the actual key.
        if (key >= Qt::Key_A && key <= Qt::Key_Z)
            cp = (event.modifiers() & Qt::ShiftModifier) ? key : key + 32;
        else if (key >= 32 && key <= 126)
            cp = key;
        else
            return 0;
    }
    return cp <= 0xff ? cp : (0x01000000u | cp);
}
} // namespace VncInput
