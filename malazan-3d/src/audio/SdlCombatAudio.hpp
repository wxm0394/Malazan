#pragma once

#include "audio/CombatAudio.hpp"

struct SDL_AudioStream;

namespace malazan3d {

// Thin cross-platform SDL3 audio stream driver wrapping CombatSynth.
// Fails gracefully (silent no-op) if the system has no audio device.
class SdlCombatAudio {
public:
    SdlCombatAudio() = default;
    ~SdlCombatAudio();

    SdlCombatAudio(const SdlCombatAudio&) = delete;
    SdlCombatAudio& operator=(const SdlCombatAudio&) = delete;

    bool init();
    void shutdown();
    void play(const RpgSfxEvent& ev);

    [[nodiscard]] bool is_ready() const { return stream_ != nullptr; }

private:
    CombatSynth synth_{};
    SDL_AudioStream* stream_ = nullptr;
    bool sdl_audio_inited_ = false;
};

} // namespace malazan3d
