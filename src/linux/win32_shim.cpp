// The Win32 surface the shared game sources use, implemented on SDL3: displays, the window, the keyboard, the
// cursor, raw mouse packets and the message hook.
#include "linux/linux_internal.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unistd.h>

#include "app/app.h"
#include "core/input.h"
#include "core/log.h"
#include "linux/plat.h"
#include "linux/win32_shim.h"

namespace linuxplat {

namespace {

State g_state;
uint16_t g_unicode[256];

// XEX_KEYS="at_ms:vk:ms[,...]": keys the game polls as held, for automated runs
struct ScriptedKey {
    uint64_t at = 0;
    uint64_t until = 0;
    uint16_t vk = 0;
};
std::vector<ScriptedKey> g_script;
bool g_script_read = false;

bool ScriptedHeld(uint16_t vk) {
    if (vk == 0) return false;
    if (!g_script_read) {
        g_script_read = true;
        if (const char* text = std::getenv("XEX_KEYS")) {
            const char* p = text;
            while (*p) {
                char* end = nullptr;
                unsigned long at = std::strtoul(p, &end, 0);
                if (end == p || *end != ':') break;
                p = end + 1;
                unsigned long key = std::strtoul(p, &end, 0);
                uint32_t ms = 150;
                if (*end == ':') {
                    p = end + 1;
                    ms = unsigned(std::strtoul(p, &end, 0));
                }
                g_script.push_back({uint64_t(at), uint64_t(at) + ms, uint16_t(key)});
                p = *end == ',' ? end + 1 : end;
            }
        }
    }
    uint64_t now = SDL_GetTicks();
    for (const ScriptedKey& k : g_script)
        if (k.vk == vk && now >= k.at && now < k.until) return true;
    return false;
}
RAWINPUT g_raw;  // the last raw mouse packet handed to the game's WM_INPUT
SDL_Cursor* g_arrow = nullptr;
bool g_arrow_made = false;

// the VK a physical key gives, and back
struct VkScan {
    uint16_t vk;
    SDL_Scancode sc;
};
constexpr VkScan kVkScans[] = {
    {'A', SDL_SCANCODE_A}, {'B', SDL_SCANCODE_B}, {'C', SDL_SCANCODE_C}, {'D', SDL_SCANCODE_D},
    {'E', SDL_SCANCODE_E}, {'F', SDL_SCANCODE_F}, {'G', SDL_SCANCODE_G}, {'H', SDL_SCANCODE_H},
    {'I', SDL_SCANCODE_I}, {'J', SDL_SCANCODE_J}, {'K', SDL_SCANCODE_K}, {'L', SDL_SCANCODE_L},
    {'M', SDL_SCANCODE_M}, {'N', SDL_SCANCODE_N}, {'O', SDL_SCANCODE_O}, {'P', SDL_SCANCODE_P},
    {'Q', SDL_SCANCODE_Q}, {'R', SDL_SCANCODE_R}, {'S', SDL_SCANCODE_S}, {'T', SDL_SCANCODE_T},
    {'U', SDL_SCANCODE_U}, {'V', SDL_SCANCODE_V}, {'W', SDL_SCANCODE_W}, {'X', SDL_SCANCODE_X},
    {'Y', SDL_SCANCODE_Y}, {'Z', SDL_SCANCODE_Z},
    {'0', SDL_SCANCODE_0}, {'1', SDL_SCANCODE_1}, {'2', SDL_SCANCODE_2}, {'3', SDL_SCANCODE_3},
    {'4', SDL_SCANCODE_4}, {'5', SDL_SCANCODE_5}, {'6', SDL_SCANCODE_6}, {'7', SDL_SCANCODE_7},
    {'8', SDL_SCANCODE_8}, {'9', SDL_SCANCODE_9},
    {VK_F1, SDL_SCANCODE_F1}, {VK_F2, SDL_SCANCODE_F2}, {VK_F3, SDL_SCANCODE_F3}, {VK_F4, SDL_SCANCODE_F4},
    {VK_F5, SDL_SCANCODE_F5}, {VK_F6, SDL_SCANCODE_F6}, {VK_F7, SDL_SCANCODE_F7}, {VK_F8, SDL_SCANCODE_F8},
    {VK_F9, SDL_SCANCODE_F9}, {VK_F10, SDL_SCANCODE_F10}, {VK_F11, SDL_SCANCODE_F11}, {VK_F12, SDL_SCANCODE_F12},
    {VK_LEFT, SDL_SCANCODE_LEFT}, {VK_RIGHT, SDL_SCANCODE_RIGHT}, {VK_UP, SDL_SCANCODE_UP},
    {VK_DOWN, SDL_SCANCODE_DOWN}, {VK_SPACE, SDL_SCANCODE_SPACE}, {VK_RETURN, SDL_SCANCODE_RETURN},
    {VK_ESCAPE, SDL_SCANCODE_ESCAPE}, {VK_TAB, SDL_SCANCODE_TAB}, {VK_BACK, SDL_SCANCODE_BACKSPACE},
    {VK_CAPITAL, SDL_SCANCODE_CAPSLOCK}, {VK_SHIFT, SDL_SCANCODE_LSHIFT}, {VK_LSHIFT, SDL_SCANCODE_LSHIFT},
    {VK_RSHIFT, SDL_SCANCODE_RSHIFT}, {VK_CONTROL, SDL_SCANCODE_LCTRL}, {VK_LCONTROL, SDL_SCANCODE_LCTRL},
    {VK_RCONTROL, SDL_SCANCODE_RCTRL}, {VK_MENU, SDL_SCANCODE_LALT}, {VK_LMENU, SDL_SCANCODE_LALT},
    {VK_RMENU, SDL_SCANCODE_RALT}, {VK_INSERT, SDL_SCANCODE_INSERT}, {VK_DELETE, SDL_SCANCODE_DELETE},
    {VK_HOME, SDL_SCANCODE_HOME}, {VK_END, SDL_SCANCODE_END}, {VK_PRIOR, SDL_SCANCODE_PAGEUP},
    {VK_NEXT, SDL_SCANCODE_PAGEDOWN}, {VK_SNAPSHOT, SDL_SCANCODE_PRINTSCREEN},
    {VK_OEM_1, SDL_SCANCODE_SEMICOLON}, {VK_OEM_PLUS, SDL_SCANCODE_EQUALS}, {VK_OEM_COMMA, SDL_SCANCODE_COMMA},
    {VK_OEM_MINUS, SDL_SCANCODE_MINUS}, {VK_OEM_PERIOD, SDL_SCANCODE_PERIOD}, {VK_OEM_2, SDL_SCANCODE_SLASH},
    {VK_OEM_3, SDL_SCANCODE_GRAVE}, {VK_OEM_4, SDL_SCANCODE_LEFTBRACKET}, {VK_OEM_5, SDL_SCANCODE_BACKSLASH},
    {VK_OEM_6, SDL_SCANCODE_RIGHTBRACKET}, {VK_OEM_7, SDL_SCANCODE_APOSTROPHE},
    {VK_NUMPAD0, SDL_SCANCODE_KP_0}, {VK_NUMPAD1, SDL_SCANCODE_KP_1}, {VK_NUMPAD2, SDL_SCANCODE_KP_2},
    {VK_NUMPAD3, SDL_SCANCODE_KP_3}, {VK_NUMPAD4, SDL_SCANCODE_KP_4}, {VK_NUMPAD5, SDL_SCANCODE_KP_5},
    {VK_NUMPAD6, SDL_SCANCODE_KP_6}, {VK_NUMPAD7, SDL_SCANCODE_KP_7}, {VK_NUMPAD8, SDL_SCANCODE_KP_8},
    {VK_NUMPAD9, SDL_SCANCODE_KP_9}, {VK_MULTIPLY, SDL_SCANCODE_KP_MULTIPLY}, {VK_ADD, SDL_SCANCODE_KP_PLUS},
    {VK_SUBTRACT, SDL_SCANCODE_KP_MINUS}, {VK_DECIMAL, SDL_SCANCODE_KP_PERIOD}, {VK_DIVIDE, SDL_SCANCODE_KP_DIVIDE},
};

SDL_Scancode ScancodeFor(uint16_t vk) {
    for (const VkScan& v : kVkScans)
        if (v.vk == vk) return v.sc;
    return SDL_SCANCODE_UNKNOWN;
}

uint16_t VkFor(SDL_Scancode sc) {
    for (const VkScan& v : kVkScans)
        if (v.sc == sc) return v.vk;
    return 0;
}

bool Down(uint16_t vk) {
    if (vk == VK_SHIFT) return SDL_GetKeyboardState(nullptr)[SDL_SCANCODE_LSHIFT] ||
                                SDL_GetKeyboardState(nullptr)[SDL_SCANCODE_RSHIFT];
    if (vk == VK_CONTROL) return SDL_GetKeyboardState(nullptr)[SDL_SCANCODE_LCTRL] ||
                                  SDL_GetKeyboardState(nullptr)[SDL_SCANCODE_RCTRL];
    if (vk == VK_MENU) return SDL_GetKeyboardState(nullptr)[SDL_SCANCODE_LALT] ||
                               SDL_GetKeyboardState(nullptr)[SDL_SCANCODE_RALT];
    SDL_Scancode sc = ScancodeFor(vk);
    return sc != SDL_SCANCODE_UNKNOWN && SDL_GetKeyboardState(nullptr)[sc];
}

std::string Narrow(const wchar_t* w) {
    std::string out;
    if (!w) return out;
    for (; *w; w++) {
        uint32_t c = uint32_t(*w);
        if (c < 0x80) {
            out += char(c);
        } else if (c < 0x800) {
            out += char(0xC0 | (c >> 6));
            out += char(0x80 | (c & 0x3F));
        } else {
            out += char(0xE0 | (c >> 12));
            out += char(0x80 | ((c >> 6) & 0x3F));
            out += char(0x80 | (c & 0x3F));
        }
    }
    return out;
}

void Wide(const std::string& s, wchar_t* out, size_t n) {
    size_t at = 0;
    for (size_t i = 0; i < s.size() && at + 1 < n; i++) out[at++] = wchar_t(uint8_t(s[i]));
    if (n) out[std::min(at, n - 1)] = 0;
}

void Dispatch(uint32_t msg, uintptr_t wp, intptr_t lp) {
    if (g_state.message) g_state.message(msg, wp, lp);
}

void NoteMouseButton(uint32_t msg, uintptr_t wp) {
    Dispatch(msg, wp, 0);
}

}  // namespace

State& S() { return g_state; }

void Attach(SDL_Window* window) {
    g_state.window = window;
    RefreshDisplays();
    RefreshHdr();
    Dispatch(WM_CREATE, 0, 0);
    Dispatch(WM_ACTIVATE, WA_ACTIVE, 0);
}

uint16_t KeyUnicode(uint16_t vk) { return g_unicode[vk]; }

void Quit() {
    LOGR("quit requested by the game");
    g_state.quit = true;
    Dispatch(WM_CLOSE, 0, 0);
}

void PollTimers() {
    uint64_t now = SDL_GetTicks();
    static uint64_t displays_at = 0;
    if (now - displays_at >= 1000) {
        displays_at = now;
        RefreshDisplays();
        RefreshHdr();
    }
    std::lock_guard lock(g_state.timer_lock);
    for (Timer& t : g_state.timers) {
        if (now < t.next) continue;
        t.next = now + t.ms;
        Dispatch(WM_TIMER, t.id, 0);
    }
}

void HandleEvent(const SDL_Event& e) {
    switch (e.type) {
        case SDL_EVENT_QUIT:
        case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
            LOGR("quit: SDL event %u", unsigned(e.type));
            g_state.quit = true;
            Dispatch(WM_CLOSE, 0, 0);
            break;
        case SDL_EVENT_WINDOW_FOCUS_GAINED:
            g_state.focused = true;
            Dispatch(WM_ACTIVATE, WA_ACTIVE, 0);
            break;
        case SDL_EVENT_WINDOW_FOCUS_LOST:
            g_state.focused = false;
            Dispatch(WM_ACTIVATE, WA_INACTIVE, 0);
            Dispatch(WM_KILLFOCUS, 0, 0);
            break;
        case SDL_EVENT_WINDOW_SHOWN:
            g_state.visible = true;
            break;
        case SDL_EVENT_WINDOW_RESIZED:
        case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
            UpdateWindowSize();
            break;
        case SDL_EVENT_WINDOW_MOVED:
        case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
            if (g_state.window)
                if (SDL_DisplayID id = SDL_GetDisplayForWindow(g_state.window)) g_state.window_display = uintptr_t(id);
            break;
        case SDL_EVENT_DISPLAY_ADDED:
        case SDL_EVENT_DISPLAY_REMOVED:
        case SDL_EVENT_DISPLAY_MOVED:
        case SDL_EVENT_WINDOW_HDR_STATE_CHANGED:
            RefreshHdr();
            break;
        case SDL_EVENT_DISPLAY_DESKTOP_MODE_CHANGED:
        case SDL_EVENT_DISPLAY_CURRENT_MODE_CHANGED:
        case SDL_EVENT_DISPLAY_CONTENT_SCALE_CHANGED:
            RefreshDisplays();
            break;
        case SDL_EVENT_WINDOW_HIDDEN:
            g_state.visible = false;
            break;
        case SDL_EVENT_KEY_DOWN:
        case SDL_EVENT_KEY_UP: {
            uint16_t vk = VkFor(e.key.scancode);
            if (!vk) break;
            bool down = e.type == SDL_EVENT_KEY_DOWN;
            if (down) {
                SDL_Keycode key = SDL_GetKeyFromScancode(e.key.scancode, SDL_GetModState(), false);
                g_unicode[vk] = key > 0 && key < 0x80 && key >= 0x20 ? uint16_t(key) : 0;
            } else {
                g_unicode[vk] = 0;
            }
            intptr_t lp = intptr_t(e.key.scancode) << 16 | (e.key.repeat ? 1 << 30 : 0);
            input::NoteKey(down ? WM_KEYDOWN : WM_KEYUP, vk, lp);
            Dispatch(down ? WM_KEYDOWN : WM_KEYUP, vk, lp);
            break;
        }
        case SDL_EVENT_MOUSE_MOTION: {
            float gx = 0, gy = 0;
            SDL_GetGlobalMouseState(&gx, &gy);
            g_state.mouse_x = int(gx);
            g_state.mouse_y = int(gy);
            if (g_state.relative) {
                g_raw.header.dwType = RIM_TYPEMOUSE;
                g_raw.data.mouse.usFlags = 0;
                g_raw.data.mouse.usButtonFlags = 0;
                g_raw.data.mouse.lLastX = int(e.motion.xrel);
                g_raw.data.mouse.lLastY = int(e.motion.yrel);
                if (e.motion.xrel || e.motion.yrel) Dispatch(WM_INPUT, 0, intptr_t(&g_raw));
            }
            Dispatch(WM_MOUSEMOVE, 0, 0);
            Dispatch(WM_SETCURSOR, 0, HTCLIENT);
            break;
        }
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
        case SDL_EVENT_MOUSE_BUTTON_UP: {
            bool down = e.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
            if (e.button.button == SDL_BUTTON_LEFT) NoteMouseButton(down ? WM_LBUTTONDOWN : WM_LBUTTONUP, 0);
            else if (e.button.button == SDL_BUTTON_RIGHT) NoteMouseButton(down ? WM_RBUTTONDOWN : WM_RBUTTONUP, 0);
            break;
        }
        case SDL_EVENT_MOUSE_WHEEL: {
            g_raw.header.dwType = RIM_TYPEMOUSE;
            g_raw.data.mouse.usFlags = 0;
            g_raw.data.mouse.usButtonFlags = RI_MOUSE_WHEEL;
            g_raw.data.mouse.usButtonData = USHORT(SHORT(std::clamp(e.wheel.y, -1.0f, 1.0f) * 120.0f));
            g_raw.data.mouse.lLastX = 0;
            g_raw.data.mouse.lLastY = 0;
            Dispatch(WM_INPUT, 0, intptr_t(&g_raw));
            break;
        }
        default:
            break;
    }
}

void SetWindowMode() {
    if (!g_state.window) return;
    const app::Settings& s = app::Get();
    uint32_t w = 0, h = 0;
    app::ClientSize(w, h);
    SDL_DisplayID display = SDL_GetDisplayForWindow(g_state.window);
    if (!display) display = SDL_GetPrimaryDisplay();
    if (s.display_mode == app::DisplayMode::Windowed) {
        SDL_SetWindowFullscreen(g_state.window, false);
        SDL_SetWindowFullscreenMode(g_state.window, nullptr);
        if (s.width && s.height) SDL_SetWindowSize(g_state.window, int(s.width), int(s.height));
        SDL_Rect bounds{};
        if (SDL_GetDisplayUsableBounds(display, &bounds) && s.width && s.height) {
            SDL_SetWindowPosition(g_state.window, bounds.x + (bounds.w - int(s.width)) / 2,
                                  bounds.y + (bounds.h - int(s.height)) / 2);
        }
        if (!g_state.splash_active && !g_state.handover_active) SDL_ShowWindow(g_state.window);
    } else if (s.display_mode == app::DisplayMode::Borderless) {
        SDL_SetWindowFullscreenMode(g_state.window, nullptr);
        SDL_SetWindowFullscreen(g_state.window, true);
        if (!g_state.splash_active && !g_state.handover_active) SDL_ShowWindow(g_state.window);
    } else {
        // Fullscreen: the monitor's closest mode to the setting, when one is named
        SDL_DisplayMode closest{};
        const SDL_DisplayMode* mode = nullptr;
        if (s.width && s.height &&
            SDL_GetClosestFullscreenDisplayMode(display, int(s.width), int(s.height), 0.0f, false, &closest)) {
            mode = &closest;
        }
        SDL_SetWindowFullscreenMode(g_state.window, mode);
        SDL_SetWindowFullscreen(g_state.window, true);
        if (!g_state.splash_active && !g_state.handover_active) SDL_ShowWindow(g_state.window);
    }
    UpdateWindowSize();
    if (SDL_DisplayID id = SDL_GetDisplayForWindow(g_state.window)) g_state.window_display = uintptr_t(id);
}

void UpdateWindowSize() {
    int w = 0, h = 0;
    if (g_state.window) SDL_GetWindowSizeInPixels(g_state.window, &w, &h);
    g_state.win_w = w;
    g_state.win_h = h;
}

// the main thread's snapshot: the render and guest threads read it without touching SDL
void RefreshDisplays() {
    std::vector<DisplayInfo> list;
    int count = 0;
    if (SDL_DisplayID* ids = SDL_GetDisplays(&count)) {
        SDL_DisplayID primary = SDL_GetPrimaryDisplay();
        for (int i = 0; i < count; i++) {
            DisplayInfo d;
            d.id = uintptr_t(ids[i]);
            d.primary = ids[i] == primary;
            SDL_Rect r{};
            if (SDL_GetDisplayBounds(ids[i], &r)) {
                d.x = r.x;
                d.y = r.y;
                d.w = r.w;
                d.h = r.h;
            }
            if (SDL_GetDisplayUsableBounds(ids[i], &r)) {
                d.wx = r.x;
                d.wy = r.y;
                d.ww = r.w;
                d.wh = r.h;
            } else {
                d.wx = d.x;
                d.wy = d.y;
                d.ww = d.w;
                d.wh = d.h;
            }
            if (const SDL_DisplayMode* m = SDL_GetDesktopDisplayMode(ids[i])) {
                d.mode_w = uint32_t(m->w);
                d.mode_h = uint32_t(m->h);
                d.mode_hz = uint32_t(m->refresh_rate > 1 ? m->refresh_rate : 60);
            }
            // SDL lists no modes of its own: offer the common resolutions the desktop can hold
            constexpr std::pair<uint32_t, uint32_t> kCommon[] = {
                {640, 480},   {800, 600},   {1024, 768},  {1152, 864},  {1280, 720},  {1280, 800},
                {1280, 1024}, {1360, 768},  {1366, 768},  {1440, 900},  {1600, 900},  {1600, 1200},
                {1680, 1050}, {1920, 1080}, {1920, 1200}, {2560, 1440}, {2560, 1600}, {3840, 2160},
            };
            for (auto [mw, mh] : kCommon)
                if (mw <= d.mode_w && mh <= d.mode_h) d.modes.emplace_back(mw, mh);
            if (d.mode_w && d.mode_h) d.modes.emplace_back(d.mode_w, d.mode_h);
            std::sort(d.modes.begin(), d.modes.end());
            d.modes.erase(std::unique(d.modes.begin(), d.modes.end()), d.modes.end());
            d.name = "DISPLAY" + std::to_string(i + 1);
            list.push_back(std::move(d));
        }
        SDL_free(ids);
    }
    {
        std::lock_guard lock(g_state.displays_lock);
        g_state.displays = std::move(list);
    }
    UpdateWindowSize();
    if (g_state.window) {
        if (SDL_DisplayID id = SDL_GetDisplayForWindow(g_state.window)) g_state.window_display = uintptr_t(id);
    }
    if (!g_state.window_display) {
        std::lock_guard lock(g_state.displays_lock);
        if (!g_state.displays.empty()) g_state.window_display = g_state.displays[0].id;
    }
}

std::vector<DisplayInfo> Displays() {
    std::lock_guard lock(g_state.displays_lock);
    return g_state.displays;
}

uintptr_t WindowDisplay() { return g_state.window_display; }

// SDL 3.2's window HDR properties; the values are in scRGB's linear space, where 1.0 is 80 nits of SDR white
void RefreshHdr() {
    HdrInfo info;
    if (g_state.window) {
        SDL_PropertiesID props = SDL_GetWindowProperties(g_state.window);
        info.enabled = SDL_GetBooleanProperty(props, SDL_PROP_WINDOW_HDR_ENABLED_BOOLEAN, false);
        float white = SDL_GetFloatProperty(props, SDL_PROP_WINDOW_SDR_WHITE_LEVEL_FLOAT, 1.0f);
        float headroom = SDL_GetFloatProperty(props, SDL_PROP_WINDOW_HDR_HEADROOM_FLOAT, 1.0f);
        info.paper_nits = std::clamp(white * 80.0f, 80.0f, 1000.0f);
        info.peak_nits = info.enabled ? info.paper_nits * std::max(headroom, 1.0f) : info.paper_nits;
        info.peak_nits = std::min(info.peak_nits, 4000.0f);
    }
    std::lock_guard lock(g_state.hdr_lock);
    g_state.hdr = info;
}

HdrInfo Hdr() {
    std::lock_guard lock(g_state.hdr_lock);
    return g_state.hdr;
}

}  // namespace linuxplat

