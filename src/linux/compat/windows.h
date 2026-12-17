#pragma once
// The small part of Win32 that the shared game sources touch, on Linux. The window, input, displays and
// timers behind it live in src/linux/win32_shim.cpp and are backed by SDL3.
#include <cstdint>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <strings.h>
inline int _stricmp(const char* a, const char* b) { return strcasecmp(a, b); }
#define _byteswap_ulong(x) __builtin_bswap32(x)
#define _byteswap_ushort(x) __builtin_bswap16(x)
#define _byteswap_uint64(x) __builtin_bswap64(x)
inline FILE* _wfopen(const char* path, const wchar_t* mode) {
    char m[8] = {};
    for (int i = 0; mode && mode[i] && i < 7; i++) m[i] = char(mode[i]);
    return std::fopen(path, m);
}
inline FILE* _wfopen(const wchar_t* path, const wchar_t* mode) {
    char p[4096] = {};
    for (int i = 0; path && path[i] && i < 4095; i++) p[i] = char(path[i]);
    return _wfopen(p, mode);
}

typedef int32_t HRESULT;
typedef uint32_t DWORD;
typedef unsigned long ULONG;
typedef unsigned long long ULONGLONG;
typedef uint16_t WORD;
typedef uint8_t BYTE;
typedef int32_t LONG;
typedef unsigned int UINT;
typedef int BOOL;
typedef void* HANDLE;
typedef void* HMODULE;
typedef void* HWND;
typedef void* HINSTANCE;
typedef void* HCURSOR;
typedef void* HICON;
typedef void* HBRUSH;
typedef void* HDC;
typedef void* HMONITOR;
typedef void* HKL;
typedef void* HRAWINPUT;
typedef uintptr_t WPARAM;
typedef intptr_t LPARAM;
typedef intptr_t LRESULT;
typedef uintptr_t UINT_PTR;
typedef intptr_t INT_PTR;
typedef uint64_t ULONG_PTR;
typedef wchar_t WCHAR;
typedef const wchar_t* LPCWSTR;
typedef wchar_t* LPWSTR;
typedef const char* LPCSTR;
typedef char* LPSTR;
typedef const void* LPCVOID;
typedef DWORD* LPDWORD;
typedef void* LPVOID;

#ifndef TRUE
#define TRUE 1
#endif
#ifndef FALSE
#define FALSE 0
#endif
#ifndef ERROR_SUCCESS
#define ERROR_SUCCESS 0
#endif
#define MAX_PATH 260
#define MAX_COMPUTERNAME_LENGTH 15
#define WINAPI
#define CALLBACK

typedef struct tagRECT {
    LONG left, top, right, bottom;
} RECT, *LPRECT, *PRECT;
typedef struct tagPOINT {
    LONG x, y;
} POINT, *LPPOINT;

typedef struct _SYSTEMTIME {
    WORD wYear, wMonth, wDayOfWeek, wDay, wHour, wMinute, wSecond, wMilliseconds;
} SYSTEMTIME, *LPSYSTEMTIME;

