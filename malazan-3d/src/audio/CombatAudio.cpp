#include "audio/CombatAudio.hpp"

#include <algorithm>
#include <cmath>

namespace malazan3d {

namespace {
constexpr float kTwoPi = 6.28318530718f;

float default_duration(CombatSfxId id) {
    switch (id) {
        case CombatSfxId::SwordSwing:     return 0.16f;
        case CombatSfxId::HeavyCleave:    return 0.28f;
        case CombatSfxId::Kick:           return 0.19f;
        case CombatSfxId::HitFlesh:       return 0.18f;
        case CombatSfxId::HitClang:       return 0.24f;
        case CombatSfxId::GuardBreak:     return 0.34f;
        case CombatSfxId::ParryClang:     return 0.42f;
        case CombatSfxId::Riposte:        return 0.48f;
        case CombatSfxId::DodgeWhoosh:    return 0.20f;
        case CombatSfxId::ShadowBlink:    return 0.36f;
        case CombatSfxId::BlueFireInfuse: return 0.55f;
        case CombatSfxId::WarrenCast:     return 0.30f;
        case CombatSfxId::GasExplosion:   return 0.72f;
        case CombatSfxId::WarrenBacklash: return 0.58f;
        case CombatSfxId::BossRoar:       return 0.88f;
        case CombatSfxId::PlayerHit:      return 0.26f;
        case CombatSfxId::WaveClear:      return 0.68f;
        default:                          return 0.22f;
    }
}
} // namespace

float CombatSynth::next_noise(uint32_t& state) {
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return static_cast<float>(static_cast<int32_t>(state)) * (1.0f / 2147483648.0f);
}

void CombatSynth::trigger(CombatSfxId id, float volume, float pan) {
    std::lock_guard<std::mutex> lock(mutex_);

    // Find a free voice slot, or steal the oldest voice
    size_t slot = 0;
    float max_progress = -1.0f;
    for (size_t i = 0; i < kMaxVoices; ++i) {
        if (!voices_[i].active) {
            slot = i;
            break;
        }
        const float prog = voices_[i].t / std::max(voices_[i].duration, 0.01f);
        if (prog > max_progress) {
            max_progress = prog;
            slot = i;
        }
    }

    const float clamped_pan = std::clamp(pan, -1.0f, 1.0f);
    const float angle = (clamped_pan + 1.0f) * 0.7853981634f; // [0, pi/2] constant-power pan
    Voice& v = voices_[slot];
    v.active = true;
    v.id = id;
    v.t = 0.0f;
    v.duration = default_duration(id);
    v.volume = std::clamp(volume, 0.05f, 1.5f) * 0.42f;
    v.gain_l = std::cos(angle);
    v.gain_r = std::sin(angle);
    v.phase1 = 0.0f;
    v.phase2 = 0.0f;
    v.lp_state = 0.0f;
    seed_counter_ = seed_counter_ * 1664525u + 1013904223u;
    v.rng = seed_counter_ | 1u;
}

float CombatSynth::eval_voice(Voice& v, float dt) {
    const float u = std::clamp(v.t / std::max(v.duration, 1e-4f), 0.0f, 1.0f);
    const float n = next_noise(v.rng);
    float out = 0.0f;

    switch (v.id) {
        case CombatSfxId::SwordSwing: {
            const float env = std::sin(u * 3.14159265f) * (1.0f - u * 0.45f);
            const float cutoff = 0.12f + 0.36f * (1.0f - u);
            v.lp_state += (n - v.lp_state) * cutoff;
            v.phase1 += kTwoPi * (260.0f + 220.0f * (1.0f - u)) * dt;
            out = (v.lp_state * 0.78f + std::sin(v.phase1) * 0.16f) * env;
            break;
        }
        case CombatSfxId::HeavyCleave: {
            const float env = std::sin(u * 3.14159265f) * std::exp(-u * 1.4f);
            v.lp_state += (n - v.lp_state) * (0.10f + 0.25f * (1.0f - u));
            v.phase1 += kTwoPi * (145.0f + 160.0f * (1.0f - u)) * dt;
            v.phase2 += kTwoPi * (78.0f) * dt;
            out = (v.lp_state * 0.65f + std::sin(v.phase1) * 0.35f + std::sin(v.phase2) * 0.30f) * env;
            break;
        }
        case CombatSfxId::Kick: {
            const float env = std::exp(-u * 6.5f);
            v.phase1 += kTwoPi * (135.0f * std::exp(-u * 3.8f) + 42.0f) * dt;
            v.lp_state += (n - v.lp_state) * 0.22f;
            out = (std::sin(v.phase1) * 0.78f + v.lp_state * 0.48f) * env;
            break;
        }
        case CombatSfxId::HitFlesh: {
            const float env = std::exp(-u * 7.5f);
            v.phase1 += kTwoPi * (190.0f * std::exp(-u * 4.0f) + 55.0f) * dt;
            v.lp_state += (n - v.lp_state) * 0.30f;
            out = (std::sin(v.phase1) * 0.55f + v.lp_state * 0.70f) * env;
            break;
        }
        case CombatSfxId::HitClang: {
            const float env = std::exp(-u * 5.8f);
            v.phase1 += kTwoPi * 1120.0f * dt;
            v.phase2 += kTwoPi * 1735.0f * dt;
            out = (std::sin(v.phase1 + std::sin(v.phase2) * 1.6f) * 0.60f + n * 0.22f * std::exp(-u * 12.0f)) * env;
            break;
        }
        case CombatSfxId::GuardBreak: {
            const float env = std::exp(-u * 4.2f);
            v.phase1 += kTwoPi * (420.0f * std::exp(-u * 1.8f) + 120.0f) * dt;
            v.phase2 += kTwoPi * 1480.0f * dt;
            v.lp_state += (n - v.lp_state) * 0.34f;
            out = (std::sin(v.phase1) * 0.55f + std::sin(v.phase2) * 0.30f * std::exp(-u * 4.0f) + v.lp_state * 0.50f) * env;
            break;
        }
        case CombatSfxId::ParryClang: {
            // Resonant high-steel parry ring + harmonic shimmer
            const float env = std::exp(-u * 3.4f);
            v.phase1 += kTwoPi * 1380.0f * dt;
            v.phase2 += kTwoPi * 2070.0f * dt;
            const float shimmer = std::sin(v.phase1 + 1.8f * std::sin(v.phase2) * std::exp(-u * 3.0f));
            out = (shimmer * 0.65f + std::sin(v.phase2 * 1.5f) * 0.25f + n * 0.25f * std::exp(-u * 16.0f)) * env;
            break;
        }
        case CombatSfxId::Riposte: {
            // Deep execution bass impact + metallic rend
            const float env = std::exp(-u * 3.0f);
            v.phase1 += kTwoPi * (110.0f * std::exp(-u * 2.5f) + 38.0f) * dt;
            v.phase2 += kTwoPi * (880.0f + 440.0f * (1.0f - u)) * dt;
            v.lp_state += (n - v.lp_state) * 0.28f;
            out = (std::sin(v.phase1) * 0.72f + std::sin(v.phase2) * 0.26f * std::exp(-u * 4.5f) + v.lp_state * 0.45f) * env;
            break;
        }
        case CombatSfxId::DodgeWhoosh: {
            const float env = std::sin(u * 3.14159265f);
            v.lp_state += (n - v.lp_state) * (0.08f + 0.18f * std::sin(u * 3.14159265f));
            out = v.lp_state * env * 0.95f;
            break;
        }
        case CombatSfxId::ShadowBlink: {
            // Meanas shadow phase-shift: downward sub sweep + airy shimmer
            const float env = std::sin(u * 3.14159265f) * (1.0f - u * 0.25f);
            v.phase1 += kTwoPi * (680.0f * std::exp(-u * 2.6f) + 95.0f) * dt;
            v.phase2 += kTwoPi * (220.0f + 540.0f * u) * dt;
            v.lp_state += (n - v.lp_state) * 0.16f;
            out = (std::sin(v.phase1) * 0.42f + std::sin(v.phase2) * 0.24f + v.lp_state * 0.55f) * env;
            break;
        }
        case CombatSfxId::BlueFireInfuse: {
            // Ascending crystalline blue-fire ignition chord
            const float env = std::min(1.0f, u * 6.0f) * std::exp(-u * 2.6f);
            v.phase1 += kTwoPi * (330.0f + 220.0f * u) * dt;
            v.phase2 += kTwoPi * (660.0f + 330.0f * u) * dt;
            v.lp_state += (n - v.lp_state) * 0.26f;
            out = (std::sin(v.phase1) * 0.36f + std::sin(v.phase2) * 0.28f + v.lp_state * 0.44f) * env;
            break;
        }
        case CombatSfxId::WarrenCast: {
            const float env = std::exp(-u * 4.5f);
            v.phase1 += kTwoPi * (520.0f * std::exp(-u * 1.9f) + 180.0f) * dt;
            v.lp_state += (n - v.lp_state) * 0.20f;
            out = (std::sin(v.phase1) * 0.48f + v.lp_state * 0.46f) * env;
            break;
        }
        case CombatSfxId::GasExplosion: {
            const float env = std::exp(-u * 2.8f);
            v.phase1 += kTwoPi * (86.0f * std::exp(-u * 2.2f) + 28.0f) * dt;
            v.lp_state += (n - v.lp_state) * (0.09f + 0.16f * (1.0f - u));
            out = (std::sin(v.phase1) * 0.62f + v.lp_state * 0.85f) * env;
            break;
        }
        case CombatSfxId::WarrenBacklash: {
            // Overheated arcane crack + low warning throb
            const float env = std::exp(-u * 2.5f);
            v.phase1 += kTwoPi * (92.0f + 40.0f * std::sin(u * 28.0f)) * dt;
            v.phase2 += kTwoPi * (980.0f * std::exp(-u * 3.0f) + 160.0f) * dt;
            v.lp_state += (n - v.lp_state) * 0.24f;
            out = (std::sin(v.phase1) * 0.55f + std::sin(v.phase2) * 0.30f + v.lp_state * 0.52f) * env;
            break;
        }
        case CombatSfxId::BossRoar: {
            // Deep guttural Ascendant roar + sub-bass tremor
            const float env = std::min(1.0f, u * 5.0f) * std::exp(-u * 1.9f);
            v.phase1 += kTwoPi * (72.0f - 22.0f * u) * dt;
            v.phase2 += kTwoPi * (148.0f + 35.0f * std::sin(u * 24.0f)) * dt;
            v.lp_state += (n - v.lp_state) * 0.12f;
            const float growl = std::tanh((std::sin(v.phase1) * 0.8f + std::sin(v.phase2) * 0.5f + v.lp_state * 0.9f) * 1.8f);
            out = growl * env * 0.85f;
            break;
        }
        case CombatSfxId::PlayerHit: {
            const float env = std::exp(-u * 5.5f);
            v.phase1 += kTwoPi * (115.0f * std::exp(-u * 3.0f) + 40.0f) * dt;
            v.lp_state += (n - v.lp_state) * 0.18f;
            out = (std::sin(v.phase1) * 0.70f + v.lp_state * 0.55f) * env;
            break;
        }
        case CombatSfxId::WaveClear: {
            // Warm dark-fantasy brass fifth chord (D4 -> A4)
            const float env = std::min(1.0f, u * 7.0f) * std::exp(-u * 2.2f);
            v.phase1 += kTwoPi * 293.66f * dt;
            v.phase2 += kTwoPi * 440.00f * dt;
            out = (std::sin(v.phase1) * 0.45f + std::sin(v.phase2) * 0.35f + std::sin(v.phase1 * 2.0f) * 0.15f) * env;
            break;
        }
    }

    v.t += dt;
    if (v.t >= v.duration) {
        v.active = false;
    }
    return out * v.volume;
}

void CombatSynth::mix_stereo(float* interleaved_out, size_t num_frames) {
    if (!interleaved_out || num_frames == 0) return;

    std::lock_guard<std::mutex> lock(mutex_);
    constexpr float kDt = 1.0f / static_cast<float>(kSampleRate);

    for (size_t i = 0; i < num_frames; ++i) {
        float acc_l = 0.0f;
        float acc_r = 0.0f;
        for (auto& v : voices_) {
            if (!v.active) continue;
            const float s = eval_voice(v, kDt);
            acc_l += s * v.gain_l;
            acc_r += s * v.gain_r;
        }
        interleaved_out[i * 2 + 0] = std::tanh(acc_l);
        interleaved_out[i * 2 + 1] = std::tanh(acc_r);
    }
}

void CombatSynth::clear() {
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto& v : voices_) {
        v.active = false;
    }
}

size_t CombatSynth::active_voice_count() const {
    std::lock_guard<std::mutex> lock(mutex_);
    size_t count = 0;
    for (const auto& v : voices_) {
        if (v.active) ++count;
    }
    return count;
}

} // namespace malazan3d
