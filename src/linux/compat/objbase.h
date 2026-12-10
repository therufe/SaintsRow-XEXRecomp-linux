#pragma once
// COM is not used on Linux.
#define COINIT_MULTITHREADED 0
inline long CoInitializeEx(void*, unsigned long) { return 0; }
