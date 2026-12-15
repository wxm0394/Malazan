#pragma once
#include "Core/WorldState.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#ifndef MALAZAN_HEADLESS_ONLY
#include <SDL3/SDL.h>
#endif

namespace Malazan {

// ============================================================================
// SDL3 原生音效 / BGM 引擎 (零外部依赖：基于 SDL3 AudioStream 程序化合成 + 可选 WAV)
// 在 MALAZAN_HEADLESS_ONLY 模式下自动退化为无开销音频事件记录器
// ============================================================================
class AudioSystem {
public:
    AudioSystem() = default;
    ~AudioSystem() { shutdown(); }

    AudioSystem(const AudioSystem&) = delete;
    AudioSystem& operator=(const AudioSystem&) = delete;

    bool init() {
#ifndef MALAZAN_HEADLESS_ONLY
        if (m_initialized) return true;
        if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
            SDL_Log("[AudioSystem] SDL_INIT_AUDIO unavailable (silent fallback): %s", SDL_GetError());
            return false;
        }
        SDL_AudioSpec spec{};
        spec.format = SDL_AUDIO_F32;
        spec.channels = 1;
        spec.freq = SAMPLE_RATE;

        m_bgm_stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
        m_sfx_stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
        if (m_bgm_stream) SDL_ResumeAudioStreamDevice(m_bgm_stream);
        if (m_sfx_stream) SDL_ResumeAudioStreamDevice(m_sfx_stream);

        m_initialized = (m_bgm_stream != nullptr || m_sfx_stream != nullptr);
        return m_initialized;
#else
        m_initialized = true;
        return true;
#endif
    }

    void shutdown() {
#ifndef MALAZAN_HEADLESS_ONLY
        if (m_bgm_stream) {
            SDL_DestroyAudioStream(m_bgm_stream);
            m_bgm_stream = nullptr;
        }
        if (m_sfx_stream) {
            SDL_DestroyAudioStream(m_sfx_stream);
            m_sfx_stream = nullptr;
        }
        if (m_initialized) {
            SDL_QuitSubSystem(SDL_INIT_AUDIO);
            m_initialized = false;
        }
#else
        m_initialized = false;
#endif
    }

    [[nodiscard]] bool is_ready() const { return m_initialized; }

    static std::string bgm_track_name(BgmTrack track) {
        switch (track) {
            case BgmTrack::DarujhistanNight: return "达鲁基斯坦·蓝火之夜";
            case BgmTrack::CatacombDepths:   return "地下古墓·深渊回响";
            case BgmTrack::BarrowOmen:       return "加德罗比丘陵·严霜预兆";
            case BgmTrack::TyrantBossTheme:  return "太古暴君·雷斯特降临";
            case BgmTrack::SimtalMasquerade: return "西蒙迪庄园·假面暗流";
            case BgmTrack::LakeAzurNocturne: return "蓝湖之夜·漂浮城影";
            case BgmTrack::None:             return "静音";
        }
        return "未知曲目";
    }

    // 每帧驱动：消费 WorldState::audio.pending_sfx 并持续为 BGM AudioStream 补帧
    void update(AudioState& audio) {
        if (audio.muted) {
            audio.pending_sfx.clear();
            return;
        }

#ifndef MALAZAN_HEADLESS_ONLY
        if (!m_initialized) {
            audio.pending_sfx.clear();
            return;
        }

        // 1. 播放所有待处理 SFX
        if (m_sfx_stream) {
            for (SfxEvent ev : audio.pending_sfx) {
                auto samples = synthesize_sfx(ev, audio.master_volume);
                if (!samples.empty()) {
                    SDL_PutAudioStreamData(m_sfx_stream, samples.data(),
                                           static_cast<int>(samples.size() * sizeof(float)));
                }
            }
        }
        audio.pending_sfx.clear();

        // 2. 维持 BGM 缓冲区充盈（保持 >= 0.4 秒缓冲）
        if (m_bgm_stream && audio.current_bgm != BgmTrack::None) {
            if (audio.current_bgm != m_active_bgm) {
                m_active_bgm = audio.current_bgm;
                m_bgm_phase = 0.0;
                SDL_ClearAudioStream(m_bgm_stream);
            }
            constexpr int MIN_QUEUED_BYTES = static_cast<int>(SAMPLE_RATE * 0.4f) * static_cast<int>(sizeof(float));
            if (SDL_GetAudioStreamQueued(m_bgm_stream) < MIN_QUEUED_BYTES) {
                auto chunk = synthesize_bgm_chunk(m_active_bgm, audio.master_volume * 0.28f, SAMPLE_RATE / 4);
                SDL_PutAudioStreamData(m_bgm_stream, chunk.data(),
                                       static_cast<int>(chunk.size() * sizeof(float)));
            }
        }
#else
        m_active_bgm = audio.current_bgm;
        m_headless_consumed_sfx += audio.pending_sfx.size();
        audio.pending_sfx.clear();
#endif
    }

    [[nodiscard]] uint64_t headless_consumed_sfx() const { return m_headless_consumed_sfx; }
    [[nodiscard]] BgmTrack active_bgm() const { return m_active_bgm; }

