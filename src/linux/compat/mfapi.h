#pragma once
// Media Foundation is not used on Linux: the in-game MP3 player's SongPlayer is a stub.
#include <cstdint>
inline int MFStartup(uint32_t, uint32_t) { return 0; }
#define MF_VERSION 0x00010070
#define MFSTARTUP_LITE 1
