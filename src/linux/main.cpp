// The native Linux host: SDL3 window and events, the recompiled game booted into it, the renderer on its own
// thread as on Windows.
#include <SDL3/SDL.h>

#include <algorithm>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <execinfo.h>
#include <fcntl.h>
#include <string>
#include <thread>
#include <unistd.h>

#include <imgui.h>
#include <backends/imgui_impl_sdl3.h>

#include "app/app.h"
#include "core/input.h"
#include "core/log.h"
#include "image_symbols.h"
#include "kernel/kernel.h"
#include "gpu/backend.h"
#include "linux/linux_internal.h"
#include "linux/plat.h"

namespace {

// a fatal signal: CrashDumps beside the exe gets the signal and the host's backtrace, then the log flushes
void CrashHandler(int sig, siginfo_t*, void*) {
    char path[512];
    std::snprintf(path, sizeof(path), "%s/CrashDumps/%s.%d.%lld.txt", app::ExeDir().string().c_str(), app::kGame.log,
                  sig, static_cast<long long>(time(nullptr)));
    int fd = open(path, O_CREAT | O_WRONLY | O_TRUNC, 0644);
    if (fd >= 0) {
        char line[128];
        int n = std::snprintf(line, sizeof(line), "signal %d at %lld\n", sig, static_cast<long long>(time(nullptr)));
        ssize_t unused = write(fd, line, size_t(n));
        (void)unused;
        void* frames[64];
        int count = backtrace(frames, int(std::size(frames)));
        backtrace_symbols_fd(frames, count, fd);
        fsync(fd);
        close(fd);
    }
    if (kernel::Thread* t = kernel::Current(); t && t->ctx) kernel::LogGuestStack(*t->ctx, 64);
    logx::Flush();
    std::_Exit(128 + sig);
}

void InstallCrashHandler() {
    static std::vector<char> stack(256 * 1024);
    stack_t ss{};
    ss.ss_sp = stack.data();
    ss.ss_size = stack.size();
    sigaltstack(&ss, nullptr);
    struct sigaction sa{};
    sa.sa_sigaction = CrashHandler;
    sa.sa_flags = SA_SIGINFO | SA_ONSTACK;
    sigemptyset(&sa.sa_mask);
    for (int sig : {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT}) sigaction(sig, &sa, nullptr);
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

}  // namespace

int main(int, char**) {
    std::filesystem::create_directories(app::ExeDir() / "CrashDumps");
    InstallCrashHandler();
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS | SDL_INIT_GAMEPAD | SDL_INIT_AUDIO)) {
        std::fprintf(stderr, "SDL failed to start: %s\n", SDL_GetError());
        return 1;
    }
    SDL_SetHint(SDL_HINT_VIDEO_X11_NET_WM_BYPASS_COMPOSITOR, "0");

    std::string log = app::kGame.log;
    if (app::Instance() > 1) log += "-" + std::to_string(app::Instance());
    logx::Init((app::ExeDir() / "logs").string(), log, false);
    app::Load();
    if (app::kGame.init) app::kGame.init();
    app::LogSystem();

    app::GameFiles game;
    if (!app::FindGame(game)) return 1;
    if (!app::PrepareGameCode(game)) return 1;

    app::HoldHandedFrame();
    bool splash = app::OpenSplash();
    app::Mode out = app::Output();
    std::string title = Narrow(app::kGame.title);
    std::string hdd = app::Instance() > 1 ? "hdd" + std::to_string(app::Instance()) : "hdd";
    if (app::Instance()) title += " [" + std::to_string(app::Instance()) + "]";
    SDL_Window* window = SDL_CreateWindow(title.c_str(), int(out.width), int(out.height),
                                          SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    if (!window) {
        LOGE("window: %s", SDL_GetError());
        return 1;
    }
    linuxplat::S().message = [](uint32_t msg, uintptr_t wp, intptr_t lp) {
        intptr_t result = 0;
        if (app::kGame.message) app::kGame.message(app::Window(), msg, wp, lp, &result);
    };
    linuxplat::Attach(window);
    linuxplat::SetWindowMode();
    if (!splash && !app::HandingOver()) {
        SDL_ShowWindow(window);
        SDL_RaiseWindow(window);
    }

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
    if (!ImGui_ImplSDL3_InitForVulkan(window)) {
        LOGE("imgui: SDL3 backend failed to start");
        return 1;
    }

    input::Init();
    if (app::kGame.window) app::kGame.window(app::Window());
    if (!kernel::Boot(game.xex, game.update, IMAGE_XEX, game.dir.string(),
                      (app::ExeDir() / hdd).string())) {
        LOGE("the game failed to start, see the log in the logs folder");
        return 1;
    }

    auto& platform = linuxplat::S();
    while (!platform.quit) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            {
                std::lock_guard lock(app::UiLock());
                ImGui_ImplSDL3_ProcessEvent(&e);
            }
            linuxplat::HandleEvent(e);
        }
        linuxplat::PollTimers();
        if (const char* at = std::getenv("XEX_CAPTURE_AT")) {
            static uint64_t start = SDL_GetTicks();
            static bool taken = false;
            if (!taken && SDL_GetTicks() - start >= uint64_t(std::atoi(at)) * 1000) {
                taken = true;
                gpu::g_capture = true;
            }
        }
        if (platform.close_splash.exchange(false)) {
            app::CloseSplash();
            platform.splash_active = false;
            linuxplat::SetWindowMode();
        }
        if (platform.apply_display.exchange(false)) linuxplat::SetWindowMode();
        if (platform.open_window.exchange(false)) {
            SDL_ShowWindow(window);
            SDL_RaiseWindow(window);
        }
        SDL_Delay(1);
    }
    LOGR("main loop ended");
    app::Save();
    logx::Flush();
    kernel::Shutdown(0);
}
