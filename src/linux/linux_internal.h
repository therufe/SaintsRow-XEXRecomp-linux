#pragma once
// shared state between the SDL event pump (win32_shim.cpp), app.cpp and main.cpp
#include <SDL3/SDL.h>

#include <windows.h>

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

namespace app {
struct Mode;
}

namespace linuxplat {

struct DisplayInfo {
    uintptr_t id = 0;
    int x = 0, y = 0, w = 0, h = 0;       // the monitor
    int wx = 0, wy = 0, ww = 0, wh = 0;  // its work area
    uint32_t mode_w = 0, mode_h = 0, mode_hz = 0;  // its desktop mode
    std::vector<std::pair<uint32_t, uint32_t>> modes;  // the modes the resolution row may pick, smallest first
    bool primary = false;
    std::string name;  // "DISPLAY1"
};

struct HdrInfo {
    bool enabled = false;
    float paper_nits = 200.0f;  // SDR white
    float peak_nits = 1000.0f;
};

struct Timer {
    UINT_PTR id = 0;
    uint32_t ms = 0;
    uint64_t next = 0;
};

struct State {
    SDL_Window* window = nullptr;
    std::atomic<bool> quit{false};
    std::atomic<bool> focused{true};
    std::atomic<bool> visible{true};
    std::atomic<bool> relative{false};
    std::atomic<bool> apply_display{false};
    std::atomic<bool> open_window{false};
    std::atomic<bool> splash_active{false};
    std::atomic<bool> handover_active{false};
    std::atomic<bool> close_splash{false};
    bool window_open_done = false;
    // last global cursor position, from SDL
    std::atomic<int> mouse_x{0};
    std::atomic<int> mouse_y{0};
    // the window's pixel size and display, kept for calls from the render and guest threads
    std::atomic<int> win_w{0};
    std::atomic<int> win_h{0};
    std::atomic<uintptr_t> window_display{0};
    std::vector<DisplayInfo> displays;
    std::mutex displays_lock;
    HdrInfo hdr;
    std::mutex hdr_lock;
    // the game's message hook, called on the main thread with synthetic Win32 messages
    void (*message)(uint32_t msg, uintptr_t wp, intptr_t lp) = nullptr;
    std::mutex timer_lock;
    std::vector<Timer> timers;
};

State& S();
// the SDL window is up: start routing the game's messages through it
void Attach(SDL_Window* window);
// one SDL event, main thread
void HandleEvent(const SDL_Event& e);
// fire due WM_TIMER callbacks, main thread
void PollTimers();
// the unicode character the last key down for vk produced, 0 when none
uint16_t KeyUnicode(uint16_t vk);
void Quit();
// center the window on its display, borders as the display mode says
void SetWindowMode();
// the monitors, read on the main thread; every other thread reads the cache
void RefreshDisplays();
std::vector<DisplayInfo> Displays();
uintptr_t WindowDisplay();
// the window's HDR state, read on the main thread; the renderer reads the cache
void RefreshHdr();
HdrInfo Hdr();
// the window's pixel size as the event loop last saw it
void UpdateWindowSize();

}  // namespace linuxplat
