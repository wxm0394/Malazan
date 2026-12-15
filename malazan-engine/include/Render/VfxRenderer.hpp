#pragma once
#include <SDL3/SDL.h>
#include "Core/WorldState.hpp"
#include "Items/Item.hpp"
#include "Render/IsometricMath.hpp"
#include "Render/IsoPicking.hpp"
#include "Render/Font8x8.hpp"
#include "Render/ViewportState.hpp"
#include <algorithm>
#include <cmath>
#include <string>

namespace Malazan {

class VfxRenderer {
public:
    static SDL_Color rarity_pillar_color(ItemRarity rarity) {
        switch (rarity) {
            case ItemRarity::ElderArtifact:  return {255, 215, 55, 220};  // 耀金太古神器
            case ItemRarity::OtataralForged: return {235, 85, 45, 220};   // 赭红奥塔拉尔
            case ItemRarity::WarrenInfused:  return {55, 220, 255, 210};  // 沃伦青蓝
            case ItemRarity::MoranthCraft:   return {255, 165, 50, 200};  // 莫兰斯琥珀
            case ItemRarity::Common:
            default:                         return {210, 220, 230, 180}; // 普通银白
        }
    }

    // 1. 渲染当前区块地面战利品稀有度光柱与脉冲地环
    static void render_ground_loot_pillars(
        SDL_Renderer* renderer,
        const ViewportState& vp,
        const WorldState& state,
        float origin_x,
        float origin_y,
        float pulse
    ) {
        SectorId cur_sec = vp.world ? vp.world->active_sector_id() : SectorId::PhoenixInnQuarter;
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);

        for (const auto& drop : state.loot.ground_drops) {
            if (drop.sector != cur_sec) continue;
            float gz = IsoPicking::elevation_to_z(drop.elevation);
            SDL_FPoint base = IsometricRenderer::world_to_screen(
                static_cast<float>(drop.coord.x),
                static_cast<float>(drop.coord.y),
                gz, origin_x, origin_y
            );

            SDL_Color col = rarity_pillar_color(drop.item.rarity);
            float glow_h = 46.0f + std::sin(pulse * 4.5f + static_cast<float>(drop.drop_id)) * 8.0f;

            // 外层柔和光柱
            SDL_SetRenderDrawColor(renderer, col.r, col.g, col.b, static_cast<Uint8>(col.a / 3));
            SDL_FRect outer_beam{base.x - 7.0f, base.y - glow_h, 14.0f, glow_h};
            SDL_RenderFillRect(renderer, &outer_beam);

            // 内层高亮光芯
            SDL_SetRenderDrawColor(renderer, col.r, col.g, col.b, col.a);
            SDL_FRect inner_beam{base.x - 2.5f, base.y - glow_h - 6.0f, 5.0f, glow_h + 6.0f};
            SDL_RenderFillRect(renderer, &inner_beam);

            // 地面光环基座
            SDL_FRect ring{base.x - 10.0f, base.y - 4.0f, 20.0f, 8.0f};
            SDL_RenderRect(renderer, &ring);

            // 顶部拾取标牌
            FontRenderer::draw_text(renderer, "[U] " + item_rarity_to_string(drop.item.rarity),
                                    base.x - 24.0f, base.y - glow_h - 20.0f, 1.05f, {col.r, col.g, col.b, 255});
        }
    }

    // 2. 渲染粒子特效与交锋浮字
    static void render_particles_and_floating_text(
        SDL_Renderer* renderer,
        const ViewportState& vp,
        const WorldState& state,
        float origin_x,
        float origin_y
    ) {
        SectorId cur_sec = vp.world ? vp.world->active_sector_id() : SectorId::PhoenixInnQuarter;
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);

        // 粒子层
        for (const auto& p : state.vfx.particles) {
            if (p.sector != cur_sec) continue;
            float ratio = std::clamp(p.life / std::max(0.01f, p.max_life), 0.0f, 1.0f);
            SDL_FPoint sp = IsometricRenderer::world_to_screen(p.x, p.y, p.z, origin_x, origin_y);
            float sz = std::max(2.0f, p.size * (0.45f + 0.55f * ratio));
            Uint8 alpha = static_cast<Uint8>(static_cast<float>(p.a) * ratio);

            SDL_SetRenderDrawColor(renderer, p.r, p.g, p.b, alpha);
            SDL_FRect rect{sp.x - sz * 0.5f, sp.y - sz * 0.5f, sz, sz};
            SDL_RenderFillRect(renderer, &rect);

            if (p.kind == ParticleKind::ComboShockwave || p.kind == ParticleKind::BlueFireExplosion) {
                SDL_SetRenderDrawColor(renderer, p.r, p.g, p.b, static_cast<Uint8>(alpha / 2));
                SDL_FRect halo{sp.x - sz, sp.y - sz, sz * 2.0f, sz * 2.0f};
                SDL_RenderRect(renderer, &halo);
            }
        }

        // 交锋浮字层
        for (const auto& ft : state.vfx.floating_texts) {
            if (ft.sector != cur_sec) continue;
            float ratio = std::clamp(ft.life / std::max(0.01f, ft.max_life), 0.0f, 1.0f);
            SDL_FPoint sp = IsometricRenderer::world_to_screen(ft.x, ft.y, ft.z, origin_x, origin_y);
            Uint8 alpha = static_cast<Uint8>(255.0f * std::min(1.0f, ratio * 1.6f));

            // 阴影底字增强可读性
            FontRenderer::draw_text(renderer, ft.text, sp.x - 20.0f + 1.0f, sp.y - 24.0f + 1.0f,
                                    1.25f, {10, 12, 16, alpha});
            FontRenderer::draw_text(renderer, ft.text, sp.x - 20.0f, sp.y - 24.0f,
                                    1.25f, {ft.r, ft.g, ft.b, alpha});
        }
    }
};

} // namespace Malazan
