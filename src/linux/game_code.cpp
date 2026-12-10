// The player's game code: a release carries none of it. On the first start xex_recomp translates the XEX in the
// game files to C++ and the C++ compiler links it into SaintsRow.so beside the executable, which dispatch::Load
// loads. Objects are not kept between builds yet: a finished .so is stamped with its XEX, config and title update.
#include <SDL3/SDL.h>

#include <cerrno>
#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "app/app.h"
#include "core/log.h"
#include "cpu/dispatch.h"
#include "image_symbols.h"

#ifndef XEX_RUNTIME_CODE
namespace app {
// the game code is linked into this build
bool PrepareGameCode(const GameFiles&) { return true; }
}  // namespace app
#else

namespace app {

namespace {

namespace fs = std::filesystem;

std::string XexName(const GameFiles& game) {
    std::string name = IMAGE_XEX;
    if (game.config) {
        for (const Release& r : kGame.releases)
            if (r.config && std::string(r.config) == game.config) name = r.xex;
    }
    return name;
}

std::string ReadFile(const fs::path& path) {
    std::ifstream f(path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

bool WriteFile(const fs::path& path, const void* data, size_t size) {
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    f.write(static_cast<const char*>(data), std::streamsize(size));
    return bool(f);
}

// a compiler on this PC: CXX, the one that built this executable, clang++ else g++
std::string FindCompiler() {
    std::vector<std::string> candidates;
    if (const char* env = std::getenv("CXX")) candidates.push_back(env);
#ifdef SAINTSROW_CXX
    candidates.push_back(SAINTSROW_CXX);
#endif
    candidates.push_back("clang++");
    candidates.push_back("g++");
    candidates.push_back("c++");
    for (const std::string& candidate : candidates) {
        if (candidate.find('/') != std::string::npos) {
            if (access(candidate.c_str(), X_OK) == 0) return candidate;
            continue;
        }
        const char* path = std::getenv("PATH");
        std::string dirs = path ? path : "/usr/bin:/bin";
        size_t start = 0;
        while (start <= dirs.size()) {
            size_t end = std::min(dirs.find(':', start), dirs.size());
            fs::path full = fs::path(dirs.substr(start, end - start)) / candidate;
            if (access(full.c_str(), X_OK) == 0) return full.string();
            start = end + 1;
        }
    }
    return {};
}

int Run(const std::vector<std::string>& argv, const fs::path& log, bool append = false) {
    pid_t pid = fork();
    if (pid < 0) return -1;
    if (pid == 0) {
        int fd = open(log.c_str(), O_CREAT | O_WRONLY | (append ? O_APPEND : O_TRUNC), 0644);
        if (fd >= 0) {
            dup2(fd, 1);
            dup2(fd, 2);
            close(fd);
        }
        std::vector<char*> args;
        for (const std::string& a : argv) args.push_back(const_cast<char*>(a.c_str()));
        args.push_back(nullptr);
        execv(args[0], args.data());
        _exit(127);
    }
    int status = 0;
    while (waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR) return -1;
    }
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

// The first start's window: stage, progress bar and counts drawn with SDL's built-in debug text, no extra fonts.
struct ProgressUi {
    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    std::string stage;
    size_t done = 0;
    size_t total = 0;
    bool cancellable = false;
    bool cancelled = false;

    ProgressUi() {
        const app::WindowColours& c = kGame.compiler_colours;
        background = c.background ? c.background : 0xFF100B09;
        text = c.text ? c.text : 0xFFCECECE;
        dim = c.dim ? c.dim : 0xFF5C5A59;
        bar_empty = c.bar_empty ? c.bar_empty : 0xFF342A0F;
        bar_full = c.bar_full ? c.bar_full : 0xFF9C7D2C;
        window = SDL_CreateWindow("Saints Row - building the game's code", 720, 240, 0);
        if (!window) return;
        renderer = SDL_CreateRenderer(window, nullptr);
        if (renderer) {
            SDL_SetRenderScale(renderer, 2.0f, 2.0f);  // 360x120 logical pixels
        } else if (SDL_Surface* surface = SDL_GetWindowSurface(window)) {
            SDL_FillSurfaceRect(surface, nullptr, SDL_MapSurfaceRGBA(surface, 10, 11, 10, 255));
            SDL_UpdateWindowSurface(window);
        }
        SDL_ShowWindow(window);
    }

    ~ProgressUi() {
        if (renderer) SDL_DestroyRenderer(renderer);
        if (window) SDL_DestroyWindow(window);
    }

    void Set(const char* what, size_t completed = 0, size_t count = 0) {
        stage = what;
        done = completed;
        total = count;
        Draw();
    }

    void Draw() {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_EVENT_QUIT || e.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
                if (cancellable) cancelled = true;
            }
        }
        if (!renderer) return;
        SDL_SetRenderDrawColor(renderer, uint8_t(background >> 16), uint8_t(background >> 8), uint8_t(background), 255);
        SDL_RenderClear(renderer);
        RGB(text);
        SDL_RenderDebugText(renderer, 12, 10, "SAINTS ROW - XEX RECOMP");
        RGB(dim);
        SDL_RenderDebugText(renderer, 12, 26, stage.c_str());
        if (total) {
            float fraction = float(done) / float(total);
            float width = 336.0f * fraction;
            RGB(bar_empty);
            SDL_FRect empty{12, 82, 336, 10};
            SDL_RenderFillRect(renderer, &empty);
            RGB(bar_full);
            SDL_FRect filled{12, 82, width, 10};
            SDL_RenderFillRect(renderer, &filled);
            RGB(text);
            char count[64];
            std::snprintf(count, sizeof(count), "%zu / %zu  (%d%%)", done, total, int(fraction * 100.0f));
            SDL_RenderDebugText(renderer, 12, 66, count);
        }
        RGB(dim);
        SDL_RenderDebugText(renderer, 12, 100, cancellable ? "PLEASE WAIT - CLOSE THIS WINDOW TO CANCEL"
                                                           : "PLEASE WAIT");
        SDL_RenderPresent(renderer);
        SDL_PumpEvents();
    }

private:
    uint32_t background = 0, text = 0, dim = 0, bar_empty = 0, bar_full = 0;
    void RGB(uint32_t argb) {
        SDL_SetRenderDrawColor(renderer, uint8_t(argb >> 16), uint8_t(argb >> 8), uint8_t(argb), 255);
    }
};

void Fail(SDL_Window* window, const std::string& message, const fs::path& log) {
    std::string text = message + "\nSee " + log.string();
    LOGE("%s", text.c_str());
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Saints Row - game code", text.c_str(), window);
}

}  // namespace

bool PrepareGameCode(const GameFiles& game) {
    fs::path root = ExeDir();
    fs::path compiler_dir = root / "compiler";
    fs::path cache = root / "cache";
    std::string xex_name = XexName(game);
    std::string image = Sha1(game.xex) + "|" + (game.config ? game.config : "game.toml") + "|" +
                        (game.update.empty() ? std::string() : Sha1(game.update));
    fs::path so = root / (std::string(kGame.images.front().second) + ".so");
    fs::path stamp = cache / (so.filename().string() + ".stamp");
    std::error_code ec;
    if (fs::exists(so, ec) && ReadFile(stamp) == image) {
        if (dispatch::Load(so)) return true;
        LOGE("game code: %s could not be loaded, building it again", so.string().c_str());
    }

    fs::path log = cache / "game_code.log";
    fs::create_directories(cache, ec);
    fs::path tool = compiler_dir / "xex_recomp";
    if (access(tool.c_str(), X_OK) != 0) {
        Fail(nullptr, "The compiler folder is missing " + tool.string() + ".", log);
        return false;
    }
    std::string cxx = FindCompiler();
    if (cxx.empty()) {
        Fail(nullptr, "No C++ compiler was found. Install clang or g++ (or set CXX).", log);
        return false;
    }
    LOGR("game code: %s from %s with %s", so.filename().string().c_str(), xex_name.c_str(), cxx.c_str());
    ProgressUi progress;
    progress.cancellable = true;
    progress.Set("TRANSLATING THE GAME'S XEX");

    fs::path code = cache / "code";
    fs::path objects = cache / "objects";
    std::filesystem::remove_all(code, ec);
    std::filesystem::remove_all(objects, ec);
    fs::create_directories(code, ec);
    fs::create_directories(objects, ec);
    fs::path input = cache / "game_input.xex";
    if (!WriteFile(input, game.xex.data(), game.xex.size())) {
        Fail(progress.window, "The game's XEX could not be written beside the executable.", log);
        return false;
    }
    std::vector<std::string> translate = {tool.string(),
                                          (compiler_dir / "config" / (game.config ? game.config : "game.toml")).string(),
                                          input.string(), code.string(), "--xdk", (compiler_dir / "xdk").string()};
    if (!game.update.empty()) {
        fs::path update = cache / "game_update.pkg";
        WriteFile(update, game.update.data(), game.update.size());
        translate.insert(translate.end(), {"--update", update.string()});
    }
    if (Run(translate, log) != 0) {
        Fail(progress.window, "The game's code could not be translated. Is the XEX the one this build was made for?", log);
        return false;
    }

    std::vector<fs::path> sources;
    for (const fs::directory_entry& entry : fs::directory_iterator(code, ec)) {
        std::string name = entry.path().filename().string();
        bool code_file = name.rfind("ppc_recomp.", 0) == 0 || name == "ppc_func_mapping.cpp";
        if (entry.is_regular_file() && code_file && entry.path().extension() == ".cpp") sources.push_back(entry.path());
    }
    std::sort(sources.begin(), sources.end());
    if (sources.empty()) {
        Fail(progress.window, "The translator wrote no code.", log);
        return false;
    }

    const char* cflags[] = {"-std=c++20", "-O2", "-march=native", "-ffp-contract=off", "-fno-math-errno",
                            "-fno-strict-aliasing", "-w", "-fPIC", "-DNDEBUG", "-DPPC_RUNTIME_CODE"};
    std::string include = (compiler_dir / "include").string();
    std::mutex lock;
    std::condition_variable wake;
    size_t done = 0;
    std::atomic<bool> failed{false};
    std::atomic<size_t> next{0};
    std::atomic<bool> cancel{false};
    auto worker = [&] {
        for (;;) {
            size_t i = next.fetch_add(1);
            if (i >= sources.size() || failed || cancel) return;
            std::vector<std::string> args = {cxx};
            for (const char* f : cflags) args.push_back(f);
            args.insert(args.end(), {"-I", include, "-I", code.string(), "-c", sources[i].string(), "-o",
                                     (objects / (sources[i].stem().string() + ".o")).string()});
            if (Run(args, log, true) != 0) failed = true;
            {
                std::lock_guard guard(lock);
                done++;
            }
            wake.notify_one();
        }
    };
    unsigned jobs = std::max(1u, std::min(16u, std::thread::hardware_concurrency()));
    std::vector<std::thread> pool;
    for (unsigned i = 0; i < jobs; i++) pool.emplace_back(worker);
    {
        std::unique_lock guard(lock);
        size_t shown = size_t(-1);
        while (done < sources.size() && !failed && !progress.cancelled) {
            if (done != shown) {
                shown = done;
                guard.unlock();
                progress.Set("COMPILING THE GAME'S CODE", done, sources.size());
                guard.lock();
            }
            wake.wait_for(guard, std::chrono::milliseconds(100));
        }
        if (progress.cancelled) cancel = true;
    }
    if (progress.cancelled) wake.notify_all();
    for (std::thread& t : pool) t.join();
    if (progress.cancelled) {
        LOGR("game code: cancelled");
        return false;
    }
    if (failed) {
        Fail(progress.window, "Compiling the game's code failed.", log);
        return false;
    }

    std::vector<std::string> link = {cxx, "-shared", "-o", so.string()};
    for (const fs::directory_entry& o : fs::directory_iterator(objects, ec)) link.push_back(o.path().string());
    link.push_back("-lm");
    progress.Set("LINKING THE GAME'S CODE");
    if (Run(link, log, true) != 0) {
        Fail(progress.window, "Linking the game's code failed.", log);
        return false;
    }
    WriteFile(stamp, image.data(), image.size());
    progress.Set("STARTING SAINTS ROW");
    LOGR("game code: built %s", so.string().c_str());
    if (!dispatch::Load(so)) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Saints Row - game code",
                                 "The built game code could not be loaded, see the log.", nullptr);
        return false;
    }
    // the sources and objects are only needed for the build; the .so and its stamp remain
    std::filesystem::remove_all(code, ec);
    std::filesystem::remove_all(objects, ec);
    std::filesystem::remove(input, ec);
    return true;
}

}  // namespace app
#endif