// window messages the game hooks name
enum : uint32_t {
    WM_NULL = 0x0000, WM_CREATE = 0x0001, WM_DESTROY = 0x0002, WM_CLOSE = 0x0010, WM_QUIT = 0x0012,
    WM_ACTIVATE = 0x0006, WM_KILLFOCUS = 0x0008, WM_PAINT = 0x000F, WM_SETCURSOR = 0x0020,
    WM_KEYDOWN = 0x0100, WM_KEYUP = 0x0101, WM_MOUSEMOVE = 0x0200, WM_LBUTTONDOWN = 0x0201,
    WM_LBUTTONUP = 0x0202, WM_RBUTTONDOWN = 0x0204, WM_RBUTTONUP = 0x0205, WM_MOUSEWHEEL = 0x020A,
    WM_INPUT = 0x00FF, WM_SYSKEYDOWN = 0x0104, WM_SYSCOMMAND = 0x0112, WM_SYSKEYUP = 0x0105, WM_TIMER = 0x0113,
    WM_APP = 0x8000,
};
enum { WA_INACTIVE = 0, WA_ACTIVE = 1, WA_CLICKACTIVE = 2 };
enum { HTCLIENT = 1, HTTRANSPARENT = -1 };
enum { SW_HIDE = 0, SW_SHOWNORMAL = 1, SW_MINIMIZE = 6, SW_RESTORE = 9, SW_SHOW = 5 };
enum {
    SWP_NOSIZE = 0x0001, SWP_NOMOVE = 0x0002, SWP_NOZORDER = 0x0004, SWP_NOREDRAW = 0x0008,
    SWP_NOACTIVATE = 0x0010, SWP_FRAMECHANGED = 0x0020, SWP_SHOWWINDOW = 0x0040, SWP_HIDEWINDOW = 0x0080,
};
enum { HWND_TOP = 0, HWND_BOTTOM = 1, HWND_TOPMOST = -1, HWND_NOTOPMOST = -2 };
enum : DWORD {
    MONITOR_DEFAULTTONULL = 0, MONITOR_DEFAULTTOPRIMARY = 1, MONITOR_DEFAULTTONEAREST = 2,
    MONITORINFOF_PRIMARY = 1,
};
enum : DWORD { ENUM_CURRENT_SETTINGS = 0xFFFFFFFF, ENUM_REGISTRY_SETTINGS = 0xFFFFFFFE };
enum : LONG { DISP_CHANGE_SUCCESSFUL = 0, CDS_FULLSCREEN = 4, DM_PELSWIDTH = 0x80000, DM_PELSHEIGHT = 0x100000,
              DM_DISPLAYFREQUENCY = 0x400000 };
enum : int { SM_CXSCREEN = 0, SM_CYSCREEN = 1, SM_SWAPBUTTON = 23 };
enum : UINT {
    MB_OK = 0, MB_YESNO = 4, MB_ICONERROR = 0x10, MB_ICONWARNING = 0x30, MB_DEFBUTTON2 = 0x100,
    MB_TOPMOST = 0x40000, MB_SETFOREGROUND = 0x10000,
};
enum : int { IDOK = 1, IDCANCEL = 2, IDYES = 6, IDNO = 7 };
enum : int { SC_KEYMENU = 0xF100 };
enum : int { WHEEL_DELTA = 120 };
enum : UINT { MAPVK_VK_TO_VSC = 0, MAPVK_VSC_TO_VK = 1, MAPVK_VK_TO_CHAR = 2, MAPVK_VSC_TO_VK_EX = 3 };

