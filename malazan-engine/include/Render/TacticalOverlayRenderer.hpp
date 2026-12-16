#pragma once
#include <SDL3/SDL.h>
#include "Core/ECS.hpp"
#include "Core/Types.hpp"
#include "Core/WorldState.hpp"
#include "World/DarujhistanMap.hpp"
#include "Systems/TacticalOverlaySystem.hpp"
#include "Render/IsometricMath.hpp"
#include "Render/IsoPicking.hpp"
#include "Render/Font8x8.hpp"
#include "Render/ViewportState.hpp"

#include <cmath>
#include <string>

namespace Malazan {

class TacticalOverlayRenderer {
public:
    // 1. 渲染爆破后的瓦砾残骸块与余烬微光
    static void render_rubble_tile(
        SDL_Renderer* renderer,
        int32_t x,
        int32_t y,
        float origin_x,
        float origin_y,
        float pulse
    ) {
        SDL_FPoint c = IsometricRenderer::world_to_screen(
            static_cast<float>(x), static_cast<float>(y), 0.0f, origin_x, origin_y);
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);

        // 焦黑底印
        SDL_SetRenderDrawColor(renderer, 34, 24, 20, 195);
        SDL_FRect scorch{c.x - 15.0f, c.y - 6.0f, 30.0f, 12.0f};
        SDL_RenderFillRect(renderer, &scorch);

        // 碎裂砖石块（3 块错落瓦砾）
        SDL_SetRenderDrawColor(renderer, 118, 102, 92, 235);
        SDL_FRect b1{c.x - 10.0f, c.y - 5.0f, 7.0f, 5.0f};
        SDL_FRect b2{c.x + 2.0f,  c.y - 3.0f, 8.0f, 5.0f};
        SDL_FRect b3{c.x - 3.0f,  c.y + 1.0f, 6.0f, 4.0f};
        SDL_RenderFillRect(renderer, &b1);
        SDL_RenderFillRect(renderer, &b2);
        SDL_RenderFillRect(renderer, &b3);

        // 瓦砾边缘高光
        SDL_SetRenderDrawColor(renderer, 165, 148, 134, 220);
        SDL_RenderRect(renderer, &b1);
        SDL_RenderRect(renderer, &b2);

        // 莫兰斯爆破残留余烬闪烁
        float ember = 0.55f + 0.45f * std::sin(pulse * 5.0f + static_cast<float>(x * 3 + y));
        SDL_SetRenderDrawColor(renderer, 255, 135, 45, static_cast<Uint8>(200.0f * ember));
        SDL_FRect sp1{c.x - 1.0f, c.y - 2.0f, 3.0f, 3.0f};
        SDL_RenderFillRect(renderer, &sp1);
    }

