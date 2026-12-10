// The host side on Linux: settings file, the game's files, the display modes and frame pacing.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <poll.h>
#include <sys/wait.h>
#include <unistd.h>
#include <sys/utsname.h>

#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>
#include <toml++/toml.hpp>

#include "app/app.h"
#include "audio/xaudio2.h"
#include "core/log.h"
#include "cpu/dispatch.h"
#include "gpu/backend.h"
#include "kernel/kernel.h"
#include "linux/linux_internal.h"
#include "linux/plat.h"
#include "linux/image.h"
#include "xam/xam.h"

extern char** environ;

namespace app {

namespace {

const char* kModes[] = {"fullscreen", "borderless", "windowed"};
const char* kRenderers[] = {"d3d11", "d3d12", "vulkan"};

std::filesystem::path File() { return ExeDir() / kGame.settings; }

std::string PortName(const Port& p) {
    std::string name = p.keyboard ? "keyboard" : "";
    if (p.pad >= 0) name += (name.empty() ? "controller" : "+controller") + std::to_string(p.pad + 1);
    return name.empty() ? "none" : name;
}

// the console's language ids from the desktop's LANG
uint32_t SystemLanguage() {
    const char* lang = std::getenv("LC_ALL");
    if (!lang || !*lang) lang = std::getenv("LC_MESSAGES");
    if (!lang || !*lang) lang = std::getenv("LANG");
    std::string code = lang ? lang : "en";
    if (code.rfind("ja", 0) == 0) return kJapanese;
    if (code.rfind("de", 0) == 0) return kGerman;
    if (code.rfind("fr", 0) == 0) return kFrench;
    if (code.rfind("es", 0) == 0) return kSpanish;
    if (code.rfind("it", 0) == 0) return kItalian;
    if (code.rfind("ko", 0) == 0) return kKorean;
    if (code.rfind("pt", 0) == 0) return kPortuguese;
    if (code.rfind("pl", 0) == 0) return kPolish;
    if (code.rfind("ru", 0) == 0) return kRussian;
    if (code.rfind("zh", 0) == 0) return code.find("CN") != std::string::npos ? kChineseSimplified
                                                                            : kChineseTraditional;
    return kEnglish;
}

Port ParsePort(const std::string& name, Port fallback) {
    Port p;
    p.keyboard = name.find("keyboard") != std::string::npos;
    if (size_t at = name.find("controller"); at != std::string::npos && at + 10 < name.size()) {
        int n = name[at + 10] - '0';
        if (n >= 1 && n <= kPorts) p.pad = n - 1;
    }
    return p.keyboard || p.pad >= 0 || name == "none" ? p : fallback;
}

std::string PlayerKey(int port) { return "player" + std::to_string(port + 1); }

void LoadPlayers(const toml::table& t, Settings& s) {
    Port read[kPorts];
    for (int i = 0; i < kPorts; i++) {
        std::string name = t[PlayerKey(i)].value_or(PortName(s.players[i]));
        read[i] = ParsePort(name, s.players[i]);
    }
    for (int i = 0; i < kPorts; i++) {
        for (int j = 0; j < i; j++) {
            if (read[j].keyboard) read[i].keyboard = false;
            if (read[j].pad == read[i].pad) read[i].pad = -1;
        }
    }
    for (int i = 1; i < kPorts && !read[0].keyboard && read[0].pad < 0; i++) std::swap(read[0], read[i]);
    std::copy(std::begin(read), std::end(read), s.players);
}

std::vector<std::string>& Args() {
    static std::vector<std::string> args = [] {
        std::vector<std::string> out;
        std::ifstream f("/proc/self/cmdline", std::ios::binary);
        std::string item;
        while (std::getline(f, item, '\0')) out.push_back(item);
        if (out.empty()) out.push_back("SaintsRow");
        return out;
    }();
    return args;
}

uint32_t RefreshRate() {
    std::vector<linuxplat::DisplayInfo> list = linuxplat::Displays();
    uintptr_t want = linuxplat::WindowDisplay();
    for (const linuxplat::DisplayInfo& d : list)
        if (d.id == want && d.mode_hz > 1) return d.mode_hz;
    for (const linuxplat::DisplayInfo& d : list)
        if (d.primary && d.mode_hz > 1) return d.mode_hz;
    return 60;
}

}  // namespace

int ArgCount() { return int(Args().size()); }
std::string Arg(int index) { return index >= 0 && index < ArgCount() ? Args()[size_t(index)] : std::string(); }

Settings& Get() {
    static Settings s;
    return s;
}

Renderer DefaultRenderer() { return Renderer::Vulkan; }

void Load() {
    Settings& s = Get();
    toml::table t;
    try {
        t = toml::parse_file(File().string());
    } catch (...) {
        return;
    }
    std::string mode = t["display_mode"].value_or(std::string(kModes[uint32_t(s.display_mode)]));
    for (uint32_t i = 0; i < 3; i++)
        if (mode == kModes[i]) s.display_mode = DisplayMode(i);
    s.width = t["width"].value_or(s.width);
    s.height = t["height"].value_or(s.height);
    s.render_percent = t["render_percent"].value_or(s.render_percent);
    s.fps_cap = t["fps_cap"].value_or(s.fps_cap);
    s.vsync = t["vsync"].value_or(s.vsync);
    std::string renderer = t["renderer"].value_or(std::string(kRenderers[uint32_t(s.renderer)]));
    for (uint32_t i = 0; i < 3; i++)
        if (renderer == kRenderers[i]) s.renderer = Renderer(i);
    // a settings file from Windows may name Direct3D, which this build does not have
    if (s.renderer != Renderer::Vulkan) s.renderer = Renderer::Vulkan;
    s.aniso = t["anisotropic_filtering"].value_or(s.aniso);
    s.msaa = t["msaa"].value_or(s.msaa);
    s.async_shaders = t["async_shaders"].value_or(s.async_shaders);
    s.custom_textures = t["custom_textures"].value_or(s.custom_textures);
    s.dump_textures = t["dump_textures"].value_or(s.dump_textures);
    s.texture_dump_format = std::min(t["texture_dump_format"].value_or(s.texture_dump_format), 1u);
    s.join_ip = t["join_ip"].value_or(s.join_ip);
    s.microphone = t["microphone"].value_or(s.microphone);
    s.push_to_talk = t["push_to_talk"].value_or(s.push_to_talk);
    LoadPlayers(t, s);
    s.audio_output = std::min(t["audio_output"].value_or(s.audio_output), audio::kOutputMono);
    s.pause_on_focus_loss = t["pause_on_focus_loss"].value_or(s.pause_on_focus_loss);
    s.language = std::min(t["language"].value_or(s.language), uint32_t(kRussian));
    for (const Option& o : kGame.options) {
        if (o.flag) *o.flag = t[o.key].value_or(*o.flag);
        else *o.value = t[o.key].value_or(*o.value);
    }
    if (kGame.load) kGame.load(&t);
    audio::SetOutputMode(s.audio_output);
}

namespace {

toml::table Table() {
    const Settings& s = Get();
    toml::table t{{"display_mode", kModes[uint32_t(s.display_mode)]},
                  {"width", int64_t(s.width)},
                  {"height", int64_t(s.height)},
                  {"render_percent", int64_t(s.render_percent)},
                  {"fps_cap", int64_t(s.fps_cap)},
                  {"vsync", s.vsync},
                  {"renderer", kRenderers[uint32_t(s.renderer)]},
                  {"anisotropic_filtering", int64_t(s.aniso)},
                  {"msaa", int64_t(s.msaa)},
                  {"async_shaders", s.async_shaders},
                  {"custom_textures", s.custom_textures},
                  {"dump_textures", s.dump_textures},
                  {"texture_dump_format", int64_t(s.texture_dump_format)},
                  {"join_ip", s.join_ip},
                  {"microphone", s.microphone},
                  {"push_to_talk", s.push_to_talk},
                  {"audio_output", int64_t(s.audio_output)},
                  {"pause_on_focus_loss", s.pause_on_focus_loss},
                  {"language", int64_t(s.language)}};
    for (int i = 0; i < kPorts; i++) t.insert(PlayerKey(i), PortName(s.players[i]));
    for (const Option& o : kGame.options) {
        if (o.flag) t.insert(o.key, *o.flag);
        else t.insert(o.key, int64_t(*o.value));
    }
    if (kGame.save) kGame.save(&t);
    return t;
}

}  // namespace

void Save() {
    std::ofstream f(File());
    f << Table() << "\n";
}

void LogSettings() {
    std::ostringstream text;
    text << Table();
    std::istringstream lines(text.str());
    LOGR("Settings:");
    for (std::string line; std::getline(lines, line);)
        if (!line.empty()) LOGR("  %s", line.c_str());
}

void LogSystem() {
    struct utsname u {};
    if (!uname(&u)) LOGR("System: %s %s %s", u.sysname, u.release, u.machine);
    LOGR("SDL %d.%d.%d, video driver %s", SDL_VERSIONNUM_MAJOR(SDL_GetVersion()),
         SDL_VERSIONNUM_MINOR(SDL_GetVersion()), SDL_VERSIONNUM_MICRO(SDL_GetVersion()),
         SDL_GetCurrentVideoDriver() ? SDL_GetCurrentVideoDriver() : "?");
    std::ifstream cpu("/proc/cpuinfo");
    for (std::string line; std::getline(cpu, line);) {
        if (line.rfind("model name", 0) != 0) continue;
        size_t at = line.find(':');
        if (at != std::string::npos) LOGR("CPU: %s", line.c_str() + at + 2);
        break;
    }
    long pages = sysconf(_SC_PHYS_PAGES), size = sysconf(_SC_PAGE_SIZE);
    if (pages > 0 && size > 0) LOGR("Memory: %.1f GB", double(pages) * double(size) / (1ull << 30));
    LogSettings();
}

Mode Desktop() {
    std::vector<linuxplat::DisplayInfo> list = linuxplat::Displays();
    uintptr_t want = linuxplat::WindowDisplay();
    const linuxplat::DisplayInfo* found = nullptr;
    for (const linuxplat::DisplayInfo& d : list)
        if (d.id == want) found = &d;
    if (!found)
        for (const linuxplat::DisplayInfo& d : list)
            if (d.primary) found = &d;
    if (!found && !list.empty()) found = &list[0];
    if (found && found->mode_w && found->mode_h) return {found->mode_w, found->mode_h};
    return {1280, 720};
}

Mode Output() {
    const Settings& s = Get();
    if (s.width && s.height) return {s.width, s.height};
    return Desktop();
}

bool Widescreen() {
    static std::atomic<uint64_t> key{~0ull};
    static std::atomic<bool> wide{true};
    const Settings& s = Get();
    uint64_t k = uint64_t(s.width) << 32 | s.height;
    if (key.exchange(k) != k) {
        Mode m = Output();
        wide = m.width * 2 >= m.height * 3;
    }
    return wide;
}

Mode CachedOutput() { return Output(); }

float RenderScale(uint32_t guest_height) {
    float h = CachedOutput().height * (Get().render_percent / 100.0f);
    return guest_height ? std::max(h / guest_height, 0.1f) : 1.0f;
}

uint32_t ResolveLanguage(uint32_t setting) {
    uint32_t language = setting ? setting : SystemLanguage();
    const std::vector<uint32_t>& shipped = kGame.languages;
    return std::find(shipped.begin(), shipped.end(), language) != shipped.end() ? language : uint32_t(kEnglish);
}

uint32_t BootLanguage() {
    static const uint32_t language = ResolveLanguage(Get().language);
    return language;
}

namespace {

SDL_Window* g_splash = nullptr;
std::atomic<bool> g_splash_waiting{false};
std::chrono::steady_clock::time_point g_splash_until;

std::atomic<bool> g_handing{false};
int g_handover_fd = -1;

std::string NarrowAscii(const wchar_t* w) {
    std::string out;
    for (; w && *w; w++) out += char(*w < 0x80 ? *w : '?');
    return out;
}

}  // namespace

std::filesystem::path ExeDir() {
    char path[4096] = {};
    ssize_t n = readlink("/proc/self/exe", path, sizeof(path) - 1);
    return std::filesystem::path(std::string(path, n > 0 ? size_t(n) : 0)).parent_path();
}

int Instance() {
    static const int n = [] {
        for (int i = 0; i + 1 < ArgCount(); i++)
            if (Arg(i) == "--instance") return std::max(0, std::min(8, std::atoi(Arg(i + 1).c_str())));
        return 0;
    }();
    return n;
}

void* Window() { return linuxplat::S().window; }

std::recursive_mutex& UiLock() {
    static std::recursive_mutex m;
    return m;
}

void ApplyDisplay() { linuxplat::S().apply_display = true; }

void OpenGameWindow(bool) {
    linuxplat::S().open_window = true;
    linuxplat::S().window_open_done = true;
}

bool OpenSplash() {
    for (int i = 0; i < ArgCount(); i++)
        if (Arg(i) == "--relaunched") return false;
    std::string base = NarrowAscii(kGame.splash);
    std::vector<uint8_t> bgra;
    int w = 0, h = 0;
    std::filesystem::path path;
    for (const char* ext : {".bmp", ".png"}) {
        path = ExeDir() / (base + ext);
        std::error_code ec;
        if (!std::filesystem::exists(path, ec)) continue;
        if (linuximage::LoadFile(path, bgra, w, h) && w > 0 && h > 0) break;
        bgra.clear();
    }
    if (bgra.empty()) return false;
    SDL_DisplayID display = SDL_GetPrimaryDisplay();
    SDL_Rect bounds{};
    SDL_GetDisplayBounds(display, &bounds);
    int x = bounds.x + (bounds.w - w) / 2;
    int y = bounds.y + (bounds.h - h) / 2;
    SDL_Window* splash = SDL_CreateWindow(NarrowAscii(kGame.title).c_str(), w, h,
                                          SDL_WINDOW_BORDERLESS | SDL_WINDOW_ALWAYS_ON_TOP | SDL_WINDOW_TRANSPARENT);
    if (!splash) {
        LOGE("splash: %s", SDL_GetError());
        return false;
    }
    SDL_SetWindowPosition(splash, x, y);
    SDL_Surface* surface = SDL_GetWindowSurface(splash);
    if (surface) {
        SDL_FillSurfaceRect(surface, nullptr, SDL_MapSurfaceRGBA(surface, 0, 0, 0, 0));
        SDL_Surface* image = SDL_CreateSurfaceFrom(w, h, SDL_PIXELFORMAT_ARGB8888, bgra.data(), w * 4);
        if (image) {
            SDL_BlitSurface(image, nullptr, surface, nullptr);
            SDL_DestroySurface(image);
        }
        SDL_UpdateWindowSurface(splash);
    }
    SDL_ShowWindow(splash);
    SDL_RaiseWindow(splash);
    g_splash = splash;
    linuxplat::S().splash_active = true;
    g_splash_until = std::chrono::steady_clock::now() + std::chrono::seconds(1);
    g_splash_waiting = true;
    LOGR("splash: %s, %dx%d", path.string().c_str(), w, h);
    return true;
}

void SplashFirstFrame() {
    if (!g_splash_waiting.exchange(false)) return;
    std::this_thread::sleep_until(g_splash_until);
    linuxplat::S().close_splash = true;
    OpenGameWindow();
}

void CloseSplash() {
    if (!g_splash) return;
    SDL_DestroyWindow(g_splash);
    g_splash = nullptr;
    LOGR("splash: closed");
}

void HandOver(const std::filesystem::path& exe) {
    LOGR("handover: starting %s", exe.string().c_str());
    std::vector<std::string> args = Args();
    bool relaunched = std::find(args.begin() + 1, args.end(), "--relaunched") != args.end();
    int pipefd[2] = {-1, -1};
    if (pipe(pipefd) != 0) {
        LOGR("handover: no pipe, starting %s plainly", exe.string().c_str());
        execl(exe.c_str(), exe.c_str(), "--relaunched", static_cast<char*>(nullptr));
        std::_Exit(0);
    }
    // the child writes one byte once it has drawn; the argv and environment are made before the fork
    std::vector<std::string> kept(args.begin() + 1, args.end());
    if (!relaunched) kept.push_back("--relaunched");
    std::vector<char*> argv;
    argv.push_back(const_cast<char*>(exe.string().c_str()));
    for (std::string& a : kept) argv.push_back(a.data());
    argv.push_back(nullptr);
    std::vector<std::string> env;
    for (char** e = environ; e && *e; e++) env.push_back(*e);
    env.push_back("XEX_HANDOVER_FD=3");
    std::vector<char*> envp;
    for (std::string& e : env) envp.push_back(e.data());
    envp.push_back(nullptr);

    pid_t pid = fork();
    if (pid == 0) {
        dup2(pipefd[1], 3);
        close(pipefd[0]);
        close(pipefd[1]);
        execve(exe.string().c_str(), argv.data(), envp.data());
        std::_Exit(1);
    }
    close(pipefd[1]);
    if (pid > 0) {
        pollfd p{pipefd[0], POLLIN, 0};
        if (poll(&p, 1, 30000) <= 0) LOGE("handover: %s did not draw in time", exe.string().c_str());
        char byte = 0;
        ssize_t ignored = read(pipefd[0], &byte, 1);
        (void)ignored;
    } else {
        LOGE("handover: %s did not start", exe.string().c_str());
    }
    close(pipefd[0]);
    logx::Flush();
    std::_Exit(0);
}

void HoldHandedFrame() {
    if (const char* fd = std::getenv("XEX_HANDOVER_FD")) {
        g_handover_fd = std::atoi(fd);
        g_handing = true;
        linuxplat::S().handover_active = true;
        LOGR("handover: the previous instance stays on screen until this one draws");
    }
}

bool HandingOver() { return g_handing; }

void HandoverSwap() {
    static std::atomic<uint32_t> swaps{0};
    if (!g_handing || swaps.fetch_add(1) + 1 < 8 || !g_handing.exchange(false)) return;
    linuxplat::S().handover_active = false;
    OpenGameWindow(false);
    if (g_handover_fd >= 0) {
        char byte = 1;
        ssize_t ignored = write(g_handover_fd, &byte, 1);
        (void)ignored;
        close(g_handover_fd);
        g_handover_fd = -1;
    }
}

int Choose(const wchar_t* heading, const std::vector<std::wstring>& choices) {
    if (!linuxplat::S().window || choices.empty()) return 0;
    std::string title = "Saints Row";
    std::string message;
    for (size_t i = 0; i < choices.size(); i++) {
        if (i) message += "\n";
        for (wchar_t c : choices[i]) message += char(c < 0x80 ? c : '?');
    }
    SDL_MessageBoxData data{};
    data.flags = SDL_MESSAGEBOX_INFORMATION;
    data.title = title.c_str();
    data.message = message.c_str();
    std::vector<SDL_MessageBoxButtonData> buttons(choices.size());
    for (size_t i = 0; i < choices.size(); i++) buttons[i] = {i == 0 ? SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT : 0,
                                                              int(i), ""};
    std::vector<std::string> labels(choices.size());
    for (size_t i = 0; i < choices.size(); i++) {
        labels[i] = std::to_string(i + 1);
        buttons[i].text = labels[i].c_str();
    }
    data.buttons = buttons.data();
    data.numbuttons = int(buttons.size());
    int pressed = -1;
    if (!SDL_ShowMessageBox(&data, &pressed) || pressed < 0) return -1;
    return pressed;
}

void Pace() {
    using clock = std::chrono::steady_clock;
    static clock::time_point next = clock::now();
    uint32_t cap = Get().fps_cap;
    if (cap == kFpsCapRefresh) cap = RefreshRate();
    auto now = clock::now();
    if (!cap) {
        next = now;
        return;
    }
    auto period = std::chrono::nanoseconds(1000000000ull / cap);
    next += period;
    if (next < now - period) next = now;
    while (clock::now() + std::chrono::milliseconds(2) < next) SDL_Delay(1);
    while (clock::now() < next) std::this_thread::yield();
}

void WaitWhileUnfocused() {
    if (!Get().pause_on_focus_loss || xam::InNetSession()) return;
    auto& s = linuxplat::S();
    if (!s.visible || s.quit) return;
    if (s.focused) return;
    audio::SetPaused(true);
    kernel::HoldGuestTime(true);
    while (!s.focused && !s.quit) SDL_Delay(20);
    kernel::HoldGuestTime(false);
    audio::SetPaused(false);
}

// platform: Vulkan, the window, arguments
std::vector<const char*> VulkanInstanceExtensions() {
    std::vector<const char*> names;
    Uint32 n = 0;
    if (const char* const* ext = SDL_Vulkan_GetInstanceExtensions(&n)) names.assign(ext, ext + n);
    if (std::find(names.begin(), names.end(), VK_KHR_SURFACE_EXTENSION_NAME) == names.end())
        names.push_back(VK_KHR_SURFACE_EXTENSION_NAME);
    return names;
}

bool CreateVulkanSurface(VkInstance instance, VkSurfaceKHR* surface) {
    SDL_Window* window = linuxplat::S().window;
    return window && SDL_Vulkan_CreateSurface(window, instance, nullptr, surface);
}

void ClientSize(uint32_t& width, uint32_t& height) {
    // the event loop's snapshot: the renderer asks on its own thread
    width = uint32_t(std::max(linuxplat::S().win_w.load(), 0));
    height = uint32_t(std::max(linuxplat::S().win_h.load(), 0));
    if (!width || !height) {
        Mode out = Output();
        width = out.width;
        height = out.height;
    }
}

bool Focused() { return linuxplat::S().focused; }
void Quit() { linuxplat::Quit(); }

HdrState Hdr() {
    linuxplat::HdrInfo h = linuxplat::Hdr();
    return {h.enabled, h.paper_nits, h.peak_nits};
}

}  // namespace app
