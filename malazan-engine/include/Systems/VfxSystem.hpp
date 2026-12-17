#pragma once
#include "Core/Types.hpp"
#include "Core/WorldState.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>

namespace Malazan {

class VfxSystem {
public:
    static float elev_to_z(ElevationLevel elev) {
        if (elev == ElevationLevel::Rooftop) return 1.0f;
        if (elev == ElevationLevel::Underground) return -1.0f;
        return 0.0f;
    }

    static void push_particle(WorldState& state, VfxParticle p) {
        if (state.vfx.particles.size() >= VfxState::MAX_PARTICLES) {
            state.vfx.particles.erase(state.vfx.particles.begin());
        }
        state.vfx.particles.push_back(std::move(p));
        state.vfx.total_particles_spawned++;
    }

    static void spawn_floating_text(
        WorldState& state,
        SectorId sector,
        Vec2i coord,
        ElevationLevel elev,
        const std::string& text,
        uint8_t r,
        uint8_t g,
        uint8_t b,
        float duration = 1.4f
    ) {
        if (state.vfx.floating_texts.size() >= VfxState::MAX_FLOATING_TEXTS) {
            state.vfx.floating_texts.erase(state.vfx.floating_texts.begin());
        }
        FloatingText ft;
        ft.sector = sector;
        ft.x = static_cast<float>(coord.x);
        ft.y = static_cast<float>(coord.y);
        ft.z = elev_to_z(elev) + 0.65f;
        ft.text = text;
        ft.r = r;
        ft.g = g;
        ft.b = b;
        ft.life = duration;
        ft.max_life = duration;
        ft.rise_speed = 0.85f;
        state.vfx.floating_texts.push_back(std::move(ft));
        state.vfx.total_floating_texts_spawned++;
    }

    // 达鲁基斯坦蓝火煤气 / 莫兰斯爆破粒子
    static void spawn_blue_fire_explosion(
        WorldState& state,
        SectorId sector,
        Vec2i coord,
        ElevationLevel elev,
        int32_t count = 24
    ) {
        float base_z = elev_to_z(elev) + 0.15f;
        constexpr float PI2 = 6.2831853f;
        for (int32_t i = 0; i < count; ++i) {
            float angle = (PI2 * static_cast<float>(i)) / static_cast<float>(std::max(1, count));
            float speed = 1.4f + static_cast<float>(i % 5) * 0.45f;
            bool is_core = (i % 3 == 0);
            VfxParticle p;
            p.sector = sector;
            p.x = static_cast<float>(coord.x);
            p.y = static_cast<float>(coord.y);
            p.z = base_z;
            p.vx = std::cos(angle) * speed;
            p.vy = std::sin(angle) * speed;
            p.vz = 1.2f + static_cast<float>(i % 4) * 0.4f;
            p.life = is_core ? 0.95f : 0.75f;
            p.max_life = p.life;
            p.size = is_core ? 6.5f : 4.5f;
            if (is_core) {
                p.r = 40; p.g = 230; p.b = 255; // 蓝火核心
            } else if (i % 3 == 1) {
                p.r = 255; p.g = 175; p.b = 45; // 莫兰斯爆燃火花
            } else {
                p.r = 120; p.g = 245; p.b = 255;
            }
            p.a = 240;
            p.kind = ParticleKind::BlueFireExplosion;
            push_particle(state, std::move(p));
        }
    }