    // 2. 渲染三人小队阵型视觉标记、警戒射程菱形环与高空狙击红线
    static void render_tactical_overlays(
        SDL_Renderer* renderer,
        const ViewportState& vp,
        Registry& reg,
        const DarujhistanMap& map,
        const WorldState& state,
        float origin_x,
        float origin_y,
        float pulse
    ) {
        SectorId cur_sec = vp.world ? vp.world->active_sector_id() : SectorId::PhoenixInnQuarter;
        TacticalOverlaySnapshot snap = TacticalOverlaySystem::build_overlay_snapshot(
            reg, map, state, vp.selected_target, cur_sec);

        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        float glow = 0.65f + 0.35f * std::sin(pulse * 3.5f);

        // 2A. 警戒哨戒射程菱形环 (Overwatch Perimeter)
        for (const auto& ow : snap.overwatch_zones) {
            if (vp.view_elevation == ElevationLevel::Underground && ow.elev != ElevationLevel::Underground) continue;
            if (vp.view_elevation != ElevationLevel::Underground && ow.elev == ElevationLevel::Underground) continue;

            float z = IsoPicking::elevation_to_z(ow.elev);
            float r = static_cast<float>(ow.range);
            SDL_FPoint n = IsometricRenderer::world_to_screen(static_cast<float>(ow.center.x), static_cast<float>(ow.center.y) - r, z, origin_x, origin_y);
            SDL_FPoint s = IsometricRenderer::world_to_screen(static_cast<float>(ow.center.x), static_cast<float>(ow.center.y) + r, z, origin_x, origin_y);
            SDL_FPoint e = IsometricRenderer::world_to_screen(static_cast<float>(ow.center.x) + r, static_cast<float>(ow.center.y), z, origin_x, origin_y);
            SDL_FPoint w = IsometricRenderer::world_to_screen(static_cast<float>(ow.center.x) - r, static_cast<float>(ow.center.y), z, origin_x, origin_y);

            Uint8 alpha = static_cast<Uint8>(175.0f * glow);
            SDL_SetRenderDrawColor(renderer, 65, 235, 255, alpha);
            SDL_RenderLine(renderer, n.x, n.y, e.x, e.y);
            SDL_RenderLine(renderer, e.x, e.y, s.x, s.y);
            SDL_RenderLine(renderer, s.x, s.y, w.x, w.y);
            SDL_RenderLine(renderer, w.x, w.y, n.x, n.y);

            SDL_FPoint cp = IsometricRenderer::world_to_screen(
                static_cast<float>(ow.center.x), static_cast<float>(ow.center.y), z, origin_x, origin_y);
            FontRenderer::draw_text(renderer, "警戒中", cp.x - 18.0f, cp.y - 48.0f, 1.05f, {80, 240, 255, 255});
        }

        // 2B. 三人小队阵型视觉连线与地面徽记
        SDL_Color fcol{255, 130, 55, static_cast<Uint8>(210.0f * glow)};
        std::string ftag = "楔形阵";
        if (snap.formation == SquadFormation::PhalanxShield) {
            fcol = {85, 195, 255, static_cast<Uint8>(210.0f * glow)};
            ftag = "盾墙阵";
        } else if (snap.formation == SquadFormation::RooftopOverwatch) {
            fcol = {80, 255, 210, static_cast<Uint8>(210.0f * glow)};
            ftag = "狙击阵";
        }

        SDL_SetRenderDrawColor(renderer, fcol.r, fcol.g, fcol.b, fcol.a);
        for (const auto& link : snap.formation_links) {
            SDL_FPoint p0 = IsometricRenderer::world_to_screen(
                static_cast<float>(link.from.x), static_cast<float>(link.from.y),
                IsoPicking::elevation_to_z(link.from_elev), origin_x, origin_y);
            SDL_FPoint p1 = IsometricRenderer::world_to_screen(
                static_cast<float>(link.to.x), static_cast<float>(link.to.y),
                IsoPicking::elevation_to_z(link.to_elev), origin_x, origin_y);
            SDL_RenderLine(renderer, p0.x, p0.y, p1.x, p1.y);
            SDL_RenderLine(renderer, p0.x, p0.y + 1.0f, p1.x, p1.y + 1.0f);
        }

        for (size_t i = 0; i < snap.formation_anchors.size(); ++i) {
            SDL_FPoint ap = IsometricRenderer::world_to_screen(
                static_cast<float>(snap.formation_anchors[i].x),
                static_cast<float>(snap.formation_anchors[i].y),
                IsoPicking::elevation_to_z(snap.formation_anchor_elevs[i]),
                origin_x, origin_y);
            SDL_SetRenderDrawColor(renderer, fcol.r, fcol.g, fcol.b, fcol.a);
            SDL_FRect bracket{ap.x - 14.0f, ap.y - 7.0f, 28.0f, 14.0f};
            SDL_RenderRect(renderer, &bracket);
            if (i == 0) {
                FontRenderer::draw_text(renderer, ftag, ap.x - 18.0f, ap.y + 10.0f, 1.0f, {fcol.r, fcol.g, fcol.b, 255});
            }
        }

        // 2C. 高空狙击红线 / 3D 视野线与阻挡警示
        if (snap.sniper_line.active) {
            const auto& sl = snap.sniper_line;
            SDL_FPoint p0 = IsometricRenderer::world_to_screen(
                static_cast<float>(sl.from.x), static_cast<float>(sl.from.y),
                IsoPicking::elevation_to_z(sl.from_elev), origin_x, origin_y);
            p0.y -= 18.0f;

            if (sl.los.clear) {
                SDL_FPoint p1 = IsometricRenderer::world_to_screen(
                    static_cast<float>(sl.to.x), static_cast<float>(sl.to.y),
                    IsoPicking::elevation_to_z(sl.to_elev), origin_x, origin_y);
                p1.y -= 14.0f;

                SDL_Color line_col = sl.is_high_ground_snipe
                    ? SDL_Color{255, 50, 50, static_cast<Uint8>(235.0f * glow)}
                    : (sl.in_range ? SDL_Color{255, 165, 55, 200} : SDL_Color{170, 140, 120, 150});

                // 外层光晕红线 + 内层锐利激光芯
                SDL_SetRenderDrawColor(renderer, line_col.r, line_col.g, line_col.b, static_cast<Uint8>(line_col.a / 2));
                SDL_RenderLine(renderer, p0.x, p0.y - 1.5f, p1.x, p1.y - 1.5f);
                SDL_RenderLine(renderer, p0.x, p0.y + 1.5f, p1.x, p1.y + 1.5f);
                SDL_SetRenderDrawColor(renderer, line_col.r, line_col.g, line_col.b, line_col.a);
                SDL_RenderLine(renderer, p0.x, p0.y, p1.x, p1.y);

                // 目标十字准星
                SDL_RenderLine(renderer, p1.x - 10.0f, p1.y, p1.x + 10.0f, p1.y);
                SDL_RenderLine(renderer, p1.x, p1.y - 10.0f, p1.x, p1.y + 10.0f);
                float mid_x = (p0.x + p1.x) * 0.5f;
                float mid_y = (p0.y + p1.y) * 0.5f - 14.0f;
                FontRenderer::draw_text(renderer, sl.label, mid_x - 24.0f, mid_y, 1.1f, {line_col.r, line_col.g, line_col.b, 255});
            } else if (map.in_bounds(sl.los.blocked_at)) {
                SDL_FPoint bp = IsometricRenderer::world_to_screen(
                    static_cast<float>(sl.los.blocked_at.x), static_cast<float>(sl.los.blocked_at.y),
                    IsoPicking::elevation_to_z(sl.from_elev), origin_x, origin_y);
                bp.y -= 12.0f;

                SDL_SetRenderDrawColor(renderer, 200, 110, 70, 165);
                SDL_RenderLine(renderer, p0.x, p0.y, bp.x, bp.y);

                // 阻挡点红色 X 警示标记
                SDL_SetRenderDrawColor(renderer, 255, 65, 55, 240);
                SDL_RenderLine(renderer, bp.x - 8.0f, bp.y - 8.0f, bp.x + 8.0f, bp.y + 8.0f);
                SDL_RenderLine(renderer, bp.x + 8.0f, bp.y - 8.0f, bp.x - 8.0f, bp.y + 8.0f);
                FontRenderer::draw_text(renderer, sl.label, bp.x - 22.0f, bp.y - 24.0f, 1.05f, {255, 95, 75, 255});
            }
        }
    }
};

} // namespace Malazan