using namespace linuxplat;

BOOL EnumDisplayMonitors(HDC, LPRECT, MONITORENUMPROC cb, LPARAM lp) {
    for (const DisplayInfo& d : Displays()) {
        if (!cb) break;
        RECT rect{d.x, d.y, d.x + d.w, d.y + d.h};
        if (!cb(reinterpret_cast<HMONITOR>(d.id), nullptr, &rect, lp)) break;
    }
    return TRUE;
}

BOOL GetMonitorInfoW(HMONITOR mon, void* p) {
    auto* info = static_cast<LPMONITORINFOEXW>(p);
    std::vector<DisplayInfo> list = Displays();
    const DisplayInfo* found = nullptr;
    const DisplayInfo* primary = nullptr;
    for (const DisplayInfo& d : list) {
        if (d.id == uintptr_t(mon)) found = &d;
        if (d.primary) primary = &d;
    }
    if (!found) found = primary;
    if (!found && !list.empty()) found = &list[0];
    if (!found) return FALSE;
    info->rcMonitor = {found->x, found->y, found->x + found->w, found->y + found->h};
    info->rcWork = {found->wx, found->wy, found->wx + found->ww, found->wy + found->wh};
    info->dwFlags = found->primary ? MONITORINFOF_PRIMARY : 0;
    Wide(found->name, info->szDevice, 32);
    return TRUE;
}

