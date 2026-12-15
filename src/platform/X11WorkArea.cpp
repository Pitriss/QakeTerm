#include "X11WorkArea.h"

#include <cstdlib>
#include <cstring>
#include <memory>
#include <xcb/xcb.h>

namespace qaketerm::x11 {
namespace {

template <typename T>
using Reply = std::unique_ptr<T, decltype(&std::free)>;

xcb_atom_t atom(xcb_connection_t *connection, const char *name)
{
    Reply<xcb_intern_atom_reply_t> reply(xcb_intern_atom_reply(connection,
        xcb_intern_atom(connection, 1, std::strlen(name), name), nullptr), &std::free);
    return reply ? reply->atom : static_cast<xcb_atom_t>(XCB_ATOM_NONE);
}

std::optional<std::vector<std::uint32_t>> property(xcb_connection_t *connection,
                                                  xcb_window_t window,
                                                  xcb_atom_t name,
                                                  xcb_atom_t type,
                                                  std::uint32_t maxWords)
{
    if (name == XCB_ATOM_NONE) {
        return std::nullopt;
    }
    Reply<xcb_get_property_reply_t> reply(xcb_get_property_reply(connection,
        xcb_get_property(connection, 0, window, name, type, 0, maxWords), nullptr), &std::free);
    if (!reply || reply->type != type || reply->format != 32 || reply->bytes_after != 0) {
        return std::nullopt;
    }
    const auto *values = static_cast<const std::uint32_t *>(xcb_get_property_value(reply.get()));
    return std::vector<std::uint32_t>(values, values + reply->value_len);
}

} // namespace

std::optional<Rect> queryWorkArea(const Rect &monitor)
{
    // Use a dedicated XCB connection. A window disappearing while querying its
    // strut produces a failed reply, not an Xlib error handler or a Qt event.
    int screenIndex = 0;
    std::unique_ptr<xcb_connection_t, decltype(&xcb_disconnect)> connection(
        xcb_connect(nullptr, &screenIndex), &xcb_disconnect);
    if (!connection || xcb_connection_has_error(connection.get())) {
        return std::nullopt;
    }
    auto *c = connection.get();
    auto roots = xcb_setup_roots_iterator(xcb_get_setup(c));
    for (int i = 0; i < screenIndex && roots.rem; ++i) {
        xcb_screen_next(&roots);
    }
    if (!roots.rem) {
        return std::nullopt;
    }
    const xcb_window_t root = roots.data->root;
    Reply<xcb_get_geometry_reply_t> geometry(xcb_get_geometry_reply(c,
        xcb_get_geometry(c, root), nullptr), &std::free);
    if (!geometry) {
        return std::nullopt;
    }
    const int rootWidth = geometry->width;
    const int rootHeight = geometry->height;
    const auto clients = property(c, root, atom(c, "_NET_CLIENT_LIST"), XCB_ATOM_WINDOW, 65536);
    if (!clients) {
        return std::nullopt;
    }
    const auto currentDesktop = property(c, root, atom(c, "_NET_CURRENT_DESKTOP"), XCB_ATOM_CARDINAL, 1);
    const auto partialAtom = atom(c, "_NET_WM_STRUT_PARTIAL");
    const auto legacyAtom = atom(c, "_NET_WM_STRUT");
    const auto desktopAtom = atom(c, "_NET_WM_DESKTOP");
    std::vector<Strut> struts;
    for (xcb_window_t window : *clients) {
        const auto partial = property(c, window, partialAtom, XCB_ATOM_CARDINAL, 12);
        Strut strut{};
        if (partial && partial->size() == 12) {
            std::copy(partial->begin(), partial->end(), strut.begin());
        } else {
            const auto legacy = property(c, window, legacyAtom, XCB_ATOM_CARDINAL, 4);
            if (!legacy || legacy->size() != 4) {
                continue;
            }
            strut = fullEdgeStrut({(*legacy)[0], (*legacy)[1], (*legacy)[2], (*legacy)[3]},
                                  rootWidth, rootHeight);
        }
        if (std::none_of(strut.begin(), strut.begin() + 4,
                         [](std::uint32_t width) { return width != 0; })) {
            continue;
        }
        const auto desktop = property(c, window, desktopAtom, XCB_ATOM_CARDINAL, 1);
        if (currentDesktop && currentDesktop->size() == 1 && desktop && desktop->size() == 1
            && desktop->front() != 0xffffffffU && desktop->front() != currentDesktop->front()) {
            continue;
        }
        Reply<xcb_get_window_attributes_reply_t> attrs(xcb_get_window_attributes_reply(c,
            xcb_get_window_attributes(c, window), nullptr), &std::free);
        if (!attrs || attrs->map_state != XCB_MAP_STATE_VIEWABLE) {
            continue;
        }
        struts.push_back(strut);
    }
    if (struts.empty()) {
        return std::nullopt;
    }
    return workAreaForMonitor(monitor, rootWidth, rootHeight, struts);
}

} // namespace qaketerm::x11