// virtual keys, as the console build's binds and prompts name them
enum : uint8_t {
    VK_LBUTTON = 0x01, VK_RBUTTON = 0x02, VK_CANCEL = 0x03, VK_MBUTTON = 0x04, VK_XBUTTON1 = 0x05,
    VK_XBUTTON2 = 0x06, VK_BACK = 0x08, VK_TAB = 0x09, VK_CLEAR = 0x0C, VK_RETURN = 0x0D, VK_SHIFT = 0x10,
    VK_CONTROL = 0x11, VK_MENU = 0x12, VK_PAUSE = 0x13, VK_CAPITAL = 0x14, VK_ESCAPE = 0x1B, VK_SPACE = 0x20,
    VK_PRIOR = 0x21, VK_NEXT = 0x22, VK_END = 0x23, VK_HOME = 0x24, VK_LEFT = 0x25, VK_UP = 0x26,
    VK_RIGHT = 0x27, VK_DOWN = 0x28, VK_SNAPSHOT = 0x2C, VK_INSERT = 0x2D, VK_DELETE = 0x2E,
    VK_LWIN = 0x5B, VK_RWIN = 0x5C, VK_NUMPAD0 = 0x60, VK_NUMPAD1 = 0x61, VK_NUMPAD2 = 0x62, VK_NUMPAD3 = 0x63,
    VK_NUMPAD4 = 0x64, VK_NUMPAD5 = 0x65, VK_NUMPAD6 = 0x66, VK_NUMPAD7 = 0x67, VK_NUMPAD8 = 0x68,
    VK_NUMPAD9 = 0x69, VK_MULTIPLY = 0x6A, VK_ADD = 0x6B, VK_SUBTRACT = 0x6D, VK_DECIMAL = 0x6E,
    VK_DIVIDE = 0x6F, VK_F1 = 0x70, VK_F2 = 0x71, VK_F3 = 0x72, VK_F4 = 0x73, VK_F5 = 0x74, VK_F6 = 0x75,
    VK_F7 = 0x76, VK_F8 = 0x77, VK_F9 = 0x78, VK_F10 = 0x79, VK_F11 = 0x7A, VK_F12 = 0x7B,
    VK_NUMLOCK = 0x90, VK_SCROLL = 0x91, VK_LSHIFT = 0xA0, VK_RSHIFT = 0xA1, VK_LCONTROL = 0xA2,
    VK_RCONTROL = 0xA3, VK_LMENU = 0xA4, VK_RMENU = 0xA5, VK_OEM_1 = 0xBA, VK_OEM_PLUS = 0xBB,
    VK_OEM_COMMA = 0xBC, VK_OEM_MINUS = 0xBD, VK_OEM_PERIOD = 0xBE, VK_OEM_2 = 0xBF, VK_OEM_3 = 0xC0,
    VK_OEM_4 = 0xDB, VK_OEM_5 = 0xDC, VK_OEM_6 = 0xDD, VK_OEM_7 = 0xDE,
};

typedef struct tagMONITORINFOEXW {
    DWORD cbSize;
    RECT rcMonitor;
    RECT rcWork;
    DWORD dwFlags;
    wchar_t szDevice[32];
} MONITORINFOEXW, *LPMONITORINFOEXW;
typedef struct tagMONITORINFO {
    DWORD cbSize;
    RECT rcMonitor;
    RECT rcWork;
    DWORD dwFlags;
} MONITORINFO, *LPMONITORINFO;

typedef struct tagDEVMODEW {
    WORD dmSize;
    WORD dmDeviceName[32];
    DWORD dmBitsPerPel;
    DWORD dmPelsWidth;
    DWORD dmPelsHeight;
    DWORD dmDisplayFrequency;
    DWORD dmFields;
} DEVMODEW, *LPDEVMODEW;

typedef struct tagMSG {
    HWND hwnd;
    UINT message;
    WPARAM wParam;
    LPARAM lParam;
    DWORD time;
} MSG, *LPMSG;

typedef BOOL(CALLBACK* MONITORENUMPROC)(HMONITOR, HDC, LPRECT, LPARAM);
typedef BOOL(CALLBACK* WNDENUMPROC)(HWND, LPARAM);

#define LOWORD(v) ((WORD)((uintptr_t)(v) & 0xFFFF))
#define HIWORD(v) ((WORD)(((uintptr_t)(v) >> 16) & 0xFFFF))
#define MAKEINTRESOURCEW(i) ((const wchar_t*)(uintptr_t)(uint16_t)(i))