BOOL EnumDisplaySettingsW(const wchar_t* device, DWORD mode, LPDEVMODEW dm) {
    // SDL lists no modes of its own: the desktop's is the only one, so a title cycles just it
    if (mode != 0 && mode != ENUM_CURRENT_SETTINGS && mode != ENUM_REGISTRY_SETTINGS) return FALSE;
    std::vector<DisplayInfo> list = Displays();
    const DisplayInfo* found = nullptr;
    std::string wanted = Narrow(device);
    for (const DisplayInfo& d : list) {
        if (!wanted.empty() && d.name == wanted) found = &d;
    }
    if (!found) {
        for (const DisplayInfo& d : list)
            if (d.id == WindowDisplay()) found = &d;
    }
    if (!found) {
        for (const DisplayInfo& d : list)
            if (d.primary) found = &d;
    }
    if (!found && !list.empty()) found = &list[0];
    if (!found) return FALSE;
    uint32_t width = found->mode_w;
    uint32_t height = found->mode_h;
    if (mode != ENUM_CURRENT_SETTINGS && mode != ENUM_REGISTRY_SETTINGS) {
        if (mode >= found->modes.size()) return FALSE;
        width = found->modes[mode].first;
        height = found->modes[mode].second;
    }
    dm->dmSize = sizeof(DEVMODEW);
    dm->dmPelsWidth = width;
    dm->dmPelsHeight = height;
    dm->dmDisplayFrequency = found->mode_hz;
    dm->dmBitsPerPel = 32;
    dm->dmFields = DM_PELSWIDTH | DM_PELSHEIGHT | DM_DISPLAYFREQUENCY;
    return found->mode_w && found->mode_h;
}

