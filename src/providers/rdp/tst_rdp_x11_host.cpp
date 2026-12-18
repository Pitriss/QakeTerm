#include "RdpX11Host.h"

#include <cstdio>
#include <memory>

namespace {
int failures = 0;
void check(bool result, const char *description)
{
    if (!result) {
        std::fprintf(stderr, "FAIL: %s\n", description);
        ++failures;
    }
}
void sync(xcb_connection_t *connection)
{
    std::free(xcb_get_input_focus_reply(connection, xcb_get_input_focus(connection), nullptr));
}
xcb_window_t create(xcb_connection_t *connection, xcb_window_t parent, int width, int height)
{
    const auto id = xcb_generate_id(connection);
    xcb_create_window(connection, XCB_COPY_FROM_PARENT, id, parent, 0, 0,
        width, height, 0, XCB_WINDOW_CLASS_INPUT_OUTPUT, XCB_COPY_FROM_PARENT, 0, nullptr);
    xcb_map_window(connection, id);
    return id;
}
void setPid(xcb_connection_t *connection, xcb_window_t window, xcb_atom_t atom, std::uint32_t pid)
{
    xcb_change_property(connection, XCB_PROP_MODE_REPLACE, window, atom, XCB_ATOM_CARDINAL, 32, 1, &pid);
}
}

int main()
{
    // The test is registered with CTest only through xvfb-run, never against
    // the user's real desktop. Synthetic windows simulate the FreeRDP child.
    std::unique_ptr<xcb_connection_t, decltype(&xcb_disconnect)> client(xcb_connect(nullptr, nullptr), &xcb_disconnect);
    if (!client || xcb_connection_has_error(client.get()))
        return 1;
    auto *c = client.get();
    const auto *screen = xcb_setup_roots_iterator(xcb_get_setup(c)).data;
    if (!screen)
        return 1;
    constexpr char atomName[] = "_NET_WM_PID";
    std::unique_ptr<xcb_intern_atom_reply_t, decltype(&std::free)> atom(
        xcb_intern_atom_reply(c, xcb_intern_atom(c, 0, sizeof(atomName) - 1, atomName), nullptr), &std::free);
    if (!atom)
        return 1;
    RdpX11Host host;
    check(host.valid(), "XCB connection");
    const auto parent = create(c, screen->root, 640, 480);
    const auto child = create(c, parent, 100, 100);
    constexpr std::uint32_t pid = 123456;
    setPid(c, child, atom->atom, pid);
    const auto foreign = create(c, parent, 80, 80);
    setPid(c, foreign, atom->atom, pid + 1);
    const auto elsewhere = create(c, screen->root, 80, 80);
    setPid(c, elsewhere, atom->atom, pid);
    sync(c);
    check(host.ownedChild(parent, pid) == child, "only the expected PID under the private host");
    check(host.ownedChild(parent, pid + 2) == XCB_WINDOW_NONE, "unrelated PID rejected");
    check(host.fit(parent, child), "resize owned child");
    auto geometry = host.geometry(child);
    check(geometry.width == 640 && geometry.height == 480 && geometry.x == 0 && geometry.y == 0, "child fits native pixels");
    check(host.geometry(foreign).width == 80, "foreign child unchanged");
    const std::uint32_t values[] = {800, 600};
    xcb_configure_window(c, parent, XCB_CONFIG_WINDOW_WIDTH | XCB_CONFIG_WINDOW_HEIGHT, values);
    sync(c);
    check(host.fit(parent, child), "resize after host geometry changes");
    geometry = host.geometry(child);
    check(geometry.width == 800 && geometry.height == 600, "new geometry applied");
    check(host.focus(child), "focus embedded child");
    std::unique_ptr<xcb_get_input_focus_reply_t, decltype(&std::free)> focus(
        xcb_get_input_focus_reply(c, xcb_get_input_focus(c), nullptr), &std::free);
    check(focus && focus->focus == child, "X11 input focus belongs to child");
    host.watch(child);
    // Select EnterNotify on the helper connection and verify real events.
    xcb_warp_pointer(c, XCB_WINDOW_NONE, screen->root, 0, 0, 0, 0, 900, 700);
    sync(c);
    host.geometry(child);
    host.entered(child);
    xcb_warp_pointer(c, XCB_WINDOW_NONE, child, 0, 0, 0, 0, 200, 200);
    sync(c);
    host.geometry(child);
    check(host.entered(child), "mouse entry reaches the helper connection");
    xcb_unmap_window(c, parent);
    sync(c);
    check(!host.focus(child), "hidden host cannot receive X11 focus");
    xcb_map_window(c, parent);
    sync(c);
    check(host.ownedChild(parent, pid) == child, "child remains under host after hide/show");
    const auto ambiguous = create(c, parent, 20, 20);
    setPid(c, ambiguous, atom->atom, pid);
    sync(c);
    check(host.ownedChild(parent, pid) == XCB_WINDOW_NONE, "ambiguous match rejected");
    xcb_unmap_window(c, ambiguous);
    sync(c);
    check(host.ownedChild(parent, pid) == child, "unmapped candidate ignored");
    host.watch(XCB_WINDOW_NONE);
    xcb_destroy_window(c, child);
    sync(c);
    check(host.ownedChild(parent, pid) == XCB_WINDOW_NONE, "destroyed child forgotten");
    check(!host.focus(child), "destroyed child cannot receive focus");
    return failures ? 1 : 0;
}
