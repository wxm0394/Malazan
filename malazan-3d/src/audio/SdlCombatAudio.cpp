#include "audio/SdlCombatAudio.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <iostream>

namespace malazan3d {

namespace {

void SDLCALL combat_audio_callback(void* userdata, SDL_AudioStream* stream, int additional_amount, int /*total_amount*/) {
    if (!userdata || !stream || additional_amount <= 0) return;
    auto* synth = static_cast<CombatSynth*>(userdata);

    constexpr size_t kChunkFrames = 256;
    std::array<float, kChunkFrames * 2> mix_buf{};
    int remaining_bytes = additional_amount;
    constexpr int kFrameBytes = static_cast<int>(sizeof(float) * 2);

    while (remaining_bytes > 0) {
        const size_t frames = std::min(kChunkFrames, static_cast<size_t>((remaining_bytes + kFrameBytes - 1) / kFrameBytes));
        synth->mix_stereo(mix_buf.data(), frames);
        const int bytes = static_cast<int>(frames) * kFrameBytes;
        SDL_PutAudioStreamData(stream, mix_buf.data(), bytes);
        remaining_bytes -= bytes;
    }
}

} // namespace

SdlCombatAudio::~SdlCombatAudio() {
    shutdown();
}

bool SdlCombatAudio::init() {
    if (stream_) return true;

    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        std::cerr << "[Malazan3D] SDL3 Audio unavailable (running silently): " << SDL_GetError() << "\n";
        return false;
    }
    sdl_audio_inited_ = true;

    SDL_AudioSpec spec{};
    spec.freq = CombatSynth::kSampleRate;
    spec.format = SDL_AUDIO_F32;
    spec.channels = 2;

    stream_ = SDL_OpenAudioDeviceStream(
        SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK,
        &spec,
        &combat_audio_callback,
        &synth_
    );
    if (!stream_) {
        std::cerr << "[Malazan3D] Failed to open SDL3 audio stream (running silently): " << SDL_GetError() << "\n";
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        sdl_audio_inited_ = false;
        return false;
    }

    if (!SDL_ResumeAudioStreamDevice(stream_)) {
        std::cerr << "[Malazan3D] Failed to resume SDL3 audio stream: " << SDL_GetError() << "\n";
    }
    return true;
}

void SdlCombatAudio::shutdown() {
    if (stream_) {
        SDL_DestroyAudioStream(stream_);
        stream_ = nullptr;
    }
    synth_.clear();
    if (sdl_audio_inited_) {
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        sdl_audio_inited_ = false;
    }
}

void SdlCombatAudio::play(const RpgSfxEvent& ev) {
    if (!stream_) return;
    synth_.trigger(ev.id, ev.volume, ev.pan);
}

} // namespace malazan3d