LONG ChangeDisplaySettingsExW(const wchar_t*, LPDEVMODEW, HWND, DWORD, LPVOID) { return DISP_CHANGE_SUCCESSFUL; }

HMONITOR MonitorFromWindow(HWND hwnd, DWORD) {
    if (uintptr_t id = WindowDisplay()) return reinterpret_cast<HMONITOR>(id);
    std::vector<DisplayInfo> list = Displays();
    for (const DisplayInfo& d : list)
        if (d.primary) return reinterpret_cast<HMONITOR>(d.id);
    return list.empty() ? nullptr : reinterpret_cast<HMONITOR>(list[0].id);
}

HMONITOR MonitorFromPoint(POINT p, DWORD) {
    std::vector<DisplayInfo> list = Displays();
    for (const DisplayInfo& d : list) {
        if (p.x >= d.x && p.x < d.x + d.w && p.y >= d.y && p.y < d.y + d.h)
            return reinterpret_cast<HMONITOR>(d.id);
    }
    for (const DisplayInfo& d : list)
        if (d.primary) return reinterpret_cast<HMONITOR>(d.id);
    return list.empty() ? nullptr : reinterpret_cast<HMONITOR>(list[0].id);
}

BOOL GetClientRect(HWND, LPRECT r) {
    *r = {0, 0, S().win_w.load(), S().win_h.load()};
    return TRUE;
}

