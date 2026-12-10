#pragma once
// The XAudio2 reverb DSP from FAudio, behind a small interface the host mixer uses.
#include <cstdint>

namespace audio {
struct I3dl2;
}

namespace audio::fa {

struct Core;

Core* Create(int sample_rate, int in_channels, int out_channels);
void Destroy(Core* core);
void Set(Core* core, const I3dl2& parameters);
// interleaved frames at in_channels to interleaved frames at out_channels
void Process(Core* core, const float* in, float* out, uint32_t frames);

}  // namespace audio::fa
