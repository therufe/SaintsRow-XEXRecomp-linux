// HLSL to SPIR-V through libdxcompiler.so, with an in-memory cache and a small build pool. Direct3D's DXIL and DXBC
// targets are not built on Linux.
#include "gpu/compiler.h"

#include <dxc/dxcapi.h>

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

#include "app/app.h"
#include "core/log.h"
#include "linux/compat/wrl/client.h"

namespace gpu {

namespace {

using Microsoft::WRL::ComPtr;

constexpr uint64_t kCacheVersion = 1;

std::mutex g_lock;
std::unordered_map<uint64_t, std::vector<uint8_t>> g_cache;  // by HlslKey.key
std::unordered_map<uint64_t, uint64_t> g_checks;            // key to the HLSL's check
bool g_opened = false;
FILE* g_file = nullptr;

// cache/shaders_spirv_linux.bin: header, then a record and its SPIR-V per shader. Another process may append too;
// a cut off tail is dropped at the next start.
constexpr uint32_t kFileMagic = 0x5650534C;  // 'LSPV'
struct FileHeader {
    uint32_t magic;
    uint32_t version;
};
struct Record {
    uint64_t key;
    uint64_t check;
    uint32_t size;
    uint32_t sum;
};
constexpr uint64_t kMaxFile = 2ull << 30;

void OpenLocked() {
    if (g_opened) return;
    g_opened = true;
    std::filesystem::path path = app::ExeDir() / "cache" / "shaders_spirv_linux.bin";
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    std::vector<uint8_t> data;
    {
        std::ifstream f(path, std::ios::binary);
        if (f) data.assign(std::istreambuf_iterator<char>(f), {});
    }
    size_t good = 0;
    FileHeader want{kFileMagic, uint32_t(kCacheVersion)};
    if (data.size() >= sizeof(want) && std::memcmp(data.data(), &want, sizeof(want)) == 0) {
        good = sizeof(want);
        while (data.size() - good >= sizeof(Record)) {
            Record r;
            std::memcpy(&r, data.data() + good, sizeof(r));
            size_t at = good + sizeof(r);
            if (r.size > data.size() - at || uint32_t(Hash64(data.data() + at, r.size)) != r.sum) break;
            g_checks[r.key] = r.check;
            g_cache[r.key].assign(data.begin() + at, data.begin() + at + r.size);
            good = at + r.size;
        }
    }
    // drop a damaged or older tail, then append from its end
    if (good != data.size() || !good) {
        std::ofstream f(path, std::ios::binary | std::ios::trunc);
        FileHeader h{kFileMagic, uint32_t(kCacheVersion)};
        f.write(reinterpret_cast<const char*>(&h), sizeof(h));
        good = sizeof(h);
        if (data.size() < good) {
            g_cache.clear();
            g_checks.clear();
        }
    }
    g_file = std::fopen(path.c_str(), "ab");
    LOGR("shader cache: %zu shaders, %.1f MB", g_cache.size(), good / 1048576.0);
}

void AddLocked(uint64_t key, uint64_t check, const std::vector<uint8_t>& code) {
    g_checks[key] = check;
    g_cache[key] = code;
    if (!g_file) return;
    Record r{key, check, uint32_t(code.size()), uint32_t(Hash64(code.data(), code.size()))};
    std::fwrite(&r, 1, sizeof(r), g_file);
    std::fwrite(code.data(), 1, code.size(), g_file);
    std::fflush(g_file);
}

// one compiler per thread: a DXC compiler is not safe to share
IDxcCompiler3* Compiler() {
    thread_local ComPtr<IDxcCompiler3> compiler;
    if (!compiler) {
        if (FAILED(DxcCreateInstance(CLSID_DxcCompiler, IID_PPV_ARGS(compiler.GetAddressOf())))) {
            LOGE("shader compiler: libdxcompiler.so could not be started");
            return nullptr;
        }
    }
    return compiler.Get();
}

std::vector<const wchar_t*> SpirvArgs(const wchar_t* profile, std::wstring& pass_t, std::wstring& pass_s,
                                     std::wstring& pass_u, std::wstring& stage_s) {
    pass_t = std::to_wstring(kSpirvPassTexture);
    pass_s = std::to_wstring(kSpirvPassSampler);
    pass_u = std::to_wstring(kSpirvPassStorage);
    stage_s = std::to_wstring(kSpirvSamplerBinding);
    return {L"-spirv", L"-E", L"main", L"-T", profile, L"-HV", L"2021", L"-O3",
            L"-fspv-target-env=vulkan1.3", L"-fvk-use-dx-layout", L"-fvk-use-dx-position-w",
            L"-fvk-t-shift", pass_t.c_str(), L"0", L"-fvk-s-shift", pass_s.c_str(), L"0",
            L"-fvk-u-shift", pass_u.c_str(), L"0", L"-fvk-s-shift", stage_s.c_str(), L"1",
            L"-fvk-s-shift", stage_s.c_str(), L"2", L"-fvk-s-shift", stage_s.c_str(), L"3"};
}

bool CompileSpirv(const std::string& hlsl, const wchar_t* profile, std::vector<uint8_t>& spirv) {
    IDxcCompiler3* compiler = Compiler();
    if (!compiler) return false;
    DxcBuffer src{hlsl.data(), hlsl.size(), DXC_CP_UTF8};
    std::wstring pass_t, pass_s, pass_u, stage_s;
    std::vector<const wchar_t*> args = SpirvArgs(profile, pass_t, pass_s, pass_u, stage_s);
    ComPtr<IDxcResult> result;
    if (FAILED(compiler->Compile(&src, args.data(), UINT32(args.size()), nullptr, IID_PPV_ARGS(result.GetAddressOf())))) return false;
    HRESULT status = E_FAIL;
    result->GetStatus(&status);
    if (FAILED(status)) {
        ComPtr<IDxcBlobUtf8> err;
        result->GetOutput(DXC_OUT_ERRORS, IID_PPV_ARGS(err.GetAddressOf()), nullptr);
        LOGE("shader compile failed: %s", err && err->GetStringLength() ? err->GetStringPointer() : "?");
        return false;
    }
    ComPtr<IDxcBlob> obj;
    result->GetOutput(DXC_OUT_OBJECT, IID_PPV_ARGS(obj.GetAddressOf()), nullptr);
    if (!obj) return false;
    auto* p = static_cast<const uint8_t*>(obj->GetBufferPointer());
    spirv.assign(p, p + obj->GetBufferSize());
    return true;
}

// one queue; shader builds and pipeline builds share it
struct Pool {
    std::mutex lock;
    std::condition_variable wake;
    std::deque<std::function<void()>> jobs;
    bool started = false;
};

Pool& P() {
    static Pool* p = new Pool;
    return *p;
}

void Worker() {
    for (;;) {
        std::function<void()> job;
        {
            std::unique_lock lock(P().lock);
            P().wake.wait(lock, [] { return !P().jobs.empty(); });
            job = std::move(P().jobs.front());
            P().jobs.pop_front();
        }
        job();
    }
}

}  // namespace

uint64_t Hash64(const void* data, size_t n, uint64_t seed) {
    const uint8_t* p = static_cast<const uint8_t*>(data);
    uint64_t h = seed ^ 0xcbf29ce484222325ull;
    for (size_t i = 0; i < n; i++) h = (h ^ p[i]) * 0x100000001b3ull;
    return h;
}

bool CompileHlsl(const std::string& hlsl, const wchar_t* profile, std::vector<uint8_t>& code, ShaderTarget target) {
    if (target != ShaderTarget::Spirv) {
        LOGE("shader compiler: only SPIR-V is built on Linux");
        return false;
    }
    HlslKey k = KeyHlsl(hlsl, profile);
    if (FindDxil(k, code, target)) return true;
    if (!CompileSpirv(hlsl, profile, code)) return false;
    {
        std::lock_guard lock(g_lock);
        AddLocked(k.key, k.check, code);
    }
    return true;
}

bool FindHlsl(const std::string& hlsl, const wchar_t* profile, std::vector<uint8_t>& code, ShaderTarget target) {
    return FindDxil(KeyHlsl(hlsl, profile), code, target);
}

HlslKey KeyHlsl(const std::string& hlsl, const wchar_t* profile) {
    uint64_t key = Hash64(hlsl.data(), hlsl.size(), kCacheVersion);
    return {Hash64(profile, wcslen(profile) * sizeof(wchar_t), key), Hash64(hlsl.data(), hlsl.size(), 0x5EC0D0C4EC4ull)};
}

bool FindDxil(const HlslKey& k, std::vector<uint8_t>& code, ShaderTarget) {
    std::lock_guard lock(g_lock);
    OpenLocked();
    auto it = g_cache.find(k.key);
    auto check = g_checks.find(k.key);
    if (it == g_cache.end() || check == g_checks.end() || check->second != k.check) return false;
    code = it->second;
    return true;
}

void Post(std::function<void()> job, bool first) {
    {
        std::lock_guard lock(P().lock);
        if (first) P().jobs.push_front(std::move(job));
        else P().jobs.push_back(std::move(job));
        if (!P().started) {
            P().started = true;
            unsigned n = std::max(2u, std::min(8u, std::thread::hardware_concurrency()));
            for (unsigned i = 0; i < n; i++) std::thread(Worker).detach();
        }
    }
    P().wake.notify_one();
}

void Want(Wanted& wanted) { wanted.fetch_add(1, std::memory_order_relaxed); }
void PostShader(std::function<void()> job, const Wanted&, bool later) { Post(std::move(job), !later); }
void BoostBuilds(uint32_t) {}

}  // namespace gpu