BOOL GetWindowRect(HWND hwnd, LPRECT r) {
    int x = 0, y = 0, w = 0, h = 0;
    SDL_Window* window = hwnd ? static_cast<SDL_Window*>(hwnd) : S().window;
    if (window) {
        SDL_GetWindowPosition(window, &x, &y);
        SDL_GetWindowSize(window, &w, &h);
    }
    *r = {x, y, x + w, y + h};
    return TRUE;
}

BOOL GetCursorPos(LPPOINT p) {
    float x = 0, y = 0;
    SDL_GetGlobalMouseState(&x, &y);
    p->x = LONG(x);
    p->y = LONG(y);
    return TRUE;
}

BOOL ScreenToClient(HWND hwnd, LPPOINT p) {
    SDL_Window* window = hwnd ? static_cast<SDL_Window*>(hwnd) : S().window;
    int x = 0, y = 0;
    if (window) SDL_GetWindowPosition(window, &x, &y);
    p->x -= x;
    p->y -= y;
    return TRUE;
}

BOOL ClientToScreen(HWND hwnd, LPPOINT p) {
    SDL_Window* window = hwnd ? static_cast<SDL_Window*>(hwnd) : S().window;
    int x = 0, y = 0;
    if (window) SDL_GetWindowPosition(window, &x, &y);
    p->x += x;
    p->y += y;
    return TRUE;
}

