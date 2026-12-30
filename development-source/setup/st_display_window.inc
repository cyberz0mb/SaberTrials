// Preserve the display across SDL teardown without retaining a stale SDL index.
#include "st_display_policy.h"
namespace stDisplay {
static Watch monitor;
static Rect last;
static unsigned lastPoll;
static bool desktopMode, exclusive;

static int displayIndex() {
    if (screen) {
        const int index = SDL_GetWindowDisplayIndex(screen);
        if (index >= 0) return index;
    }
    if (last.w) {
        const int cx = last.x + last.w/2, cy = last.y + last.h/2;
        for (int i = 0; i < SDL_GetNumVideoDisplays(); ++i) {
            SDL_Rect r;
            if (!SDL_GetDisplayBounds(i, &r) && cx >= r.x && cx < r.x+r.w && cy >= r.y && cy < r.y+r.h)
                return i;
        }
    }
    return 0;
}

static Rect bounds(int index, bool usable) {
    SDL_Rect r{};
    if (usable && !SDL_GetDisplayUsableBounds(index, &r)) return {r.x,r.y,r.w,r.h};
    SDL_GetDisplayBounds(index, &r);
    SDL_DisplayMode mode{};
    if (!SDL_GetDesktopDisplayMode(index, &mode) && mode.w > 0 && mode.h > 0) {
        r.w = mode.w;
        r.h = mode.h;
    }
    if (r.w <= 0 || r.h <= 0) return {0,0,640,480};
    return {r.x,r.y,r.w,r.h};
}

static Rect liveBounds() {
#ifdef _WIN32
    // The bundled SDL can retain pre-unplug desktop modes until video reinit.
    SDL_SysWMinfo info{};
    SDL_VERSION(&info.version);
    if (screen && SDL_GetWindowWMInfo(screen, &info) && info.subsystem == SDL_SYSWM_WINDOWS) {
        MONITORINFO m{};
        m.cbSize = sizeof(m);
        if (GetMonitorInfoW(MonitorFromWindow(info.info.win.window, MONITOR_DEFAULTTONEAREST), &m)) {
            const RECT &r = m.rcMonitor;
            return {int(r.left),int(r.top),int(r.right-r.left),int(r.bottom-r.top)};
        }
    }
#endif
    return bounds(displayIndex(), false);
}

static void publish(Rect r) {
    Cvar_Get("st_desktopWidth", "0", CVAR_ROM);
    Cvar_Get("st_desktopHeight", "0", CVAR_ROM);
    Cvar_Set("st_desktopWidth", va("%d", r.w));
    Cvar_Set("st_desktopHeight", va("%d", r.h));
}

static void begin(Rect r, bool desktop, bool fullscreen) {
    last = r;
    monitor = Watch{};
    monitor.current = r;
    desktopMode = desktop;
    exclusive = fullscreen && !desktop;
    lastPoll = SDL_GetTicks();
    publish(r);
}
}

void ST_CheckWindowDisplay() {
    using namespace stDisplay;
    if (!screen || monitor.queued || (SDL_GetWindowFlags(screen) & SDL_WINDOW_MINIMIZED)) return;
    const unsigned now = SDL_GetTicks();
    if (now - lastPoll < 250) return;
    lastPoll = now;
    const Rect r = liveBounds();
    // An exclusive video mode changes the OS-reported size itself.
    if (exclusive && r.x == last.x && r.y == last.y && SDL_GetNumVideoDisplays() > 0) {
        int w, h;
        SDL_GetWindowSize(screen, &w, &h);
        if (r.w == w && r.h == h) return;
    }
    if (!monitor.changed(r, now)) return;
    last = r;
    publish(r);
    int w, h, x, y;
    SDL_GetWindowSize(screen, &w, &h);
    SDL_GetWindowPosition(screen, &x, &y);
    if (desktopMode || exclusive || !fits(w,h,r)) {
        monitor.queued = true;
        Com_Printf("Display changed to %d x %d. Refreshing video.\n",r.w,r.h);
        Cbuf_AddText("vid_restart\n");
    } else if (x < r.x || y < r.y || x+w > r.x+r.w || y+h > r.y+r.h) {
        SDL_SetWindowPosition(screen, r.x+(r.w-w)/2, r.y+(r.h-h)/2);
    }
}
