// Texture replacement and dumping on Linux: textures/replacement holds images named by a texture's key, and
// textures/dumps gets each covered texture once as PNG or DDS. The pack is listed again when its folder changes.
#include "gpu/texturedumper.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "app/app.h"
#include "core/log.h"
#include "gpu/compiler.h"
#include "linux/image.h"



namespace gpu::texturedumper {

namespace {

namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;

constexpr size_t kKeyDigits = 16;
constexpr uint32_t kMaxSide = 16384;
constexpr uint32_t kDumpDds = 1;

struct Latched {
    bool replacing = false;
    bool dumping = false;
    uint32_t format = 0;
    bool operator==(const Latched&) const = default;
};

struct Pack {
    Latched set;
    uint32_t generation = 1;
    fs::path pack_dir;
    fs::path dump_dir;
    std::unordered_map<uint64_t, fs::path> files;
    Clock::time_point last_scan{};
    std::mutex lock;
    std::unordered_set<uint64_t> dumped;
};

Pack g;

const char* DumpFormatName(DXGI_FORMAT f) {
    switch (f) {
        case DXGI_FORMAT_R8G8B8A8_UNORM: return "RGBA8";
        case DXGI_FORMAT_BC1_UNORM: return "DXT1";
        case DXGI_FORMAT_BC2_UNORM: return "DXT3";
        case DXGI_FORMAT_BC3_UNORM: return "DXT5";
        default: return nullptr;
    }
}

bool Uncompressed(DXGI_FORMAT f) { return f == DXGI_FORMAT_B8G8R8A8_UNORM || f == DXGI_FORMAT_R8G8B8A8_UNORM; }

struct LevelShape {
    uint32_t pitch;
    uint32_t rows;
};

LevelShape Shape(DXGI_FORMAT f, uint32_t w, uint32_t h) {
    uint32_t blocks_x = std::max(1u, (w + 3) / 4);
    uint32_t blocks_y = std::max(1u, (h + 3) / 4);
    switch (f) {
        case DXGI_FORMAT_BC1_UNORM: return {blocks_x * 8, blocks_y};
        case DXGI_FORMAT_BC2_UNORM:
        case DXGI_FORMAT_BC3_UNORM:
        case DXGI_FORMAT_BC7_UNORM: return {blocks_x * 16, blocks_y};
        case DXGI_FORMAT_B8G8R8A8_UNORM:
        case DXGI_FORMAT_R8G8B8A8_UNORM: return {w * 4, h};
        default: return {0, 0};
    }
}

uint32_t FullChain(uint32_t w, uint32_t h) {
    uint32_t n = 1;
    while ((std::max(w, h) >> n) > 0) n++;
    return n;
}

uint64_t KeyInName(const std::string& stem) {
    size_t start = 0;
    while (start < stem.size()) {
        size_t end = std::min(stem.find('_', start), stem.size());
        std::string part = stem.substr(start, end - start);
        if (part.size() == kKeyDigits && part.find_first_not_of("0123456789abcdefABCDEF") == std::string::npos)
            return std::strtoull(part.c_str(), nullptr, 16);
        start = end + 1;
    }
    return 0;
}

std::string DumpName(uint64_t key, const Image& img, const char* extension) {
    char name[96];
    std::snprintf(name, sizeof(name), "%ux%u_%016llx_%s.%s", img.width, img.height,
                  static_cast<unsigned long long>(key), DumpFormatName(img.format), extension);
    return name;
}

// DDS
constexpr uint32_t FourCC(const char (&s)[5]) {
    return uint32_t(uint8_t(s[0])) | uint32_t(uint8_t(s[1])) << 8 | uint32_t(uint8_t(s[2])) << 16 |
           uint32_t(uint8_t(s[3])) << 24;
}
constexpr uint32_t kDdsMagic = FourCC("DDS ");
constexpr size_t kDdsSize = 4, kDdsFlags = 8, kDdsHeight = 12, kDdsWidth = 16, kDdsPitch = 20, kDdsMipCount = 28;
constexpr size_t kDdsPixelSize = 76, kDdsPixelFlags = 80, kDdsFourCC = 84, kDdsBitCount = 88, kDdsRedMask = 92;
constexpr size_t kDdsGreenMask = 96, kDdsBlueMask = 100, kDdsAlphaMask = 104, kDdsCaps = 108;
constexpr size_t kDdsHeaderBytes = 128, kDx10Format = 128, kDx10HeaderBytes = 148;
constexpr uint32_t kDdsHeaderSize = 124, kDdsPixelFormatSize = 32, kDdsdRequired = 0x1007, kDdsdPitch = 0x8;
constexpr uint32_t kDdsdMipCount = 0x20000, kDdsdLinearSize = 0x80000, kDdpfAlphaPixels = 0x1;
constexpr uint32_t kDdpfFourCC = 0x4, kDdpfRgb = 0x40, kCapsComplex = 0x8, kCapsTexture = 0x1000;
constexpr uint32_t kCapsMipmap = 0x400000, kRedOfBgra = 0x00FF0000, kGreenMask = 0x0000FF00;
constexpr uint32_t kBlueOfBgra = 0x000000FF, kRedOfRgba = 0x000000FF, kBlueOfRgba = 0x00FF0000;
constexpr uint32_t kAlphaMask = 0xFF000000;

uint32_t Read32(const std::vector<uint8_t>& b, size_t at) {
    uint32_t v;
    std::memcpy(&v, &b[at], 4);
    return v;
}
void Write32(std::vector<uint8_t>& b, size_t at, uint32_t v) { std::memcpy(&b[at], &v, 4); }

DXGI_FORMAT DdsFormat(const std::vector<uint8_t>& f, size_t& data) {
    data = kDdsHeaderBytes;
    uint32_t flags = Read32(f, kDdsPixelFlags);
    uint32_t cc = Read32(f, kDdsFourCC);
    if (flags & kDdpfFourCC) {
        if (cc == FourCC("DXT1")) return DXGI_FORMAT_BC1_UNORM;
        if (cc == FourCC("DXT3")) return DXGI_FORMAT_BC2_UNORM;
        if (cc == FourCC("DXT5")) return DXGI_FORMAT_BC3_UNORM;
        if (cc != FourCC("DX10") || f.size() < kDx10HeaderBytes) return DXGI_FORMAT_UNKNOWN;
        data = kDx10HeaderBytes;
        auto dx10 = DXGI_FORMAT(Read32(f, kDx10Format));
        return Shape(dx10, 1, 1).pitch ? dx10 : DXGI_FORMAT_UNKNOWN;
    }
    if (!(flags & kDdpfRgb) || Read32(f, kDdsBitCount) != 32) return DXGI_FORMAT_UNKNOWN;
    uint32_t red = Read32(f, kDdsRedMask);
    if (red == kRedOfBgra) return DXGI_FORMAT_B8G8R8A8_UNORM;
    return red == kRedOfRgba ? DXGI_FORMAT_R8G8B8A8_UNORM : DXGI_FORMAT_UNKNOWN;
}

void MakeOpaque(Image& img) {
    for (Level& l : img.levels)
        for (size_t i = 3; i < l.px.size(); i += 4) l.px[i] = 0xFF;
}

bool ReadDds(const fs::path& path, Image& img) {
    std::ifstream in(path, std::ios::binary);
    std::vector<uint8_t> f{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    if (f.size() < kDdsHeaderBytes || Read32(f, 0) != kDdsMagic) return false;
    size_t at = 0;
    img.format = DdsFormat(f, at);
    img.width = Read32(f, kDdsWidth);
    img.height = Read32(f, kDdsHeight);
    if (img.format == DXGI_FORMAT_UNKNOWN || !img.width || !img.height) return false;
    if (img.width > kMaxSide || img.height > kMaxSide) return false;
    uint32_t mips = Read32(f, kDdsFlags) & kDdsdMipCount ? Read32(f, kDdsMipCount) : 1;
    uint32_t levels = std::clamp(mips, 1u, FullChain(img.width, img.height));
    for (uint32_t l = 0; l < levels; l++) {
        LevelShape s = Shape(img.format, std::max(img.width >> l, 1u), std::max(img.height >> l, 1u));
        size_t bytes = size_t(s.pitch) * s.rows;
        if (at + bytes > f.size()) break;
        img.levels.push_back({std::vector<uint8_t>(f.begin() + at, f.begin() + at + bytes), s.pitch});
        at += bytes;
    }
    uint32_t flags = Read32(f, kDdsPixelFlags);
    if (!(flags & kDdpfFourCC) && !(flags & kDdpfAlphaPixels)) MakeOpaque(img);
    return !img.levels.empty();
}

std::vector<uint8_t> DdsHeader(const Image& img) {
    std::vector<uint8_t> h(kDdsHeaderBytes);
    bool bc = !Uncompressed(img.format);
    uint32_t levels = uint32_t(img.levels.size());
    const Level& top = img.levels[0];
    Write32(h, 0, kDdsMagic);
    Write32(h, kDdsSize, kDdsHeaderSize);
    Write32(h, kDdsFlags, kDdsdRequired | kDdsdMipCount | (bc ? kDdsdLinearSize : kDdsdPitch));
    Write32(h, kDdsHeight, img.height);
    Write32(h, kDdsWidth, img.width);
    Write32(h, kDdsPitch, bc ? uint32_t(top.px.size()) : top.pitch);
    Write32(h, kDdsMipCount, levels);
    Write32(h, kDdsPixelSize, kDdsPixelFormatSize);
    Write32(h, kDdsCaps, kCapsTexture | (levels > 1 ? kCapsComplex | kCapsMipmap : 0));
    if (bc) {
        uint32_t cc = FourCC("DXT1");
        if (img.format == DXGI_FORMAT_BC2_UNORM) cc = FourCC("DXT3");
        if (img.format == DXGI_FORMAT_BC3_UNORM) cc = FourCC("DXT5");
        Write32(h, kDdsPixelFlags, kDdpfFourCC);
        Write32(h, kDdsFourCC, cc);
        return h;
    }
    bool rgba = img.format == DXGI_FORMAT_R8G8B8A8_UNORM;
    Write32(h, kDdsPixelFlags, kDdpfRgb | kDdpfAlphaPixels);
    Write32(h, kDdsBitCount, 32);
    Write32(h, kDdsRedMask, rgba ? kRedOfRgba : kRedOfBgra);
    Write32(h, kDdsGreenMask, kGreenMask);
    Write32(h, kDdsBlueMask, rgba ? kBlueOfRgba : kBlueOfBgra);
    Write32(h, kDdsAlphaMask, kAlphaMask);
    return h;
}

void WriteDds(const fs::path& path, const Image& img) {
    std::error_code ec;
    if (fs::exists(path, ec)) return;
    std::ofstream out(path, std::ios::binary);
    std::vector<uint8_t> header = DdsHeader(img);
    out.write(reinterpret_cast<const char*>(header.data()), std::streamsize(header.size()));
    for (const Level& l : img.levels)
        out.write(reinterpret_cast<const char*>(l.px.data()), std::streamsize(l.px.size()));
    if (!out) LOGE("texture dump: %s not written", path.string().c_str());
}

// PNG
bool ReadPng(const fs::path& path, Image& img) {
    std::vector<uint8_t> bgra;
    int w = 0, h = 0;
    if (!linuximage::LoadFile(path, bgra, w, h) || w <= 0 || h <= 0) return false;
    if (w > int(kMaxSide) || h > int(kMaxSide)) return false;
    img.format = DXGI_FORMAT_B8G8R8A8_UNORM;
    img.width = uint32_t(w);
    img.height = uint32_t(h);
    img.levels.push_back({std::move(bgra), uint32_t(w) * 4});
    return true;
}

void WritePng(const fs::path& path, const Image& img) {
    std::error_code ec;
    if (fs::exists(path, ec) || img.levels.empty()) return;
    bool ok = false;
    if (Uncompressed(img.format)) {
        ok = linuximage::SavePng(path, img.levels[0].px.data(), int(img.width), int(img.height));
    } else {
        std::vector<uint8_t> bgra;
        ok = linuximage::DecodeBc(uint32_t(img.format), img.levels[0].px.data(), int(img.width), int(img.height),
                                  bgra) &&
             linuximage::SavePng(path, bgra.data(), int(img.width), int(img.height));
    }
    if (!ok) LOGE("texture dump: %s not written", path.string().c_str());
}

// a level with only level 0 gets a box filtered chain, so a bigger image does not shimmer at a distance
void AverageBox(const Level& src, uint32_t w, uint32_t h, uint32_t x, uint32_t y, uint8_t* out) {
    for (int c = 0; c < 4; c++) {
        uint32_t sum = 0, n = 0;
        for (uint32_t dy = 0; dy < 2; dy++) {
            uint32_t sy = std::min(y * 2 + dy, h - 1);
            for (uint32_t dx = 0; dx < 2; dx++) {
                uint32_t sx = std::min(x * 2 + dx, w - 1);
                sum += src.px[size_t(sy) * src.pitch + sx * 4 + c];
                n++;
            }
        }
        out[c] = uint8_t(sum / n);
    }
}

void AddMipmaps(Image& img) {
    if (img.levels.size() > 1 || !Uncompressed(img.format)) return;
    uint32_t w = img.width, h = img.height;
    while (w > 1 || h > 1) {
        uint32_t half_w = std::max(w / 2, 1u), half_h = std::max(h / 2, 1u);
        Level next{std::vector<uint8_t>(size_t(half_w) * half_h * 4), half_w * 4};
        for (uint32_t y = 0; y < half_h; y++)
            for (uint32_t x = 0; x < half_w; x++)
                AverageBox(img.levels.back(), w, h, x, y, &next.px[size_t(y) * next.pitch + x * 4]);
        img.levels.push_back(std::move(next));
        w = half_w;
        h = half_h;
    }
}

bool Load(uint64_t key, const fs::path& path, Image& out) {
    Image img;
    bool dds = path.extension() == ".dds" || path.extension() == ".DDS";
    bool ok = dds ? ReadDds(path, img) : ReadPng(path, img);
    if (ok && !Uncompressed(img.format) && ((img.width | img.height) & 3)) ok = false;
    if (ok) AddMipmaps(img);
    if (!ok) {
        LOGE("texture pack: %s did not load", path.string().c_str());
        return false;
    }
    out = std::move(img);
    return true;
}

bool LatchSettings() {
    const app::Settings& s = app::Get();
    Latched now{s.custom_textures, s.dump_textures, s.texture_dump_format};
    if (now == g.set) return false;
    g.set = now;
    fs::path root = app::ExeDir() / "textures";
    g.pack_dir = root / "replacement";
    if (now.dumping) {
        g.dump_dir = root / "dumps";
        std::error_code ec;
        fs::create_directories(g.dump_dir, ec);
        fs::create_directories(g.pack_dir, ec);
        LOGR("texture dump: %s into %s", now.format == kDumpDds ? "DDS" : "PNG", g.dump_dir.string().c_str());
    }
    std::lock_guard l(g.lock);
    g.dumped.clear();
    return true;
}

void ListPack() {
    g.files.clear();
    std::error_code ec;
    if (!fs::is_directory(g.pack_dir, ec)) return;
    for (fs::recursive_directory_iterator it(g.pack_dir, ec), end; !ec && it != end; it.increment(ec)) {
        if (!it->is_regular_file()) continue;
        const fs::path& p = it->path();
        std::string ext = p.extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(), [](char c) { return char(std::tolower(c)); });
        if (ext != ".dds" && ext != ".png") continue;
        uint64_t key = KeyInName(p.stem().string());
        if (key) g.files.emplace(key, p);
    }
}

}  // namespace

bool Update() {
    bool changed = LatchSettings();
    bool reloaded = false;
    if (g.set.replacing) {
        Clock::time_point now = Clock::now();
        static Clock::time_point last{};
        if (now - last >= std::chrono::seconds(2)) {
            last = now;
            std::unordered_map<uint64_t, fs::path> before = g.files;
            ListPack();
            reloaded = before != g.files;
            if (reloaded) LOGR("texture pack: %zu images in %s", g.files.size(), g.pack_dir.string().c_str());
        }
    }
    if (changed || reloaded) g.generation++;
    return reloaded;
}

uint32_t Generation() { return g.generation; }
bool Replacing() { return g.set.replacing && !g.files.empty(); }

bool Covers(const xenos::TextureFetch& t, DXGI_FORMAT host) {
    if (!Replacing() && !g.set.dumping) return false;
    return t.dimension == xenos::Dimension::D2 && t.depth == 1 && DumpFormatName(host);
}

uint64_t Key(const xenos::TextureFetch& t, const Level& top) {
    uint32_t shape[] = {uint32_t(t.format), t.width, t.height};
    uint64_t key = Hash64(top.px.data(), top.px.size(), Hash64(shape, sizeof(shape)));
    return key ? key : 1;
}

bool WantsDump(uint64_t key) {
    if (!g.set.dumping || g.files.count(key)) return false;
    std::lock_guard l(g.lock);
    return !g.dumped.count(key);
}

void Dump(uint64_t key, Image img) {
    {
        std::lock_guard l(g.lock);
        if (!g.dumped.insert(key).second) return;
    }
    bool dds = g.set.format == kDumpDds;
    fs::path path = g.dump_dir / DumpName(key, img, dds ? "dds" : "png");
    if (dds) WriteDds(path, img);
    else WritePng(path, img);
}

Lookup Take(uint64_t key, Image& out) {
    if (!g.set.replacing) return Lookup::None;
    auto it = g.files.find(key);
    if (it == g.files.end()) return Lookup::None;
    return Load(key, it->second, out) ? Lookup::Ready : Lookup::None;
}

}  // namespace gpu::texturedumper