    // 程序化 PCM 音效合成器（公开供无头单元测试验证波形合法性）
    static std::vector<float> synthesize_sfx(SfxEvent ev, float volume = 0.6f) {
        constexpr float PI2 = 6.28318530718f;
        float duration = 0.16f;
        float start_hz = 220.0f;
        float end_hz = 110.0f;
        bool add_noise = false;

        switch (ev) {
            case SfxEvent::Footstep:      duration = 0.06f; start_hz = 140.0f; end_hz = 75.0f;  add_noise = true;  break;
            case SfxEvent::SwordSlash:    duration = 0.14f; start_hz = 620.0f; end_hz = 180.0f; add_noise = true;  break;
            case SfxEvent::WarrenCast:    duration = 0.28f; start_hz = 260.0f; end_hz = 740.0f; add_noise = false; break;
            case SfxEvent::Explosion:     duration = 0.36f; start_hz = 120.0f; end_hz = 32.0f;  add_noise = true;  break;
            case SfxEvent::PortalShift:   duration = 0.32f; start_hz = 320.0f; end_hz = 880.0f; add_noise = false; break;
            case SfxEvent::QuestComplete: duration = 0.35f; start_hz = 440.0f; end_hz = 660.0f; add_noise = false; break;
            case SfxEvent::BossRoar:      duration = 0.45f; start_hz = 155.0f; end_hz = 52.0f;  add_noise = true;  break;
            case SfxEvent::MineArm:       duration = 0.12f; start_hz = 520.0f; end_hz = 780.0f; add_noise = false; break;
            case SfxEvent::UiClick:       duration = 0.05f; start_hz = 720.0f; end_hz = 580.0f; add_noise = false; break;
        }

        size_t n = static_cast<size_t>(SAMPLE_RATE * duration);
        std::vector<float> out(n, 0.0f);
        float phase = 0.0f;
        uint32_t lcg = 0x13579BDFu ^ static_cast<uint32_t>(ev);

        for (size_t i = 0; i < n; ++i) {
            float t = static_cast<float>(i) / static_cast<float>(std::max<size_t>(1, n - 1));
            float hz = start_hz + (end_hz - start_hz) * t;
            phase += PI2 * hz / static_cast<float>(SAMPLE_RATE);
            float env = (1.0f - t) * std::min(1.0f, t * 25.0f);
            float s = std::sin(phase);
            if (add_noise) {
                lcg = lcg * 1664525u + 1013904223u;
                float rnd = (static_cast<float>((lcg >> 16) & 0x7FFF) / 16384.0f) - 1.0f;
                s = 0.55f * s + 0.45f * rnd;
            }
            out[i] = std::clamp(s * env * volume, -0.95f, 0.95f);
        }
        return out;
    }

private:
    static constexpr int SAMPLE_RATE = 44100;

    std::vector<float> synthesize_bgm_chunk(BgmTrack track, float volume, size_t frames) {
        constexpr double PI2 = 6.283185307179586;
        double base_hz = 110.0;
        double fifth_hz = 165.0;
        double pulse_hz = 0.75;

        switch (track) {
            case BgmTrack::DarujhistanNight: base_hz = 110.0; fifth_hz = 164.81; pulse_hz = 0.6;  break;
            case BgmTrack::CatacombDepths:   base_hz = 73.42; fifth_hz = 110.0;  pulse_hz = 0.35; break;
            case BgmTrack::BarrowOmen:       base_hz = 82.41; fifth_hz = 123.47; pulse_hz = 0.5;  break;
            case BgmTrack::TyrantBossTheme:  base_hz = 98.0;  fifth_hz = 146.83; pulse_hz = 2.4;  break;
            case BgmTrack::SimtalMasquerade: base_hz = 130.81; fifth_hz = 196.0; pulse_hz = 1.1;  break;
            case BgmTrack::LakeAzurNocturne: base_hz = 92.50; fifth_hz = 138.59; pulse_hz = 0.45; break;
            case BgmTrack::None:             return {};
        }

        std::vector<float> chunk(frames, 0.0f);
        for (size_t i = 0; i < frames; ++i) {
            double t = m_bgm_phase / static_cast<double>(SAMPLE_RATE);
            double lfo = 0.65 + 0.35 * std::sin(PI2 * pulse_hz * t);
            double s = 0.55 * std::sin(PI2 * base_hz * t)
                     + 0.30 * std::sin(PI2 * fifth_hz * t)
                     + 0.15 * std::sin(PI2 * (base_hz * 2.0) * t);
            chunk[i] = static_cast<float>(std::clamp(s * lfo * static_cast<double>(volume), -0.8, 0.8));
            m_bgm_phase += 1.0;
        }
        return chunk;
    }

#ifndef MALAZAN_HEADLESS_ONLY
    SDL_AudioStream* m_bgm_stream{nullptr};
    SDL_AudioStream* m_sfx_stream{nullptr};
#endif
    bool m_initialized{false};
    BgmTrack m_active_bgm{BgmTrack::None};
    double m_bgm_phase{0.0};
    uint64_t m_headless_consumed_sfx{0};
};

} // namespace Malazan
