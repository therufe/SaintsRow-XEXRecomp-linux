// The host's audio on SDL3: the console's 6 channel mix downmixed to what the device opens with, in a ring the
// audio callback drains. The XAudio HLE submits 256 frame buffers as the console's mixer does.
#include "audio/xaudio2.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <mutex>
#include <vector>

#include "core/log.h"
#include "linux/faudio_reverb.h"

namespace audio {

namespace {

constexpr uint32_t kFrame = 256;
constexpr float kCentreFold = 0.7071f;
constexpr float kBackFold = 0.7071f;

std::mutex g_lock;
SDL_AudioStream* g_stream = nullptr;
uint32_t g_channels = 2;
std::vector<float> g_ring;  // interleaved frames at g_channels
size_t g_read = 0;
size_t g_count = 0;
std::atomic<uint32_t> g_mode{kOutputAuto};
std::atomic<bool> g_paused{false};
bool g_opened = false;

// the device opens with the most channels it takes: the output mode then mixes into them, so it can change live
void Mix(const float* src, uint32_t frames, float* dst, uint32_t out_channels, uint32_t mode) {
    for (uint32_t i = 0; i < frames; i++) {
        const float* f = src + i * kChannels;
        float left = f[0] + f[2] * kCentreFold + f[4] * kBackFold;
        float right = f[1] + f[2] * kCentreFold + f[5] * kBackFold;
        if (out_channels == 6) {
            if (mode == kOutputSurround) {
                dst[i * 6 + 0] = f[0];
                dst[i * 6 + 1] = f[1];
                dst[i * 6 + 2] = f[2];
                dst[i * 6 + 3] = f[3];
                dst[i * 6 + 4] = f[4];
                dst[i * 6 + 5] = f[5];
            } else if (mode == kOutputMono) {
                float mono = (left + right) * 0.5f;
                dst[i * 6 + 0] = mono;
                dst[i * 6 + 1] = mono;
                dst[i * 6 + 2] = dst[i * 6 + 3] = dst[i * 6 + 4] = dst[i * 6 + 5] = 0.0f;
            } else {
                dst[i * 6 + 0] = left;
                dst[i * 6 + 1] = right;
                dst[i * 6 + 2] = dst[i * 6 + 3] = dst[i * 6 + 4] = dst[i * 6 + 5] = 0.0f;
            }
        } else if (mode == kOutputMono) {
            float mono = (left + right) * 0.5f;
            dst[i * 2 + 0] = mono;
            dst[i * 2 + 1] = mono;
        } else {
            dst[i * 2 + 0] = left;
            dst[i * 2 + 1] = right;
        }
    }
}

void SDLCALL Callback(void* user, SDL_AudioStream* stream, int additional, int) {
    if (additional <= 0) return;
    uint32_t out_channels = *static_cast<uint32_t*>(user);
    size_t want = size_t(additional) / sizeof(float);
    std::vector<float> out(want, 0.0f);
    {
        std::lock_guard lock(g_lock);
        size_t cap = g_ring.size() / out_channels;
        size_t frames = std::min(want / out_channels, g_count);
        for (size_t i = 0; i < frames; i++) {
            std::copy_n(g_ring.data() + ((g_read + i) % cap) * out_channels, out_channels,
                        out.data() + i * out_channels);
        }
        g_count -= frames;
        g_read = cap ? (g_read + frames) % cap : 0;
    }
    SDL_PutAudioStreamData(stream, out.data(), additional);
}

void Push(const float* samples, uint32_t frames, bool six) {
    if (!g_opened) return;
    std::vector<float> mixed(size_t(frames) * g_channels);
    if (six) {
        Mix(samples, frames, mixed.data(), g_channels, g_mode.load());
    } else {
        bool mono = g_mode.load() == kOutputMono;
        for (uint32_t i = 0; i < frames; i++) {
            float l = samples[i * 2], r = samples[i * 2 + 1];
            if (mono) l = r = (l + r) * 0.5f;
            if (g_channels == 6) {
                std::fill_n(mixed.data() + i * 6, 6, 0.0f);
                mixed[i * 6 + 0] = l;
                mixed[i * 6 + 1] = r;
            } else {
                mixed[i * 2 + 0] = l;
                mixed[i * 2 + 1] = r;
            }
        }
    }
    std::lock_guard lock(g_lock);
    if (g_ring.empty()) return;
    size_t cap = g_ring.size() / g_channels;
    for (uint32_t i = 0; i < frames; i++) {
        size_t at = (g_read + g_count) % cap;
        std::copy_n(mixed.data() + i * g_channels, g_channels, g_ring.data() + at * g_channels);
        if (g_count < cap) g_count++;
        else g_read = (g_read + 1) % cap;
    }
}

}  // namespace

bool OpenOutput() {
    if (g_opened) return true;
    static uint32_t callback_channels = 2;
    // 5.1 first, so the output mode can switch live; a stereo device gets the downmix
    uint32_t channels = 6;
    callback_channels = channels;
    SDL_AudioSpec spec{SDL_AUDIO_F32, int(channels), int(kOutputRate)};
    g_stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, Callback, &callback_channels);
    if (!g_stream) {
        channels = 2;
        callback_channels = channels;
        spec = {SDL_AUDIO_F32, int(channels), int(kOutputRate)};
        g_stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, Callback, &callback_channels);
    }
    if (!g_stream) {
        LOGE("audio: no output device: %s", SDL_GetError());
        return false;
    }
    g_channels = channels;
    // half a second of ring
    g_ring.assign(size_t(kOutputRate / 2) * channels, 0.0f);
    g_read = g_count = 0;
    g_opened = true;
    SDL_ResumeAudioStreamDevice(g_stream);
    LOGR("audio: %s, %u channels at %u Hz", SDL_GetCurrentAudioDriver(), channels, kOutputRate);
    return true;
}

uint32_t QueuedBuffers() {
    std::lock_guard lock(g_lock);
    return uint32_t(g_count / kFrame);
}

void Submit(const float* samples, uint32_t frames) { Push(samples, frames, true); }
void SubmitStereo(const float* samples, uint32_t frames) { Push(samples, frames, false); }

void SetOutputMode(uint32_t mode) {
    g_mode = std::min(mode, kOutputMono);
    // the device keeps its channels; the next submit mixes the new mode into them
}

void SetPaused(bool paused) {
    if (!g_stream) return;
    if (paused) SDL_PauseAudioStreamDevice(g_stream);
    else SDL_ResumeAudioStreamDevice(g_stream);
    g_paused = paused;
}

// The XAudio2 reverb network FAudio implements, run through its I3DL2 parameter conversion so rooms decay as they
// do on Windows instead of ringing with a small delay line.
class FaReverb final : public Reverb {
public:
    FaReverb(uint32_t in, uint32_t out) : in_(in), out_(out), core_(fa::Create(kOutputRate, int(in), int(out))) {}
    ~FaReverb() override { fa::Destroy(core_); }
    uint32_t InChannels() const override { return in_; }
    uint32_t OutChannels() const override { return out_; }
    void Set(const I3dl2& p) override { fa::Set(core_, p); }
    void Process(const float* in, float* out, uint32_t frames) override { fa::Process(core_, in, out, frames); }
    bool Ready() const { return core_ != nullptr; }

private:
    uint32_t in_, out_;
    fa::Core* core_ = nullptr;
};

std::unique_ptr<Reverb> MakeReverb(uint32_t in, uint32_t out, uint32_t) {
    auto reverb = std::make_unique<FaReverb>(in, out);
    return reverb->Ready() ? std::move(reverb) : nullptr;
}

}  // namespace audio
