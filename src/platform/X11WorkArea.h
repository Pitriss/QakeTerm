#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <vector>

namespace qaketerm::x11 {

// Native X11 coordinates; right and bottom are exclusive.
struct Rect
{
    int x;
    int y;
    int width;
    int height;

    bool operator==(const Rect &) const = default;
};

// EWMH _NET_WM_STRUT_PARTIAL, including the inclusive edge ranges.
using Strut = std::array<std::uint32_t, 12>;

inline Strut fullEdgeStrut(const std::array<std::uint32_t, 4> &edges,
                           int rootWidth, int rootHeight)
{
    const auto endX = static_cast<std::uint32_t>(std::max(0, rootWidth - 1));
    const auto endY = static_cast<std::uint32_t>(std::max(0, rootHeight - 1));
    return {edges[0], edges[1], edges[2], edges[3],
            0, endY, 0, endY, 0, endX, 0, endX};
}

inline std::optional<Rect> workAreaForMonitor(const Rect &monitor,
                                               int rootWidth, int rootHeight,
                                               const std::vector<Strut> &struts)
{
    using I = std::int64_t;
    if (monitor.width <= 0 || monitor.height <= 0 || rootWidth <= 0 || rootHeight <= 0) {
        return std::nullopt;
    }
    const I x0 = monitor.x;
    const I y0 = monitor.y;
    const I x1 = x0 + monitor.width;
    const I y1 = y0 + monitor.height;
    if (x0 < 0 || y0 < 0 || x1 > rootWidth || y1 > rootHeight) {
        return std::nullopt;
    }
    I left = x0, top = y0, right = x1, bottom = y1;
    const auto overlaps = [](I begin, I end, std::uint32_t start, std::uint32_t last) {
        return start <= last && begin < I(last) + 1 && end > I(start);
    };
    for (const Strut &s : struts) {
        if (s[0] && overlaps(y0, y1, s[4], s[5])) {
            left = std::max(left, std::min<I>(s[0], rootWidth));
        }
        if (s[1] && overlaps(y0, y1, s[6], s[7])) {
            right = std::min(right, rootWidth - std::min<I>(s[1], rootWidth));
        }
        if (s[2] && overlaps(x0, x1, s[8], s[9])) {
            top = std::max(top, std::min<I>(s[2], rootHeight));
        }
        if (s[3] && overlaps(x0, x1, s[10], s[11])) {
            bottom = std::min(bottom, rootHeight - std::min<I>(s[3], rootHeight));
        }
    }
    if (right <= left || bottom <= top) {
        return std::nullopt;
    }
    return Rect{int(left), int(top), int(right - left), int(bottom - top)};
}

// Returns nullopt if X11 does not expose a usable set of strut properties.
std::optional<Rect> queryWorkArea(const Rect &monitor);

} // namespace qaketerm::x11