HWND GetForegroundWindow() { return S().focused ? static_cast<HWND>(S().window) : nullptr; }

BOOL SetWindowPos(HWND hwnd, HWND, int x, int y, int cx, int cy, UINT flags) {
    SDL_Window* window = hwnd ? static_cast<SDL_Window*>(hwnd) : S().window;
    if (!window) return FALSE;
    if (!(flags & SWP_NOMOVE)) SDL_SetWindowPosition(window, x, y);
    if (!(flags & SWP_NOSIZE) && cx > 0 && cy > 0) SDL_SetWindowSize(window, cx, cy);
    if (flags & SWP_SHOWWINDOW) SDL_ShowWindow(window);
    if (flags & SWP_HIDEWINDOW) SDL_HideWindow(window);
    return TRUE;
}

BOOL ShowWindow(HWND hwnd, int cmd) {
    SDL_Window* window = hwnd ? static_cast<SDL_Window*>(hwnd) : S().window;
    if (!window) return FALSE;
    if (cmd == SW_HIDE) SDL_HideWindow(window);
    else if (cmd == SW_MINIMIZE) SDL_MinimizeWindow(window);
    else if (cmd == SW_RESTORE) SDL_RestoreWindow(window);
    else SDL_ShowWindow(window);
    return TRUE;
}

