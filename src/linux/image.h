#pragma once
// PNG/JPEG images for the Linux host: the game's cursors, achievement pictures and texture packs.
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <vector>

namespace linuximage {

// top-down BGRA bytes, as the game's textures hold them
bool LoadMemory(const void* data, size_t size, std::vector<uint8_t>& bgra, int& width, int& height);
bool LoadFile(const std::filesystem::path& path, std::vector<uint8_t>& bgra, int& width, int& height);
bool SavePng(const std::filesystem::path& path, const uint8_t* bgra, int width, int height);

// a DDS file's top level, uncompressed or BC1/BC2/BC3/BC7, as top-down BGRA
bool LoadDds(const std::filesystem::path& path, std::vector<uint8_t>& bgra, int& width, int& height);
// blocks of a BC texture (DXGI_FORMAT_* 71/74/77/98) into top-down BGRA
bool DecodeBc(uint32_t dxgiFormat, const uint8_t* blocks, int width, int height, std::vector<uint8_t>& bgra);
bool SavePngRgba(const std::filesystem::path& path, const uint8_t* rgba, int width, int height);

}  // namespace linuximage
