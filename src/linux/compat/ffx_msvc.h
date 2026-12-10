#pragma once
// The Microsoft C runtime helpers AMD's FidelityFX API sources use, for the Linux build: the SDK is written for
// MSVC even on Vulkan, and these names are its only Windows dependency outside the backends.
#include <cerrno>
#include <cstdint>
#include <cstdarg>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <locale>
#include <codecvt>
#include <string>
#include <cmath>

typedef uint64_t UINT64;
typedef uint32_t UINT32;
typedef unsigned int UINT;
typedef int INT;
#define UNREFERENCED_PARAMETER(x) ((void)(x))
using std::log2;
using std::exp2;

#define _TRUNCATE (static_cast<size_t>(-1))
#define _countof(a) (sizeof(a) / sizeof((a)[0]))
inline int strcpy_s(char* dst, size_t size, const char* src) {
    if (!dst || !src) return EINVAL;
    size_t len = std::strlen(src);
    if (len >= size) {
        if (size) dst[0] = '\0';
        return ERANGE;
    }
    std::memcpy(dst, src, len + 1);
    return 0;
}

inline int strncpy_s(char* dst, size_t size, const char* src, size_t count) {
    if (!dst || !src) return EINVAL;
    size_t len = std::strlen(src);
    if (count != _TRUNCATE && count < len) len = count;
    if (len >= size) {
        if (size) {
            std::memcpy(dst, src, size - 1);
            dst[size - 1] = '\0';
        }
        return 0;
    }
    std::memcpy(dst, src, len);
    dst[len] = '\0';
    return 0;
}

inline int wcscpy_s(wchar_t* dst, size_t size, const wchar_t* src) {
    if (!dst || !src) return EINVAL;
    size_t len = std::wcslen(src);
    if (len >= size) {
        if (size) dst[0] = L'\0';
        return ERANGE;
    }
    std::wmemcpy(dst, src, len + 1);
    return 0;
}

inline int swprintf_s(wchar_t* dst, size_t size, const wchar_t* format, ...) {
    if (!dst || !format || !size) return -1;
    va_list args;
    va_start(args, format);
    int result = std::vswprintf(dst, size, format, args);
    va_end(args);
    return result;
}

// the array forms MSVC deduces a size for
template <size_t N>
inline int wcscpy_s(wchar_t (&dst)[N], const wchar_t* src) {
    return wcscpy_s(dst, N, src);
}
template <size_t N>
inline int strcpy_s(char (&dst)[N], const char* src) {
    return strcpy_s(dst, N, src);
}

inline int wcstombs_s(size_t* retval, char* dst, size_t dstSize, const wchar_t* src, size_t maxCount) {
    if (!dst || !dstSize) return EINVAL;
    size_t limit = maxCount < dstSize ? maxCount : dstSize;
    size_t count = std::wcstombs(dst, src, limit - 1);
    if (count == static_cast<size_t>(-1)) {
        dst[0] = '\0';
        if (retval) *retval = 0;
        return EILSEQ;
    }
    dst[count] = '\0';
    if (retval) *retval = count;
    return 0;
}
