// The in-game music player on Linux: the song's bytes decoded by FFmpeg (MP3, WMA, AAC, FLAC, WAV) into stereo
// 48 kHz float, played on an SDL audio stream of its own so it mixes with the game's sound.
#include "audio/song_player.h"

#include <SDL3/SDL.h>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
#include <libavutil/opt.h>
#include <libswresample/swresample.h>
}

#include <algorithm>
#include <cstring>
#include <string>
#include <vector>

#include "core/log.h"

namespace audio {

namespace {

constexpr int kOutputRate = 48000;
constexpr uint32_t kOutputChannels = 2;
constexpr int kMaxQueuedBytes = kOutputRate * kOutputChannels * int(sizeof(float)) / 4;  // 250 ms

}  // namespace

struct SongPlayer::Impl {
    std::vector<uint8_t> data;
    size_t read = 0;
    AVFormatContext* format = nullptr;
    AVCodecContext* decoder = nullptr;
    SwrContext* resample = nullptr;
    AVPacket* packet = nullptr;
    AVFrame* frame = nullptr;
    AVIOContext* io = nullptr;
    int stream = -1;
    SDL_AudioStream* output = nullptr;
    bool paused = false;
    bool ended = false;
    bool flushed = false;
    float volume = 1.0f;
    std::vector<float> converted;

    ~Impl() { Close(); }

    void Close() {
        if (output) {
            SDL_DestroyAudioStream(output);
            output = nullptr;
        }
        if (resample) {
            swr_free(&resample);
            resample = nullptr;
        }
        if (decoder) {
            avcodec_free_context(&decoder);
            decoder = nullptr;
        }
        if (format) {
            avformat_close_input(&format);
            format = nullptr;
        }
        if (io) {
            avio_context_free(&io);
            io = nullptr;
        }
        if (packet) {
            av_packet_free(&packet);
            packet = nullptr;
        }
        if (frame) {
            av_frame_free(&frame);
            frame = nullptr;
        }
        data.clear();
        data.shrink_to_fit();
        read = 0;
        ended = true;
        flushed = false;
    }

    // FFmpeg's memory reader
    static int ReadPacket(void* opaque, uint8_t* buf, int size) {
        auto* self = static_cast<Impl*>(opaque);
        size_t left = self->data.size() - self->read;
        int n = int(std::min<size_t>(size_t(size), left));
        if (n <= 0) return AVERROR_EOF;
        std::memcpy(buf, self->data.data() + self->read, size_t(n));
        self->read += size_t(n);
        return n;
    }

    static int64_t SeekPacket(void* opaque, int64_t offset, int whence) {
        auto* self = static_cast<Impl*>(opaque);
        if (whence == AVSEEK_SIZE) return int64_t(self->data.size());
        if (whence == SEEK_CUR) offset += int64_t(self->read);
        else if (whence == SEEK_END) offset += int64_t(self->data.size());
        if (offset < 0) return AVERROR(EINVAL);
        self->read = size_t(std::min<int64_t>(offset, int64_t(self->data.size())));
        return offset;
    }

    // a decoded frame into the stream
    bool Queue(AVFrame* decoded) {
        if (!resample) return false;
        int frames = int(av_rescale_rnd(swr_get_delay(resample, decoder->sample_rate) + decoded->nb_samples,
                                        kOutputRate, decoder->sample_rate, AV_ROUND_UP));
        size_t samples = size_t(frames) * kOutputChannels;
        if (converted.size() < samples) converted.resize(samples);
        uint8_t* out[1] = {reinterpret_cast<uint8_t*>(converted.data())};
        int got = swr_convert(resample, out, frames, const_cast<const uint8_t**>(decoded->extended_data),
                              decoded->nb_samples);
        if (got <= 0) return false;
        return SDL_PutAudioStreamData(output, converted.data(), got * int(kOutputChannels) * int(sizeof(float)));
    }

