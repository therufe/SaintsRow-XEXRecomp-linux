#include "linux/image.h"

#include <algorithm>
#include <cstring>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_ONLY_BMP
#define STBI_NO_STDIO
#include <stb_image.h>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

#define BCDEC_IMPLEMENTATION
#include <bcdec.h>

#include <dxgiformat.h>

namespace linuximage {

namespace {

void ToBgra(std::vector<uint8_t>& pixels) {
    for (size_t i = 0; i + 3 < pixels.size(); i += 4) std::swap(pixels[i], pixels[i + 2]);
}

}  // namespace

bool LoadMemory(const void* data, size_t size, std::vector<uint8_t>& bgra, int& width, int& height) {
    int w = 0, h = 0, channels = 0;
    if (!data || !size) return false;
    stbi_uc* pixels = stbi_load_from_memory(static_cast<const stbi_uc*>(data), int(size), &w, &h, &channels, 4);
    if (!pixels) return false;
    bgra.assign(pixels, pixels + size_t(w) * h * 4);
    stbi_image_free(pixels);
    ToBgra(bgra);
    width = w;
    height = h;
    return true;
}

bool LoadFile(const std::filesystem::path& path, std::vector<uint8_t>& bgra, int& width, int& height) {
    std::FILE* file = std::fopen(path.string().c_str(), "rb");
    if (!file) return false;
    std::vector<uint8_t> data;
    std::fseek(file, 0, SEEK_END);
    long size = std::ftell(file);
    std::fseek(file, 0, SEEK_SET);
    if (size > 0) {
        data.resize(size_t(size));
        if (std::fread(data.data(), 1, data.size(), file) != data.size()) data.clear();
    }
    std::fclose(file);
    return LoadMemory(data.data(), data.size(), bgra, width, height);
}

bool SavePngRgba(const std::filesystem::path& path, const uint8_t* rgba, int width, int height) {
    return stbi_write_png(path.string().c_str(), width, height, 4, rgba, width * 4) != 0;
}

bool DecodeBc(uint32_t format, const uint8_t* blocks, int width, int height, std::vector<uint8_t>& bgra) {
    int block_bytes = 0;
    void (*decode)(const void*, void*, int) = nullptr;
    switch (DXGI_FORMAT(format)) {
        case DXGI_FORMAT_BC1_UNORM:
            block_bytes = 8;
            decode = bcdec_bc1;
            break;
        case DXGI_FORMAT_BC2_UNORM:
            block_bytes = 16;
            decode = bcdec_bc2;
            break;
        case DXGI_FORMAT_BC3_UNORM:
            block_bytes = 16;
            decode = bcdec_bc3;
            break;
        case DXGI_FORMAT_BC7_UNORM:
            block_bytes = 16;
            decode = bcdec_bc7;
            break;
        default: return false;
    }
    if (!blocks || width <= 0 || height <= 0) return false;
    std::vector<uint8_t> rgba(size_t(width) * height * 4);
    int pitch = width * 4;
    int blocks_x = (width + 3) / 4;
    for (int by = 0; by < (height + 3) / 4; by++) {
        for (int bx = 0; bx < blocks_x; bx++) {
            size_t at = size_t(by * blocks_x + bx) * size_t(block_bytes);
            decode(blocks + at, rgba.data() + size_t(by * 4) * pitch + size_t(bx) * 16, pitch);
        }
    }
    bgra = std::move(rgba);
    ToBgra(bgra);
    return true;
}

bool LoadDds(const std::filesystem::path& path, std::vector<uint8_t>& bgra, int& width, int& height) {
    std::FILE* file = std::fopen(path.string().c_str(), "rb");
    if (!file) return false;
    std::vector<uint8_t> data;
    std::fseek(file, 0, SEEK_END);
    long size = std::ftell(file);
    std::fseek(file, 0, SEEK_SET);
    if (size > 0) {
        data.resize(size_t(size));
        if (std::fread(data.data(), 1, data.size(), file) != data.size()) data.clear();
    }
    std::fclose(file);
    if (data.size() < 128 || std::memcmp(data.data(), "DDS ", 4) != 0) return false;
    auto u32 = [&](size_t at) {
        uint32_t v;
        std::memcpy(&v, data.data() + at, 4);
        return v;
    };
    width = int(u32(16));
    height = int(u32(12));
    if (width <= 0 || height <= 0) return false;
    uint32_t flags = u32(80);
    size_t at = 128;
    uint32_t fourcc = u32(84);
    constexpr uint32_t kFourCC = [](const char (&s)[5]) {
        return uint32_t(uint8_t(s[0])) | uint32_t(uint8_t(s[1])) << 8 | uint32_t(uint8_t(s[2])) << 16 |
               uint32_t(uint8_t(s[3])) << 24;
    }("DDS ");
    (void)kFourCC;
    auto cc = [](const char (&s)[5]) {
        return uint32_t(uint8_t(s[0])) | uint32_t(uint8_t(s[1])) << 8 | uint32_t(uint8_t(s[2])) << 16 |
               uint32_t(uint8_t(s[3])) << 24;
    };
    if (flags & 0x4) {  // DDPF_FOURCC
        if (fourcc == cc("DXT1")) return DecodeBc(DXGI_FORMAT_BC1_UNORM, data.data() + at, width, height, bgra);
        if (fourcc == cc("DXT3")) return DecodeBc(DXGI_FORMAT_BC2_UNORM, data.data() + at, width, height, bgra);
        if (fourcc == cc("DXT5")) return DecodeBc(DXGI_FORMAT_BC3_UNORM, data.data() + at, width, height, bgra);
        if (fourcc == cc("DX10") && data.size() >= 148) {
            at = 148;
            return DecodeBc(u32(128), data.data() + at, width, height, bgra);
        }
        return false;
    }
    if (!(flags & 0x40) || u32(88) != 32) return false;
    size_t bytes = size_t(width) * height * 4;
    if (at + bytes > data.size()) return false;
    bgra.assign(data.begin() + at, data.begin() + at + bytes);
    if (u32(92) == 0x000000FF) ToBgra(bgra);  // RGBA masks
    return true;
}

bool SavePng(const std::filesystem::path& path, const uint8_t* bgra, int width, int height) {
    std::vector<uint8_t> rgba(size_t(width) * height * 4);
    std::memcpy(rgba.data(), bgra, rgba.size());
    ToBgra(rgba);
    return SavePngRgba(path, rgba.data(), width, height);
}

}  // namespace linuximage