BOOL IsWindowVisible(HWND hwnd) {
    SDL_Window* window = hwnd ? static_cast<SDL_Window*>(hwnd) : S().window;
    return window && !(SDL_GetWindowFlags(window) & SDL_WINDOW_HIDDEN);
}

BOOL IsIconic(HWND hwnd) {
    SDL_Window* window = hwnd ? static_cast<SDL_Window*>(hwnd) : S().window;
    return window && (SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED);
}

BOOL SetWindowTextW(HWND hwnd, LPCWSTR text) {
    SDL_Window* window = hwnd ? static_cast<SDL_Window*>(hwnd) : S().window;
    if (window) SDL_SetWindowTitle(window, Narrow(text).c_str());
    return TRUE;
}

int GetSystemMetrics(int which) {
    if (which == SM_SWAPBUTTON) return 0;
    std::vector<DisplayInfo> list = Displays();
    for (const DisplayInfo& d : list)
        if (d.primary) return which == SM_CXSCREEN ? int(d.mode_w ? d.mode_w : d.w) : int(d.mode_h ? d.mode_h : d.h);
    return which == SM_CXSCREEN ? 1280 : 720;
}

int GetClassNameW(HWND, LPWSTR, int) { return 0; }
BOOL EnumThreadWindows(DWORD, WNDENUMPROC, LPARAM) { return TRUE; }
DWORD GetCurrentThreadId() { return DWORD(SDL_GetCurrentThreadID()); }
DWORD GetWindowThreadProcessId(HWND, LPDWORD pid) {
    if (pid) *pid = DWORD(getpid());
    return 0;
}

BOOL PostMessageW(HWND, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_CLOSE) {
        S().quit = true;
        return TRUE;
    }
    if (msg == WM_APP + 1) {
        S().apply_display = true;
        Dispatch(msg, wp, lp);
        return TRUE;
    }
    if (msg == WM_APP + 2) {
        S().open_window = true;
        return TRUE;
    }
    Dispatch(msg, wp, lp);
    return TRUE;
}

UINT_PTR SetTimer(HWND, UINT_PTR id, UINT ms, void*) {
    std::lock_guard lock(S().timer_lock);
    S().timers.push_back(Timer{id, ms, SDL_GetTicks() + ms});
    return id;
}

BOOL KillTimer(HWND, UINT_PTR id) {
    std::lock_guard lock(S().timer_lock);
    std::erase_if(S().timers, [id](const Timer& t) { return t.id == id; });
    return TRUE;
}

HMODULE GetModuleHandleW(LPCWSTR) { return nullptr; }
void* GetProcAddress(HMODULE, LPCSTR) { return nullptr; }

DWORD GetModuleFileNameW(HMODULE, LPWSTR out, DWORD n) {
    char path[PATH_MAX] = {};
    ssize_t len = readlink("/proc/self/exe", path, sizeof(path) - 1);
    if (len <= 0) return 0;
    std::string s(path, size_t(len));
    Wide(s, out, n);
    return DWORD(s.size());
}

const wchar_t* GetCommandLineW() {
    static std::wstring line;
    if (line.empty()) {
        for (int i = 0; i < app::ArgCount(); i++) {
            if (i) line += L' ';
            std::string a = app::Arg(i);
            line.append(a.begin(), a.end());
        }
    }
    return line.c_str();
}

int MessageBoxW(HWND, LPCWSTR text, LPCWSTR title, UINT type) {
    std::string message = Narrow(text);
    std::string caption = Narrow(title);
    SDL_MessageBoxData data{};
    data.flags = (type & MB_ICONERROR) ? SDL_MESSAGEBOX_ERROR : SDL_MESSAGEBOX_WARNING;
    data.title = caption.c_str();
    data.message = message.c_str();
    if (type & MB_YESNO) {
        SDL_MessageBoxButtonData buttons[2] = {{SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, IDYES, "Yes"},
                                               {SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, IDNO, "No"}};
        data.buttons = buttons;
        data.numbuttons = 2;
    } else {
        SDL_MessageBoxButtonData ok{SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, IDOK, "OK"};
        data.buttons = &ok;
        data.numbuttons = 1;
    }
    int pressed = -1;
    if (!SDL_ShowMessageBox(&data, &pressed)) return IDOK;
    return pressed < 0 ? IDOK : pressed;
}

void Sleep(DWORD ms) { SDL_Delay(ms); }
ULONGLONG GetTickCount64() { return SDL_GetTicks(); }

void GetLocalTime(LPSYSTEMTIME st) {
    time_t now = time(nullptr);
    struct tm t;
    localtime_r(&now, &t);
    st->wYear = WORD(t.tm_year + 1900);
    st->wMonth = WORD(t.tm_mon + 1);
    st->wDay = WORD(t.tm_mday);
    st->wDayOfWeek = WORD(t.tm_wday);
    st->wHour = WORD(t.tm_hour);
    st->wMinute = WORD(t.tm_min);
    st->wSecond = WORD(t.tm_sec);
    st->wMilliseconds = 0;
}

