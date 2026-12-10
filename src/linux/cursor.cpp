// The game menus' cursor on Linux: cursor.png beside the exe, its visible part sized to the frame, as the Windows
// build's cursor.cpp does with WIC and a Win32 cursor.
#include "common/mouse.h"

#include <SDL3/SDL.h>

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <vector>

#include "app/app.h"
#include "core/log.h"
#include "linux/image.h"

namespace sr {

namespace {

constexpr float kPageHeight = 480.0f;
constexpr float kVisibleSize = 17.0f;
constexpr uint32_t kVisibleAlpha = 32;

std::vector<uint8_t> g_image;  // BGRA
int g_width = 0;
int g_height = 0;
int g_extent = 0;
bool g_read = false;
SDL_Cursor* g_cursor = nullptr;
SDL_Cursor* g_previous = nullptr;
int g_frame_height = 0;

struct Box {
    int x0, y0, x1, y1;
};

Box Measure() {
    Box box{g_width, g_height, 0, 0};
    for (int y = 0; y < g_height; y++) {
        for (int x = 0; x < g_width; x++) {
            if (g_image[(size_t(y) * g_width + x) * 4 + 3] < kVisibleAlpha) continue;
            box.x0 = std::min(box.x0, x);
            box.x1 = std::max(box.x1, x + 1);
            box.y0 = std::min(box.y0, y);
            box.y1 = std::max(box.y1, y + 1);
        }
    }
    return box;
}

void Read() {
    g_read = true;
    std::filesystem::path path;
    bool loaded = false;
    std::error_code ec;
    for (const char* name : {"cursor.png", "cursor.dds"}) {
        path = app::ExeDir() / name;
        if (!std::filesystem::exists(path, ec)) continue;
        loaded = name[7] == 'p' ? linuximage::LoadFile(path, g_image, g_width, g_height)
                                : linuximage::LoadDds(path, g_image, g_width, g_height);
        if (loaded) break;
        g_image.clear();
        LOGE("cursor: %s could not be read", path.string().c_str());
    }
    if (!loaded) return;
    Box box = Measure();
    g_extent = box.x1 > box.x0 ? std::max(box.x1 - box.x0, box.y1 - box.y0) : std::max(g_width, g_height);
    LOGR("cursor: %s, %dx%d, visible %d..%d x %d..%d", path.string().c_str(), g_width, g_height, box.x0, box.x1,
         box.y0, box.y1);
}

// bilinear, straight alpha kept
std::vector<uint8_t> Scale(int cw, int ch) {
    std::vector<uint8_t> out(size_t(cw) * ch * 4);
    for (int y = 0; y < ch; y++) {
        float sy = (y + 0.5f) * g_height / ch - 0.5f;
        int y0 = std::clamp(int(std::floor(sy)), 0, g_height - 1);
        int y1 = std::min(y0 + 1, g_height - 1);
        float fy = std::clamp(sy - y0, 0.0f, 1.0f);
        for (int x = 0; x < cw; x++) {
            float sx = (x + 0.5f) * g_width / cw - 0.5f;
            int x0 = std::clamp(int(std::floor(sx)), 0, g_width - 1);
            int x1 = std::min(x0 + 1, g_width - 1);
            float fx = std::clamp(sx - x0, 0.0f, 1.0f);
            for (int c = 0; c < 4; c++) {
                float a = g_image[(size_t(y0) * g_width + x0) * 4 + c];
                float b = g_image[(size_t(y0) * g_width + x1) * 4 + c];
                float d = g_image[(size_t(y1) * g_width + x0) * 4 + c];
                float e = g_image[(size_t(y1) * g_width + x1) * 4 + c];
                out[(size_t(y) * cw + x) * 4 + c] = uint8_t(std::lround((a * (1 - fx) + b * fx) * (1 - fy) +
                                                                       (d * (1 - fx) + e * fx) * fy));
            }
        }
    }
    return out;
}

SDL_Cursor* Build(int frame_height) {
    float scale = frame_height * kVisibleSize / kPageHeight / float(g_extent);
    int cw = std::max(1, int(std::lround(g_width * scale)));
    int ch = std::max(1, int(std::lround(g_height * scale)));
    std::vector<uint8_t> pixels = Scale(cw, ch);
    SDL_Surface* surface = SDL_CreateSurfaceFrom(cw, ch, SDL_PIXELFORMAT_ARGB8888, pixels.data(), cw * 4);
    if (!surface) return nullptr;
    SDL_Cursor* cursor = SDL_CreateColorCursor(surface, 0, 0);
    SDL_DestroySurface(surface);
    return cursor;
}

}  // namespace

void* MenuCursor() {
    if (!g_read) Read();
    if (g_image.empty()) return nullptr;
    RECT r;
    if (!GetClientRect(static_cast<HWND>(app::Window()), &r)) return nullptr;
    int frame_height = int(r.bottom);
    if (frame_height <= 0) return nullptr;
    if (frame_height != g_frame_height || !g_cursor) {
        SDL_Cursor* cursor = Build(frame_height);
        if (!cursor) return nullptr;
        if (g_previous) SDL_DestroyCursor(g_previous);
        g_previous = g_cursor;
        g_cursor = cursor;
        g_frame_height = frame_height;
    }
    return g_cursor;
}

}  // namespace sr
