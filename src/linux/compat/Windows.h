#pragma once
// The Win32 threading, event and timing names AMD's Vulkan frame generation uses, on POSIX. The rest of the Linux
// port uses SDL; this is only what the FidelityFX sources include.
#include <cstdint>
#include <cstring>
#include <ctime>
#include <condition_variable>
#include <mutex>
#include <pthread.h>
#include <unistd.h>

typedef int BOOL;
typedef uint32_t DWORD;
typedef int32_t LONG;
typedef uintptr_t SIZE_T;
typedef void* LPVOID;
typedef void* HANDLE;
typedef DWORD* LPDWORD;
typedef uint64_t ULONGLONG;
#ifndef TRUE
#define TRUE 1
#endif
#ifndef FALSE
#define FALSE 0
#endif
#define INFINITE 0xFFFFFFFFu
#define WAIT_OBJECT_0 0u
#define WAIT_TIMEOUT 258u
#define THREAD_PRIORITY_HIGHEST 2
#define TEXT(x) L##x
#define __stdcall
#define WINAPI __stdcall

typedef union _LARGE_INTEGER {
    struct {
        DWORD LowPart;
        LONG HighPart;
    };
    long long QuadPart;
} LARGE_INTEGER, *PLARGE_INTEGER;

struct CRITICAL_SECTION {
    pthread_mutex_t mutex;
};

inline void InitializeCriticalSection(CRITICAL_SECTION* cs) {
    pthread_mutexattr_t attr;
    pthread_mutexattr_init(&attr);
    pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init(&cs->mutex, &attr);
    pthread_mutexattr_destroy(&attr);
}
inline void EnterCriticalSection(CRITICAL_SECTION* cs) { pthread_mutex_lock(&cs->mutex); }
inline void LeaveCriticalSection(CRITICAL_SECTION* cs) { pthread_mutex_unlock(&cs->mutex); }
inline void DeleteCriticalSection(CRITICAL_SECTION* cs) { pthread_mutex_destroy(&cs->mutex); }

// one handle for events and threads, as the FidelityFX swap chain waits on both
struct FfxWaitable {
    std::mutex lock;
    std::condition_variable wake;
    bool set = false;
    bool manual = false;
    bool is_thread = false;
    bool joined = false;
    pthread_t thread{};
};

inline HANDLE CreateEvent(void*, BOOL manual, BOOL initial, const wchar_t*) {
    auto* h = new FfxWaitable;
    h->manual = manual != 0;
    h->set = initial != 0;
    return h;
}
inline BOOL SetEvent(HANDLE handle) {
    auto* h = static_cast<FfxWaitable*>(handle);
    if (!h) return FALSE;
    {
        std::lock_guard lock(h->lock);
        h->set = true;
    }
    if (h->manual) h->wake.notify_all();
    else h->wake.notify_one();
    return TRUE;
}
inline BOOL ResetEvent(HANDLE handle) {
    auto* h = static_cast<FfxWaitable*>(handle);
    if (!h) return FALSE;
    std::lock_guard lock(h->lock);
    h->set = false;
    return TRUE;
}
inline DWORD WaitForSingleObject(HANDLE handle, DWORD ms) {
    auto* h = static_cast<FfxWaitable*>(handle);
    if (!h) return WAIT_OBJECT_0;
    if (h->is_thread) {
        if (!h->joined) {
            pthread_join(h->thread, nullptr);
            h->joined = true;
        }
        return WAIT_OBJECT_0;
    }
    std::unique_lock lock(h->lock);
    if (ms == INFINITE) {
        h->wake.wait(lock, [h] { return h->set; });
    } else if (!h->wake.wait_for(lock, std::chrono::milliseconds(ms), [h] { return h->set; })) {
        return WAIT_TIMEOUT;
    }
    if (!h->manual) h->set = false;
    return WAIT_OBJECT_0;
}
inline BOOL CloseHandle(HANDLE handle) {
    auto* h = static_cast<FfxWaitable*>(handle);
    if (h && h->is_thread && !h->joined) pthread_detach(h->thread);
    delete h;
    return TRUE;
}

typedef DWORD (__stdcall* LPTHREAD_START_ROUTINE)(LPVOID);
inline HANDLE CreateThread(void*, SIZE_T, LPTHREAD_START_ROUTINE start, LPVOID arg, DWORD, LPDWORD id) {
    auto* h = new FfxWaitable;
    h->is_thread = true;
    auto trampoline = [](void* p) -> void* {
        auto* pair = static_cast<std::pair<LPTHREAD_START_ROUTINE, LPVOID>*>(p);
        LPTHREAD_START_ROUTINE fn = pair->first;
        LPVOID data = pair->second;
        delete pair;
        fn(data);
        return nullptr;
    };
    auto* pair = new std::pair<LPTHREAD_START_ROUTINE, LPVOID>{start, arg};
    if (pthread_create(&h->thread, nullptr, trampoline, pair) != 0) {
        delete pair;
        delete h;
        return nullptr;
    }
    if (id) *id = DWORD(reinterpret_cast<uintptr_t>(h));
    return h;
}
inline BOOL SetThreadPriority(HANDLE, int) { return TRUE; }
inline BOOL SetThreadDescription(HANDLE, const wchar_t*) { return TRUE; }
inline void Sleep(DWORD ms) { usleep(ms * 1000); }

inline BOOL QueryPerformanceCounter(LARGE_INTEGER* out) {
    timespec ts{};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    out->QuadPart = int64_t(ts.tv_sec) * 1000000000LL + ts.tv_nsec;
    return TRUE;
}
inline BOOL QueryPerformanceFrequency(LARGE_INTEGER* out) {
    out->QuadPart = 1000000000LL;
    return TRUE;
}