short GetAsyncKeyState(int vk) {
    if (vk >= 0 && vk <= 0xFFFF && ScriptedHeld(uint16_t(vk))) return short(0x8000);
    Uint32 buttons = SDL_GetMouseState(nullptr, nullptr);
    switch (vk) {
        case VK_LBUTTON: return (buttons & SDL_BUTTON_LMASK) ? short(0x8000) : 0;
        case VK_RBUTTON: return (buttons & SDL_BUTTON_RMASK) ? short(0x8000) : 0;
        case VK_MBUTTON: return (buttons & SDL_BUTTON_MMASK) ? short(0x8000) : 0;
        case VK_XBUTTON1: return (buttons & SDL_BUTTON_X1MASK) ? short(0x8000) : 0;
        case VK_XBUTTON2: return (buttons & SDL_BUTTON_X2MASK) ? short(0x8000) : 0;
    }
    if (vk < 0 || vk > 255) return 0;
    return Down(uint16_t(vk)) ? short(0x8000) : 0;
}

BOOL GetKeyboardState(BYTE* state) {
    for (int vk = 0; vk < 256; vk++) state[vk] = Down(uint16_t(vk)) ? 0x80 : 0;
    return TRUE;
}

HKL GetKeyboardLayout(DWORD) { return nullptr; }

UINT MapVirtualKeyExW(UINT code, UINT map, HKL) {
    if (map == MAPVK_VK_TO_CHAR) {
        if ((code >= 'A' && code <= 'Z') || (code >= '0' && code <= '9')) return code;
        if (code == VK_SPACE) return ' ';
        return 0;
    }
    return 0;
}

int ToUnicodeEx(UINT vk, UINT, const BYTE*, LPWSTR out, int n, UINT, HKL) {
    uint16_t c = KeyUnicode(uint16_t(vk));
    if (!c || n < 1) return 0;
    out[0] = wchar_t(c);
    return 1;
}

int GetKeyNameTextW(LONG, LPWSTR, int) { return 0; }

HCURSOR SetCursor(HCURSOR cursor) {
    if (!cursor) SDL_HideCursor();
    else {
        SDL_ShowCursor();
        SDL_SetCursor(static_cast<SDL_Cursor*>(cursor));
    }
    return cursor;
}

HCURSOR LoadCursorW(HINSTANCE, LPCWSTR) {
    if (!g_arrow_made) {
        g_arrow = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_DEFAULT);
        g_arrow_made = true;
    }
    return g_arrow;
}

int MultiByteToWideChar(UINT, DWORD, LPCSTR s, int len, LPWSTR out, int out_len) {
    std::u16string units;
    if (!s) return 0;
    size_t n = len < 0 ? std::strlen(s) : size_t(len);
    for (size_t i = 0; i < n;) {
        uint8_t c = uint8_t(s[i]);
        uint32_t cp = c;
        size_t extra = 0;
        if (c >= 0xF0) { cp = c & 0x07; extra = 3; }
        else if (c >= 0xE0) { cp = c & 0x0F; extra = 2; }
        else if (c >= 0xC0) { cp = c & 0x1F; extra = 1; }
        i++;
        for (size_t k = 0; k < extra && i < n; k++, i++) cp = (cp << 6) | (uint8_t(s[i]) & 0x3F);
        if (cp >= 0x10000) {
            cp -= 0x10000;
            units += char16_t(0xD800 + (cp >> 10));
            units += char16_t(0xDC00 + (cp & 0x3FF));
        } else {
            units += char16_t(cp);
        }
    }
    int count = int(units.size());
    if (out && out_len > 0) {
        int copy = std::min(count, out_len);
        std::memcpy(out, units.data(), size_t(copy) * sizeof(char16_t));
        count = copy;
    }
    return count;
}

BOOL GetComputerNameA(LPSTR out, LPDWORD n) {
    char name[256] = {};
    if (gethostname(name, sizeof(name) - 1) != 0) return FALSE;
    size_t len = std::strlen(name);
    if (n) {
        if (*n <= len) {
            *n = DWORD(len + 1);
            return FALSE;
        }
        *n = DWORD(len);
    }
    std::memcpy(out, name, len + 1);
    return TRUE;
}

BOOL RegisterRawInputDevices(const RAWINPUTDEVICE*, UINT, UINT) { return TRUE; }

UINT GetRawInputData(HRAWINPUT, UINT, void* data, UINT* size, UINT) {
    if (!size) return UINT(-1);
    if (!data) {
        *size = sizeof(RAWINPUT);
        return sizeof(RAWINPUT);
    }
    if (*size < sizeof(RAWINPUT)) {
        *size = sizeof(RAWINPUT);
        return UINT(-1);
    }
    std::memcpy(data, &g_raw, sizeof(RAWINPUT));
    *size = sizeof(RAWINPUT);
    return sizeof(RAWINPUT);
}

BOOL ClipCursor(const RECT* rect) {
    if (!S().window) return FALSE;
    bool grab = rect != nullptr;
    if (grab != S().relative) {
        SDL_SetWindowRelativeMouseMode(S().window, grab);
        S().relative = grab;
        LOGR("mouse: look %s", grab ? "captured" : "released");
    }
    return TRUE;
}
