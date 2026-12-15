#include "X11WorkArea.h"

#include <iostream>

using namespace qaketerm::x11;

int main()
{
    int failures = 0;
    const auto check = [&failures](bool ok, const char *message) {
        if (!ok) {
            std::cerr << "FAIL: " << message << '\n';
            ++failures;
        }
    };
    const Rect landscape{0, 840, 1920, 1080};
    const Rect portrait{1920, 0, 1080, 1920};
    const Strut bottomLeft{0, 0, 0, 68, 0, 0, 0, 0, 0, 0, 0, 1919};
    check(workAreaForMonitor(landscape, 3000, 1920, {bottomLeft}) == Rect{0, 840, 1920, 1012},
          "100% on landscape leaves 68px Plasma panel free");
    check(workAreaForMonitor(portrait, 3000, 1920, {bottomLeft}) == portrait,
          "adjacent portrait display keeps its full height");
    const Strut topRight{0, 0, 32, 0, 0, 0, 0, 0, 1920, 2999, 0, 0};
    check(workAreaForMonitor(portrait, 3000, 1920, {bottomLeft, topRight}) == Rect{1920, 32, 1080, 1888},
          "top panel shifts only the affected monitor's origin");
    check(workAreaForMonitor(landscape, 3000, 1920, {bottomLeft, topRight}) == Rect{0, 840, 1920, 1012},
          "multiple panels are handled independently");
    const auto legacy = fullEdgeStrut({0, 0, 0, 40}, 3000, 1920);
    check(workAreaForMonitor(portrait, 3000, 1920, {legacy}) == Rect{1920, 0, 1080, 1880},
          "legacy whole-edge reservation");
    const Strut left{50, 0, 0, 0, 840, 1919, 0, 0, 0, 0, 0, 0};
    check(workAreaForMonitor(landscape, 3000, 1920, {left, bottomLeft}) == Rect{50, 840, 1870, 1012},
          "horizontal and vertical reservations combine");
    check(workAreaForMonitor(landscape, 3000, 1920, {}) == landscape,
          "no reserved area");
    const Strut invalid{0, 0, 0, 68, 0, 0, 0, 0, 0, 0, 1919, 0};
    check(workAreaForMonitor(landscape, 3000, 1920, {invalid}) == landscape,
          "malformed edge range ignored");
    const Strut oversized{0, 0, 0, 0xffffffffU, 0, 0, 0, 0, 0, 0, 0, 1919};
    check(!workAreaForMonitor(landscape, 3000, 1920, {oversized}), "invalid full reservation rejected");
    check(!workAreaForMonitor({0, 0, 3001, 1920}, 3000, 1920, {}), "invalid screen geometry rejected");
    if (!failures) {
        std::cout << "X11 work area regression checks passed\n";
    }
    return failures ? 1 : 0;
}