// display and window (win32_shim.cpp)
BOOL EnumDisplayMonitors(HDC, LPRECT, MONITORENUMPROC, LPARAM);
BOOL GetMonitorInfoW(HMONITOR, void*);
BOOL EnumDisplaySettingsW(const wchar_t* device, DWORD mode, LPDEVMODEW);
LONG ChangeDisplaySettingsExW(const wchar_t*, LPDEVMODEW, HWND, DWORD, LPVOID);
HMONITOR MonitorFromWindow(HWND, DWORD);
HMONITOR MonitorFromPoint(POINT, DWORD);
BOOL GetClientRect(HWND, LPRECT);
BOOL GetWindowRect(HWND, LPRECT);
BOOL GetCursorPos(LPPOINT);
BOOL ScreenToClient(HWND, LPPOINT);
BOOL ClientToScreen(HWND, LPPOINT);
HWND GetForegroundWindow();
BOOL SetWindowPos(HWND, HWND, int, int, int, int, UINT);
BOOL ShowWindow(HWND, int);
BOOL IsWindowVisible(HWND);
BOOL IsIconic(HWND);
BOOL SetWindowTextW(HWND, LPCWSTR);
int GetSystemMetrics(int);
int GetClassNameW(HWND, LPWSTR, int);
BOOL EnumThreadWindows(DWORD, WNDENUMPROC, LPARAM);
DWORD GetCurrentThreadId();
DWORD GetWindowThreadProcessId(HWND, LPDWORD);
BOOL PostMessageW(HWND, UINT, WPARAM, LPARAM);
UINT_PTR SetTimer(HWND, UINT_PTR, UINT, void*);
BOOL KillTimer(HWND, UINT_PTR);
HMODULE GetModuleHandleW(LPCWSTR);
void* GetProcAddress(HMODULE, LPCSTR);
DWORD GetModuleFileNameW(HMODULE, LPWSTR, DWORD);
const wchar_t* GetCommandLineW();
int MessageBoxW(HWND, LPCWSTR, LPCWSTR, UINT);
BOOL CreateDirectoryW(LPCWSTR, LPVOID);
BOOL GetComputerNameA(LPSTR, LPDWORD);
#define CP_UTF8 65001
int MultiByteToWideChar(UINT codepage, DWORD flags, LPCSTR s, int len, LPWSTR out, int out_len);
void Sleep(DWORD ms);
ULONGLONG GetTickCount64();
void GetLocalTime(LPSYSTEMTIME);

// input (win32_shim.cpp)
short GetAsyncKeyState(int vk);
BOOL GetKeyboardState(BYTE* state);
HKL GetKeyboardLayout(DWORD thread);
UINT MapVirtualKeyExW(UINT code, UINT map, HKL layout);
int ToUnicodeEx(UINT vk, UINT scan, const BYTE* state, LPWSTR out, int n, UINT flags, HKL layout);
HCURSOR SetCursor(HCURSOR cursor);
HCURSOR LoadCursorW(HINSTANCE, LPCWSTR);
#define IDC_ARROW MAKEINTRESOURCEW(32512)
int GetKeyNameTextW(LONG lparam, LPWSTR out, int n);

// raw mouse input, fed by the SDL event pump
typedef unsigned short USHORT;
typedef short SHORT;
typedef struct tagRAWINPUTHEADER {
    DWORD dwType;
    DWORD dwSize;
    HANDLE hDevice;
    WPARAM wParam;
} RAWINPUTHEADER;
typedef struct tagRAWMOUSE {
    USHORT usFlags;
    USHORT usButtonFlags;
    USHORT usButtonData;
    ULONG ulRawButtons;
    LONG lLastX;
    LONG lLastY;
    ULONG ulExtraInformation;
} RAWMOUSE;
typedef struct tagRAWINPUT {
    RAWINPUTHEADER header;
    union {
        RAWMOUSE mouse;
    } data;
} RAWINPUT, *PRAWINPUT;
typedef struct tagRAWINPUTDEVICE {
    USHORT usUsagePage;
    USHORT usUsage;
    DWORD dwFlags;
    HWND hwndTarget;
} RAWINPUTDEVICE, *PRAWINPUTDEVICE;
enum : DWORD { RID_INPUT = 0x10000003, RID_HEADER = 0x10000005, RIM_TYPEMOUSE = 0 };
enum : USHORT { RI_MOUSE_WHEEL = 0x0400, MOUSE_MOVE_ABSOLUTE = 0x0001 };
BOOL RegisterRawInputDevices(const RAWINPUTDEVICE*, UINT, UINT);
UINT GetRawInputData(HRAWINPUT, UINT, void*, UINT*, UINT);
BOOL ClipCursor(const RECT* rect);

