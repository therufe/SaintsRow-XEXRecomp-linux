// XInput's keystrokes from the SDL key events: the win32_shim hands each down and up over.
#include "core/input.h"

#include <deque>
#include <mutex>

#include "linux/linux_internal.h"
#include "linux/win32_shim.h"

namespace input {

namespace {

constexpr size_t kMaxKeystrokes = 32;

std::mutex g_keys_lock;
std::deque<Keystroke> g_keys;

uint16_t Unicode(uint16_t vk) { return linuxplat::KeyUnicode(vk); }

}  // namespace

void NoteKey(uint32_t msg, uintptr_t wp, intptr_t lp) {
    bool down = msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN;
    bool up = msg == WM_KEYUP || msg == WM_SYSKEYUP;
    if (!down && !up) return;
    Keystroke k;
    k.vk = uint16_t(wp);
    k.flags = up ? kKeyUp : kKeyDown;
    if (down && (lp & (1 << 30))) k.flags |= kKeyRepeat;
    if (down) k.unicode = Unicode(k.vk);
    std::lock_guard lock(g_keys_lock);
    if (g_keys.size() == kMaxKeystrokes) g_keys.pop_front();
    g_keys.push_back(k);
}

bool TakeKeystroke(Keystroke& out) {
    std::lock_guard lock(g_keys_lock);
    if (g_keys.empty()) return false;
    out = g_keys.front();
    g_keys.pop_front();
    return true;
}

}  // namespace input