    bool DecodeFrames() {
        for (;;) {
            int result = avcodec_receive_frame(decoder, frame);
            if (result == AVERROR(EAGAIN) || result == AVERROR_EOF) return true;
            if (result < 0) {
                LOGE("music: decode failed (%d)", result);
                ended = true;
                return false;
            }
            Queue(frame);
            av_frame_unref(frame);
        }
    }
};

SongPlayer::SongPlayer() : impl_(std::make_unique<Impl>()) {}
SongPlayer::~SongPlayer() = default;

bool SongPlayer::Load(const std::vector<uint8_t>& file, const std::wstring& name) {
    impl_->Close();
    impl_->ended = false;
    impl_->flushed = false;
    impl_->data = file;
    impl_->read = 0;
    if (impl_->data.empty()) return false;

    constexpr int kBuffer = 4096;
    auto* buffer = static_cast<uint8_t*>(av_malloc(kBuffer));
    if (!buffer) return false;
    impl_->io = avio_alloc_context(buffer, kBuffer, 0, impl_.get(), Impl::ReadPacket, nullptr, Impl::SeekPacket);
    if (!impl_->io) {
        av_free(buffer);
        return false;
    }
    impl_->format = avformat_alloc_context();
    if (!impl_->format) return false;
    impl_->format->pb = impl_->io;
    impl_->format->flags |= AVFMT_FLAG_CUSTOM_IO;
    if (avformat_open_input(&impl_->format, nullptr, nullptr, nullptr) < 0) {
        LOGE("music: %s could not be opened", std::string(name.begin(), name.end()).c_str());
        impl_->Close();
        return false;
    }
    if (avformat_find_stream_info(impl_->format, nullptr) < 0) {
        impl_->Close();
        return false;
    }
    int audio_stream = av_find_best_stream(impl_->format, AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0);
    if (audio_stream < 0) {
        impl_->Close();
        return false;
    }
    impl_->stream = audio_stream;
    AVCodecParameters* parameters = impl_->format->streams[audio_stream]->codecpar;
    const AVCodec* codec = avcodec_find_decoder(parameters->codec_id);
    if (!codec) {
        LOGE("music: %s's codec is not in this FFmpeg", std::string(name.begin(), name.end()).c_str());
        impl_->Close();
        return false;
    }
    impl_->decoder = avcodec_alloc_context3(codec);
    if (!impl_->decoder || avcodec_parameters_to_context(impl_->decoder, parameters) < 0 ||
        avcodec_open2(impl_->decoder, codec, nullptr) < 0) {
        impl_->Close();
        return false;
    }
    AVChannelLayout out_layout;
    av_channel_layout_default(&out_layout, int(kOutputChannels));
    if (swr_alloc_set_opts2(&impl_->resample, &out_layout, AV_SAMPLE_FMT_FLT, kOutputRate,
                            &impl_->decoder->ch_layout, impl_->decoder->sample_fmt, impl_->decoder->sample_rate, 0,
                            nullptr) < 0 ||
        swr_init(impl_->resample) < 0) {
        impl_->Close();
        return false;
    }
    impl_->packet = av_packet_alloc();
    impl_->frame = av_frame_alloc();
    if (!impl_->packet || !impl_->frame) {
        impl_->Close();
        return false;
    }
    SDL_AudioSpec spec{SDL_AUDIO_F32, int(kOutputChannels), kOutputRate};
    impl_->output = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
    if (!impl_->output) {
        LOGE("music: no audio device for the song: %s", SDL_GetError());
        impl_->Close();
        return false;
    }
    SDL_SetAudioStreamGain(impl_->output, impl_->volume);
    SDL_ResumeAudioStreamDevice(impl_->output);
    LOGR("music: %s, %d Hz, %d channels", std::string(name.begin(), name.end()).c_str(), impl_->decoder->sample_rate,
         parameters->ch_layout.nb_channels);
    return true;
}

void SongPlayer::Stop() { impl_->Close(); }

bool SongPlayer::Pump() {
    Impl& s = *impl_;
    if (!s.output || s.ended) return true;
    // keep a quarter second queued, decoding more only as the device drains it
    while (!s.flushed && SDL_GetAudioStreamQueued(s.output) < kMaxQueuedBytes) {
        int result = av_read_frame(s.format, s.packet);
        if (result < 0) {
            avcodec_send_packet(s.decoder, nullptr);
            s.flushed = true;
            s.DecodeFrames();
            break;
        }
        if (s.packet->stream_index != s.stream) {
            av_packet_unref(s.packet);
            continue;
        }
        avcodec_send_packet(s.decoder, s.packet);
        av_packet_unref(s.packet);
        if (!s.DecodeFrames()) break;
    }
    // the last queued samples play out before the next song starts
    if (s.flushed) s.ended = SDL_GetAudioStreamQueued(s.output) <= 0;
    return s.ended;
}

void SongPlayer::SetPaused(bool paused) {
    if (!impl_->output || paused == impl_->paused) return;
    impl_->paused = paused;
    if (paused) SDL_PauseAudioStreamDevice(impl_->output);
    else SDL_ResumeAudioStreamDevice(impl_->output);
}

void SongPlayer::SetVolume(float volume) {
    impl_->volume = std::clamp(volume, 0.0f, 1.0f);
    if (impl_->output) SDL_SetAudioStreamGain(impl_->output, impl_->volume);
}

}  // namespace audio