    // 焚桥者三人合击专属粒子爆发
    static void spawn_combo_burst(
        WorldState& state,
        SectorId sector,
        Vec2i coord,
        ElevationLevel elev,
        SquadComboId combo
    ) {
        float base_z = elev_to_z(elev) + 0.25f;
        int32_t count = (combo == SquadComboId::BridgeburnersConvergence) ? 36 : 22;
        constexpr float PI2 = 6.2831853f;

        for (int32_t i = 0; i < count; ++i) {
            float angle = (PI2 * static_cast<float>(i)) / static_cast<float>(count);
            float speed = 1.8f + static_cast<float>(i % 4) * 0.5f;
            VfxParticle p;
            p.sector = sector;
            p.x = static_cast<float>(coord.x);
            p.y = static_cast<float>(coord.y);
            p.z = base_z;
            p.vx = std::cos(angle) * speed;
            p.vy = std::sin(angle) * speed;
            p.vz = 0.9f + static_cast<float>(i % 3) * 0.45f;
            p.life = 1.05f;
            p.max_life = 1.05f;
            p.size = (combo == SquadComboId::BridgeburnersConvergence) ? 7.0f : 5.5f;

            if (combo == SquadComboId::ShadowVeilAssassination) {
                // 卡拉姆奥塔拉尔赭红 + 快本米纳斯暗紫
                if (i % 2 == 0) { p.r = 215; p.g = 75; p.b = 45; }
                else            { p.r = 175; p.g = 85; p.b = 255; }
                p.kind = ParticleKind::ShadowSlash;
            } else if (combo == SquadComboId::WarrenGasDetonation) {
                // 快本特拉斯烈焰 + 费德勒蓝火莫兰斯
                if (i % 2 == 0) { p.r = 255; p.g = 120; p.b = 30; }
                else            { p.r = 35;  p.g = 225; p.b = 255; }
                p.kind = ParticleKind::BlueFireExplosion;
            } else {
                // 三人绝杀：金 + 蓝火 + 赭红三层冲击波
                if (i % 3 == 0)      { p.r = 255; p.g = 215; p.b = 50; }
                else if (i % 3 == 1) { p.r = 40;  p.g = 230; p.b = 255; }
                else                 { p.r = 235; p.g = 65;  p.b = 55; }
                p.kind = ParticleKind::ComboShockwave;
            }
            p.a = 245;
            push_particle(state, std::move(p));
        }
    }

    // 常规命中火花 / 战利品掉落闪光
    static void spawn_hit_sparks(
        WorldState& state,
        SectorId sector,
        Vec2i coord,
        ElevationLevel elev,
        bool is_loot_sparkle = false
    ) {
        float base_z = elev_to_z(elev) + 0.2f;
        int32_t count = is_loot_sparkle ? 12 : 8;
        constexpr float PI2 = 6.2831853f;
        for (int32_t i = 0; i < count; ++i) {
            float angle = (PI2 * static_cast<float>(i)) / static_cast<float>(count);
            VfxParticle p;
            p.sector = sector;
            p.x = static_cast<float>(coord.x);
            p.y = static_cast<float>(coord.y);
            p.z = base_z;
            p.vx = std::cos(angle) * (is_loot_sparkle ? 0.6f : 1.1f);
            p.vy = std::sin(angle) * (is_loot_sparkle ? 0.6f : 1.1f);
            p.vz = is_loot_sparkle ? 1.5f : 0.8f;
            p.life = is_loot_sparkle ? 1.1f : 0.45f;
            p.max_life = p.life;
            p.size = is_loot_sparkle ? 4.5f : 3.5f;
            if (is_loot_sparkle) {
                p.r = 255; p.g = 225; p.b = 90;
                p.kind = ParticleKind::LootSparkle;
            } else {
                p.r = 230; p.g = 55; p.b = 55;
                p.kind = ParticleKind::BloodSpatter;
            }
            p.a = 235;
            push_particle(state, std::move(p));
        }
    }

    // 每帧更新粒子物理与浮字飘升，并清理过期特效
    static void update(WorldState& state, float dt) {
        if (dt <= 0.0f) return;

        auto& pts = state.vfx.particles;
        for (auto it = pts.begin(); it != pts.end(); ) {
            it->life -= dt;
            if (it->life <= 0.0f) {
                it = pts.erase(it);
                continue;
            }
            it->x += it->vx * dt;
            it->y += it->vy * dt;
            it->z += it->vz * dt;
            it->vz -= 2.2f * dt; // 轻微重力下落
            ++it;
        }

        auto& fts = state.vfx.floating_texts;
        for (auto it = fts.begin(); it != fts.end(); ) {
            it->life -= dt;
            if (it->life <= 0.0f) {
                it = fts.erase(it);
                continue;
            }
            it->z += it->rise_speed * dt;
            ++it;
        }
    }
};

} // namespace Malazan
