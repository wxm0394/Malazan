#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <mutex>

namespace malazan3d {

enum class CombatSfxId : uint8_t {
    SwordSwing     = 0,
    HeavyCleave    = 1,
    Kick           = 2,
    HitFlesh       = 3,
    HitClang       = 4,
    GuardBreak     = 5,
    ParryClang     = 6,
    Riposte        = 7,
    DodgeWhoosh    = 8,
    ShadowBlink    = 9,
    BlueFireInfuse = 10,
    WarrenCast     = 11,
    GasExplosion   = 12,
    WarrenBacklash = 13,
    BossRoar       = 14,
    PlayerHit      = 15,
    WaveClear      = 16
};

struct RpgSfxEvent {
    CombatSfxId id = CombatSfxId::SwordSwing;
    float volume = 1.0f;
    float pan = 0.0f; // -1.0 (left) .. 0.0 (center) .. +1.0 (right)
};

// Pure C++20 procedural stereo combat audio synthesizer (44.1 kHz float32, zero external WAV assets).
// Compiled into malazan3d_core so headless unit tests can validate waveforms without SDL3.
class CombatSynth {
public:
    static constexpr int kSampleRate = 44100;
    static constexpr size_t kMaxVoices = 16;

    CombatSynth() = default;

    void trigger(CombatSfxId id, float volume = 1.0f, float pan = 0.0f);
    void mix_stereo(float* interleaved_out, size_t num_frames);
    void clear();

    [[nodiscard]] size_t active_voice_count() const;

private:
    struct Voice {
        bool active = false;
        CombatSfxId id = CombatSfxId::SwordSwing;
        float t = 0.0f;
        float duration = 0.25f;
        float volume = 1.0f;
        float gain_l = 0.707f;
        float gain_r = 0.707f;
        float phase1 = 0.0f;
        float phase2 = 0.0f;
        float lp_state = 0.0f;
        uint32_t rng = 0x12345678u;
    };

    static float next_noise(uint32_t& state);
    static float eval_voice(Voice& v, float dt);

    mutable std::mutex mutex_;
    std::array<Voice, kMaxVoices> voices_{};
    uint32_t seed_counter_ = 0x9E3779B9u;
};

} // namespace malazan3d
