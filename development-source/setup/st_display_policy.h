#pragma once

namespace stDisplay {
struct Rect { int x, y, w, h; };
inline bool fits(int width, int height, Rect desktop) {
    return width >= 320 && height >= 200 && width <= desktop.w && height <= desktop.h;
}
inline bool same(Rect a, Rect b) {
    return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h;
}
struct Watch {
    Rect current{}, pending{};
    unsigned since = 0;
    bool queued = false;
    bool changed(Rect next, unsigned now) {
        if (queued || same(next, current) || next.w < 320 || next.h < 200) {
            pending = {};
            return false;
        }
        if (!same(next, pending)) {
            pending = next;
            since = now;
            return false;
        }
        if (now - since < 500) return false;
        current = next;
        pending = {};
        return true;
    }
};
}
