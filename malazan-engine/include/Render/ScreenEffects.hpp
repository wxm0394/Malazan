#pragma once
#include "Core/WorldState.hpp"
#include <algorithm>
#include <cmath>
#include <utility>
#include <cstdint>

namespace Malazan {

class ScreenEffects {
public:
    static void add_trauma(ScreenEffectsState& fx, float amount) {
        fx.trauma = std::clamp(fx.trauma + amount, 0.0f, 1.0f);
    }

    static void trigger_blood_flash(ScreenEffectsState& fx, float intensity = 0.8f) {
        fx.blood_flash = std::clamp(intensity, 0.0f, 1.0f);
    }

    static void trigger_distortion_wave(ScreenEffectsState& fx, float intensity = 0.9f) {
        fx.distortion_wave = std::clamp(intensity, 0.0f, 1.0f);
    }

    // 获取每帧震屏偏移 (基于创伤的非线性平方衰减, ~60 FPS)
    static std::pair<float, float> get_shake_offset(ScreenEffectsState& fx, float pulse) {
        if (fx.trauma <= 0.005f) {
            fx.trauma = 0.0f;
            return {0.0f, 0.0f};
        }

        float shake = fx.trauma * fx.trauma;
        float max_displacement = 22.0f;
        float dx = shake * max_displacement * std::sin(pulse * 38.0f);
        float dy = shake * max_displacement * std::cos(pulse * 46.0f);

        fx.trauma = std::max(0.0f, fx.trauma - 0.035f);
        return {dx, dy};
    }

    // 更新屏幕特效渐隐
    static void update_frame(ScreenEffectsState& fx) {
        if (fx.blood_flash > 0.005f) {
            fx.blood_flash = std::max(0.0f, fx.blood_flash - 0.04f);
        } else {
            fx.blood_flash = 0.0f;
        }

        if (fx.distortion_wave > 0.005f) {
            fx.distortion_wave = std::max(0.0f, fx.distortion_wave - 0.03f);
        } else {
            fx.distortion_wave = 0.0f;
        }
    }
};

} // namespace Malazan
