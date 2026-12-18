#pragma once

#include <xcb/xcb.h>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <memory>

// Uses a dedicated XCB connection. No event masks on Qt's own connection
// are changed, and no global window enumeration or reparenting is performed.
class RdpX11Host final
{
    template <typename T> using Reply = std::unique_ptr<T, decltype(&std::free)>;
    template <typename T> static Reply<T> take(T *reply) { return Reply<T>(reply, &std::free); }

public:
    struct Geometry { int x = 0, y = 0, width = 0, height = 0; };

    RdpX11Host()
    {
        connection_ = xcb_connect(nullptr, nullptr);
        if (!connection_ || xcb_connection_has_error(connection_))
            return;
        constexpr char name[] = "_NET_WM_PID";
        const auto atom = take(xcb_intern_atom_reply(connection_,
            xcb_intern_atom(connection_, 0, sizeof(name) - 1, name), nullptr));
        if (atom)
            pidAtom_ = atom->atom;
    }
    ~RdpX11Host() { if (connection_) xcb_disconnect(connection_); }
    RdpX11Host(const RdpX11Host &) = delete;
    RdpX11Host &operator=(const RdpX11Host &) = delete;

    bool valid() const
    {
        return connection_ && !xcb_connection_has_error(connection_) && pidAtom_ != XCB_ATOM_NONE;
    }

    Geometry geometry(xcb_window_t window) const
    {
        if (!valid() || !window)
            return {};
        const auto reply = take(xcb_get_geometry_reply(connection_, xcb_get_geometry(connection_, window), nullptr));
        if (!reply)
            return {};
        return {reply->x, reply->y, reply->width, reply->height};
    }

    xcb_window_t ownedChild(xcb_window_t parent, std::uint32_t pid) const
    {
        if (!valid() || !parent || !pid)
            return XCB_WINDOW_NONE;
        const auto tree = take(xcb_query_tree_reply(connection_, xcb_query_tree(connection_, parent), nullptr));
        if (!tree)
            return XCB_WINDOW_NONE;
        const auto *children = xcb_query_tree_children(tree.get());
        xcb_window_t candidate = XCB_WINDOW_NONE;
        for (int i = 0; i < xcb_query_tree_children_length(tree.get()); ++i) {
            const auto attributes = take(xcb_get_window_attributes_reply(connection_,
                xcb_get_window_attributes(connection_, children[i]), nullptr));
            if (!attributes || attributes->_class != XCB_WINDOW_CLASS_INPUT_OUTPUT
                || attributes->map_state == XCB_MAP_STATE_UNMAPPED)
                continue;
            const auto property = take(xcb_get_property_reply(connection_,
                xcb_get_property(connection_, 0, children[i], pidAtom_, XCB_ATOM_CARDINAL, 0, 1), nullptr));
            if (!property || property->type != XCB_ATOM_CARDINAL || property->format != 32
                || property->value_len != 1 || property->bytes_after != 0)
                continue;
            std::uint32_t actual = 0;
            std::memcpy(&actual, xcb_get_property_value(property.get()), sizeof(actual));
            if (actual != pid)
                continue;
            if (candidate)
                return XCB_WINDOW_NONE; // Never guess between two windows.
            candidate = children[i];
        }
        return candidate;
    }

    bool fit(xcb_window_t parent, xcb_window_t child) const
    {
        const auto area = geometry(parent);
        const auto current = geometry(child);
        if (!area.width || !area.height || !current.width || !current.height)
            return false;
        if (!current.x && !current.y && area.width == current.width && area.height == current.height)
            return true;
        const std::uint32_t values[] = {0, 0, std::uint32_t(area.width), std::uint32_t(area.height)};
        return checked(xcb_configure_window_checked(connection_, child,
            XCB_CONFIG_WINDOW_X | XCB_CONFIG_WINDOW_Y | XCB_CONFIG_WINDOW_WIDTH | XCB_CONFIG_WINDOW_HEIGHT, values));
    }

    bool focus(xcb_window_t child) const
    {
        if (!valid() || !child)
            return false;
        const auto attributes = take(xcb_get_window_attributes_reply(connection_,
            xcb_get_window_attributes(connection_, child), nullptr));
        return attributes && attributes->map_state == XCB_MAP_STATE_VIEWABLE
            && checked(xcb_set_input_focus_checked(connection_, XCB_INPUT_FOCUS_PARENT, child, XCB_CURRENT_TIME));
    }

    void watch(xcb_window_t child)
    {
        if (watched_ == child || !valid())
            return;
        if (watched_) {
            const std::uint32_t mask = XCB_EVENT_MASK_NO_EVENT;
            checked(xcb_change_window_attributes_checked(connection_, watched_, XCB_CW_EVENT_MASK, &mask));
        }
        watched_ = XCB_WINDOW_NONE;
        if (child) {
            const std::uint32_t mask = XCB_EVENT_MASK_ENTER_WINDOW;
            if (checked(xcb_change_window_attributes_checked(connection_, child, XCB_CW_EVENT_MASK, &mask)))
                watched_ = child;
        }
    }

    bool entered(xcb_window_t child)
    {
        if (!valid())
            return false;
        bool enter = false;
        while (auto event = take(xcb_poll_for_event(connection_))) {
            if ((event->response_type & 0x7f) == XCB_ENTER_NOTIFY) {
                const auto *e = reinterpret_cast<const xcb_enter_notify_event_t *>(event.get());
                enter = enter || (child && e->event == child && e->mode == XCB_NOTIFY_MODE_NORMAL
                    && e->detail != XCB_NOTIFY_DETAIL_INFERIOR);
            }
        }
        return enter;
    }

private:
    bool checked(xcb_void_cookie_t cookie) const
    {
        return !take(xcb_request_check(connection_, cookie));
    }
    xcb_connection_t *connection_ = nullptr;
    xcb_atom_t pidAtom_ = XCB_ATOM_NONE;
    xcb_window_t watched_ = XCB_WINDOW_NONE;
};
