#pragma once
#include <SDL3/SDL.h>
#include "Core/Types.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace Malazan {

// 角色 2.5D 剪影外观原型
enum class CharacterArchetype : uint8_t {
    KalamAssassin,
    QuickBenMage,
    FiddlerSapper,
    ImperialClaw,
    TyrantRaest,
    AnomanderRake,
    Kruppe,
    CrokusThief,
    CityGuard,
    TlanImass,
    ChaosDemon,
    Generic
};

// 2.5D 等距视角投影 (Isometric 2:1 Projection) 与几何着色工具
class IsometricRenderer {
public:
    static constexpr float TILE_W = 54.0f;         // 菱形瓦片水平对角线宽
    static constexpr float TILE_H = 27.0f;         // 菱形瓦片垂直对角线高
    static constexpr float ELEVATION_STEP = 36.0f; // 屋顶相对于街面的 3D 高度拉伸像素

    // 将 (GridX, GridY, ElevationZ) 转换为屏幕空间 2D 坐标
    static SDL_FPoint world_to_screen(float gx, float gy, float gz, float origin_x, float origin_y) {
        float sx = (gx - gy) * (TILE_W * 0.5f) + origin_x;
        float sy = (gx + gy) * (TILE_H * 0.5f) - (gz * ELEVATION_STEP) + origin_y;
        return {sx, sy};
    }

    // 绘制实心 2D 多边形辅助（基于三角形扇）
    static void draw_filled_ellipse(
        SDL_Renderer* renderer,
        float cx, float cy, float rx, float ry,
        SDL_FColor color,
        int segments = 12
    ) {
        std::vector<SDL_Vertex> verts;
        verts.reserve(static_cast<size_t>(segments) + 2);
        verts.push_back({{cx, cy}, color, {0.0f, 0.0f}});
        for (int i = 0; i <= segments; ++i) {
            float angle = (static_cast<float>(i) * 2.0f * 3.1415926f) / static_cast<float>(segments);
            verts.push_back({{cx + std::cos(angle) * rx, cy + std::sin(angle) * ry}, color, {0.0f, 0.0f}});
        }
        std::vector<int> idx;
        idx.reserve(static_cast<size_t>(segments) * 3);
        for (int i = 1; i <= segments; ++i) {
            idx.push_back(0);
            idx.push_back(i);
            idx.push_back(i + 1);
        }
        SDL_RenderGeometry(renderer, nullptr, verts.data(), static_cast<int>(verts.size()),
                           idx.data(), static_cast<int>(idx.size()));
    }

    static void draw_ellipse_outline(
        SDL_Renderer* renderer,
        float cx, float cy, float rx, float ry,
        SDL_Color color,
        int segments = 14
    ) {
        SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
        for (int i = 0; i < segments; ++i) {
            float a1 = (static_cast<float>(i) * 2.0f * 3.1415926f) / static_cast<float>(segments);
            float a2 = (static_cast<float>(i + 1) * 2.0f * 3.1415926f) / static_cast<float>(segments);
            SDL_RenderLine(renderer,
                           cx + std::cos(a1) * rx, cy + std::sin(a1) * ry,
                           cx + std::cos(a2) * rx, cy + std::sin(a2) * ry);
        }
    }

    static void draw_filled_quad(
        SDL_Renderer* renderer,
        SDL_FPoint p0, SDL_FPoint p1, SDL_FPoint p2, SDL_FPoint p3,
        SDL_FColor color
    ) {
        SDL_Vertex verts[4] = {
            {p0, color, {0.0f, 0.0f}},
            {p1, color, {1.0f, 0.0f}},
            {p2, color, {1.0f, 1.0f}},
            {p3, color, {0.0f, 1.0f}}
        };
        int idx[6] = {0, 1, 2, 0, 2, 3};
        SDL_RenderGeometry(renderer, nullptr, verts, 4, idx, 6);
    }

    static void draw_filled_tri(
        SDL_Renderer* renderer,
        SDL_FPoint p0, SDL_FPoint p1, SDL_FPoint p2,
        SDL_FColor color
    ) {
        SDL_Vertex verts[3] = {
            {p0, color, {0.0f, 0.0f}},
            {p1, color, {1.0f, 0.0f}},
            {p2, color, {0.5f, 1.0f}}
        };
        int idx[3] = {0, 1, 2};
        SDL_RenderGeometry(renderer, nullptr, verts, 3, idx, 3);
    }

    // 绘制 2.5D 等距地面菱形瓦片 (Quad = 2 Triangles)
    static void draw_iso_tile(
        SDL_Renderer* renderer,
        float gx, float gy, float gz,
        float origin_x, float origin_y,
        SDL_FColor color
    ) {
        float h_w = TILE_W * 0.5f;
        float h_h = TILE_H * 0.5f;

        SDL_FPoint center = world_to_screen(gx, gy, gz, origin_x, origin_y);

        // 菱形四顶点：北、东、南、西
        SDL_FPoint n{center.x, center.y - h_h};
        SDL_FPoint e{center.x + h_w, center.y};
        SDL_FPoint s{center.x, center.y + h_h};
        SDL_FPoint w{center.x - h_w, center.y};

        draw_filled_quad(renderer, n, e, s, w, color);
    }

    // 绘制 2.5D 升级版达鲁基斯坦砖石建筑方体（砖石缝、暖光格栅窗、青石瓦纹、屋脊高光与环境光遮蔽）
    static void draw_iso_building_block(
        SDL_Renderer* renderer,
        float gx, float gy,
        float origin_x, float origin_y,
        bool is_terrace,
        bool is_collapsed
    ) {
        float h_w = TILE_W * 0.5f;
        float h_h = TILE_H * 0.5f;

        SDL_FPoint b_center = world_to_screen(gx, gy, 0.0f, origin_x, origin_y);
        SDL_FPoint t_center = world_to_screen(gx, gy, 1.0f, origin_x, origin_y);

        SDL_FPoint b_e{b_center.x + h_w, b_center.y};
        SDL_FPoint b_s{b_center.x, b_center.y + h_h};
        SDL_FPoint b_w{b_center.x - h_w, b_center.y};

        SDL_FPoint t_n{t_center.x, t_center.y - h_h};
        SDL_FPoint t_e{t_center.x + h_w, t_center.y};
        SDL_FPoint t_s{t_center.x, t_center.y + h_h};
        SDL_FPoint t_w{t_center.x - h_w, t_center.y};

        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);

        // 0. 地面环境光遮蔽阴影 (Ground AO Shadow)
        SDL_FColor ao_col{0.02f, 0.03f, 0.05f, 0.42f};
        draw_filled_quad(
            renderer,
            b_w, b_s,
            {b_s.x + 5.0f, b_s.y + 4.0f},
            {b_w.x + 3.0f, b_w.y + 4.0f},
            ao_col
        );
        draw_filled_quad(
            renderer,
            b_s, b_e,
            {b_e.x + 6.0f, b_e.y + 3.0f},
            {b_s.x + 5.0f, b_s.y + 4.0f},
            ao_col
        );

        // 1. 建筑砖石外墙配色（微调色差，增强街区层次）
        int ix = static_cast<int>(std::lround(gx));
        int iy = static_cast<int>(std::lround(gy));
        uint32_t tile_hash = static_cast<uint32_t>((ix * 73856093) ^ (iy * 19349663));
        float tint = static_cast<float>(tile_hash % 7) * 0.008f;

        SDL_FColor wall_left{0.17f + tint, 0.15f + tint, 0.14f + tint, 1.0f};
        SDL_FColor wall_right{0.26f + tint, 0.22f + tint, 0.19f + tint, 1.0f};
        SDL_FColor roof_top = is_collapsed
            ? SDL_FColor{0.28f, 0.17f, 0.12f, 1.0f}
            : (is_terrace
                ? SDL_FColor{0.42f + tint, 0.36f + tint, 0.28f + tint, 1.0f}
                : SDL_FColor{0.22f + tint, 0.32f + tint, 0.45f + tint, 1.0f});

        // 左立面 (South-West)
        draw_filled_quad(renderer, t_w, t_s, b_s, b_w, wall_left);
        // 右立面 (South-East)
        draw_filled_quad(renderer, t_s, t_e, b_e, b_s, wall_right);

        // 砖石水平灰缝线条（左/右立面各 3 层）
        auto lerp_pt = [](SDL_FPoint a, SDL_FPoint b, float t) -> SDL_FPoint {
            return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t};
        };
        SDL_SetRenderDrawColor(renderer, 20, 18, 22, 115);
        for (int row = 1; row <= 3; ++row) {
            float f = static_cast<float>(row) * 0.25f;
            SDL_FPoint lw0 = lerp_pt(t_w, b_w, f);
            SDL_FPoint lw1 = lerp_pt(t_s, b_s, f);
            SDL_FPoint rw1 = lerp_pt(t_e, b_e, f);
            SDL_RenderLine(renderer, lw0.x, lw0.y, lw1.x, lw1.y);
            SDL_RenderLine(renderer, lw1.x, lw1.y, rw1.x, rw1.y);
        }

        // 建筑底部深色石基线与正面竖向棱边高光
        SDL_SetRenderDrawColor(renderer, 14, 14, 18, 180);
        SDL_RenderLine(renderer, b_w.x, b_w.y, b_s.x, b_s.y);
        SDL_RenderLine(renderer, b_s.x, b_s.y, b_e.x, b_e.y);
        SDL_SetRenderDrawColor(renderer, 110, 102, 92, 130);
        SDL_RenderLine(renderer, t_s.x, t_s.y, b_s.x, b_s.y);

        // 中世纪发光格栅窗（非坍塌建筑按坐标哈希点亮暖琥珀/蓝火窗光）
        if (!is_collapsed) {
            auto draw_wall_window = [&](SDL_FPoint top_a, SDL_FPoint top_b,
                                        SDL_FPoint bot_a, SDL_FPoint bot_b,
                                        bool lit, bool blue_gas) {
                float u0 = 0.34f, u1 = 0.66f;
                float v0 = 0.28f, v1 = 0.68f;
                auto sample_wall = [&](float u, float v) -> SDL_FPoint {
                    SDL_FPoint top_p = lerp_pt(top_a, top_b, u);
                    SDL_FPoint bot_p = lerp_pt(bot_a, bot_b, u);
                    return lerp_pt(top_p, bot_p, v);
                };
                SDL_FPoint w0 = sample_wall(u0, v0);
                SDL_FPoint w1 = sample_wall(u1, v0);
                SDL_FPoint w2 = sample_wall(u1, v1);
                SDL_FPoint w3 = sample_wall(u0, v1);

                SDL_FColor glass = !lit
                    ? SDL_FColor{0.07f, 0.09f, 0.13f, 0.92f}
                    : (blue_gas
                        ? SDL_FColor{0.18f, 0.78f, 0.95f, 0.88f}
                        : SDL_FColor{0.95f, 0.72f, 0.28f, 0.88f});
                draw_filled_quad(renderer, w0, w1, w2, w3, glass);

                // 窗框与十字格栅
                SDL_SetRenderDrawColor(renderer, 28, 24, 22, 220);
                SDL_RenderLine(renderer, w0.x, w0.y, w1.x, w1.y);
                SDL_RenderLine(renderer, w1.x, w1.y, w2.x, w2.y);
                SDL_RenderLine(renderer, w2.x, w2.y, w3.x, w3.y);
                SDL_RenderLine(renderer, w3.x, w3.y, w0.x, w0.y);
                SDL_FPoint mid_t = lerp_pt(w0, w1, 0.5f);
                SDL_FPoint mid_b = lerp_pt(w3, w2, 0.5f);
                SDL_FPoint mid_l = lerp_pt(w0, w3, 0.5f);
                SDL_FPoint mid_r = lerp_pt(w1, w2, 0.5f);
                SDL_RenderLine(renderer, mid_t.x, mid_t.y, mid_b.x, mid_b.y);
                SDL_RenderLine(renderer, mid_l.x, mid_l.y, mid_r.x, mid_r.y);
            };

            if ((tile_hash & 3u) != 0u) {
                bool lit_r = ((tile_hash >> 2) & 1u) != 0u;
                bool blue_r = ((tile_hash >> 4) & 3u) == 0u;
                draw_wall_window(t_s, t_e, b_s, b_e, lit_r, blue_r);
            }
            if (((tile_hash >> 3) & 3u) == 1u) {
                bool lit_l = ((tile_hash >> 5) & 1u) != 0u;
                draw_wall_window(t_w, t_s, b_w, b_s, lit_l, false);
            }
        }

        // 2. 顶部屋面 (Top Face)
        draw_filled_quad(renderer, t_n, t_e, t_s, t_w, roof_top);

        if (is_collapsed) {
            // 坍塌屋顶：深色破口与残木碎片
            SDL_FPoint p0 = lerp_pt(t_center, t_n, 0.55f);
            SDL_FPoint p1 = lerp_pt(t_center, t_e, 0.55f);
            SDL_FPoint p2 = lerp_pt(t_center, t_s, 0.55f);
            SDL_FPoint p3 = lerp_pt(t_center, t_w, 0.55f);
            draw_filled_quad(renderer, p0, p1, p2, p3, {0.10f, 0.07f, 0.06f, 0.90f});
            SDL_SetRenderDrawColor(renderer, 130, 92, 62, 220);
            SDL_RenderLine(renderer, p0.x, p0.y, p2.x, p2.y);
            SDL_RenderLine(renderer, p3.x, p3.y, p1.x, p1.y);
        } else if (is_terrace) {
            // 青铜平顶露台：女儿墙边框与地砖暗格
            SDL_FPoint i_n = lerp_pt(t_center, t_n, 0.78f);
            SDL_FPoint i_e = lerp_pt(t_center, t_e, 0.78f);
            SDL_FPoint i_s = lerp_pt(t_center, t_s, 0.78f);
            SDL_FPoint i_w = lerp_pt(t_center, t_w, 0.78f);
            draw_filled_quad(renderer, i_n, i_e, i_s, i_w, {0.35f + tint, 0.30f + tint, 0.24f + tint, 1.0f});
            SDL_SetRenderDrawColor(renderer, 160, 138, 104, 190);
            SDL_RenderLine(renderer, i_n.x, i_n.y, i_e.x, i_e.y);
            SDL_RenderLine(renderer, i_e.x, i_e.y, i_s.x, i_s.y);
            SDL_RenderLine(renderer, i_s.x, i_s.y, i_w.x, i_w.y);
            SDL_RenderLine(renderer, i_w.x, i_w.y, i_n.x, i_n.y);
        } else {
            // 达鲁基斯坦青石瓦顶：双色受光斜坡 + 瓦片纹理 + 屋脊高光
            draw_filled_tri(renderer, t_n, t_e, t_s, {0.27f + tint, 0.38f + tint, 0.53f + tint, 0.85f});
            SDL_SetRenderDrawColor(renderer, 40, 62, 90, 145);
            for (int k = 1; k <= 3; ++k) {
                float f = static_cast<float>(k) * 0.25f;
                SDL_FPoint a = lerp_pt(t_n, t_w, f);
                SDL_FPoint b = lerp_pt(t_e, t_s, f);
                SDL_RenderLine(renderer, a.x, a.y, b.x, b.y);
            }
            // 中央月光屋脊线
            SDL_SetRenderDrawColor(renderer, 145, 185, 225, 170);
            SDL_RenderLine(renderer, t_n.x, t_n.y, t_s.x, t_s.y);
        }

        // 顶部屋檐勾勒高光线
        SDL_SetRenderDrawColor(renderer, is_terrace ? 175 : 105, is_terrace ? 150 : 142, is_terrace ? 112 : 185, 215);
        SDL_RenderLine(renderer, t_n.x, t_n.y, t_e.x, t_e.y);
        SDL_RenderLine(renderer, t_e.x, t_e.y, t_s.x, t_s.y);
        SDL_RenderLine(renderer, t_s.x, t_s.y, t_w.x, t_w.y);
        SDL_RenderLine(renderer, t_w.x, t_w.y, t_n.x, t_n.y);
    }

    // 绘制阿扎斯之屋活体石屋/根须方尖碑 (AzathRootNode: 不可破坏的封印石壁与发光缠绕根须)
    static void draw_iso_azath_monolith(
        SDL_Renderer* renderer,
        float gx, float gy,
        float origin_x, float origin_y,
        float pulse
    ) {
        float h_w = TILE_W * 0.5f;
        float h_h = TILE_H * 0.5f;

        SDL_FPoint b_center = world_to_screen(gx, gy, 0.0f, origin_x, origin_y);
        SDL_FPoint t_center = world_to_screen(gx, gy, 1.15f, origin_x, origin_y);

        SDL_FPoint b_e{b_center.x + h_w, b_center.y};
        SDL_FPoint b_s{b_center.x, b_center.y + h_h};
        SDL_FPoint b_w{b_center.x - h_w, b_center.y};

        SDL_FPoint t_n{t_center.x, t_center.y - h_h};
        SDL_FPoint t_e{t_center.x + h_w, t_center.y};
        SDL_FPoint t_s{t_center.x, t_center.y + h_h};
        SDL_FPoint t_w{t_center.x - h_w, t_center.y};

        SDL_FColor wall_left{0.10f, 0.20f, 0.14f, 1.0f};
        SDL_FColor wall_right{0.16f, 0.30f, 0.21f, 1.0f};
        SDL_FColor roof_top{0.20f, 0.42f, 0.28f, 1.0f};

        draw_filled_quad(renderer, t_w, t_s, b_s, b_w, wall_left);
        draw_filled_quad(renderer, t_s, t_e, b_e, b_s, wall_right);
        draw_filled_quad(renderer, t_n, t_e, t_s, t_w, roof_top);

        // 发光的阿扎斯翡翠根须脉络
        uint8_t glow = static_cast<uint8_t>(std::clamp(165.0f + 75.0f * (0.5f + 0.5f * std::sin(pulse * 3.5f)), 0.0f, 255.0f));
        SDL_SetRenderDrawColor(renderer, 95, glow, 130, 240);
        SDL_RenderLine(renderer, t_n.x, t_n.y, t_e.x, t_e.y);
        SDL_RenderLine(renderer, t_e.x, t_e.y, t_s.x, t_s.y);
        SDL_RenderLine(renderer, t_s.x, t_s.y, t_w.x, t_w.y);
        SDL_RenderLine(renderer, t_w.x, t_w.y, t_n.x, t_n.y);
        SDL_RenderLine(renderer, b_w.x, b_w.y, t_s.x, t_s.y);
        SDL_RenderLine(renderer, b_s.x, b_s.y, t_e.x, t_e.y);
        SDL_RenderLine(renderer, b_s.x, b_s.y, t_s.x, t_s.y);
    }

    // 绘制 2.5D 风格化角色剪影立绘（地面柔光投影 + 阵营光环 + 分层斗篷/护甲/兜帽 + 专属武器 + 隐匿半透明）
    static void draw_iso_character_figure(
        SDL_Renderer* renderer,
        float gx, float gy, float gz,
        float origin_x, float origin_y,
        SDL_FColor base_color,
        char glyph,
        CharacterArchetype archetype,
        float scale,
        float pulse,
        bool is_stealthed,
        bool is_active_squad,
        bool has_frost_armor
    ) {
        SDL_FPoint ground = world_to_screen(gx, gy, gz, origin_x, origin_y);
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);

        float alpha = is_stealthed ? 0.56f : 1.0f;
        uint8_t alpha_u8 = static_cast<uint8_t>(std::clamp(alpha * 255.0f, 0.0f, 255.0f));
        float bob = std::sin(pulse * 2.2f + gx * 0.7f + gy * 1.1f) * 1.2f * scale;

        // 1. 地面柔和椭圆接触投影
        draw_filled_ellipse(renderer, ground.x, ground.y + 1.0f, 15.0f * scale, 7.5f * scale, {0.02f, 0.03f, 0.05f, 0.58f}, 12);

        // 2. 地面阵营/主角选中光环
        if (is_active_squad) {
            float ring_pulse = 1.0f + 0.08f * std::sin(pulse * 5.0f);
            draw_ellipse_outline(renderer, ground.x, ground.y + 1.0f,
                                 18.5f * scale * ring_pulse, 9.2f * scale * ring_pulse,
                                 {255, 225, 95, 235}, 16);
            draw_ellipse_outline(renderer, ground.x, ground.y + 1.0f,
                                 16.0f * scale, 8.0f * scale,
                                 {90, 240, 150, 195}, 14);
        } else if (has_frost_armor) {
            float fp = 0.75f + 0.25f * std::sin(pulse * 4.5f);
            draw_ellipse_outline(renderer, ground.x, ground.y + 1.0f,
                                 20.0f * scale, 10.0f * scale,
                                 {0, 235, 255, static_cast<uint8_t>(220.0f * fp)}, 16);
        } else if (archetype == CharacterArchetype::ImperialClaw || archetype == CharacterArchetype::ChaosDemon) {
            draw_ellipse_outline(renderer, ground.x, ground.y + 1.0f,
                                 15.5f * scale, 7.8f * scale,
                                 {225, 55, 55, static_cast<uint8_t>(145.0f * alpha)}, 12);
        }

        // 配色辅助（暗面/受光面/高光）
        SDL_FColor body_dark{base_color.r * 0.58f, base_color.g * 0.58f, base_color.b * 0.58f, alpha};
        SDL_FColor body_mid{base_color.r * 0.88f, base_color.g * 0.88f, base_color.b * 0.88f, alpha};
        SDL_FColor body_hi{std::min(1.0f, base_color.r * 1.15f + 0.08f),
                           std::min(1.0f, base_color.g * 1.15f + 0.08f),
                           std::min(1.0f, base_color.b * 1.15f + 0.08f), alpha};

        float cx = ground.x;
        float foot_y = ground.y + 1.0f;
        float h = 28.0f * scale;
        float w_shoulder = (archetype == CharacterArchetype::Kruppe ? 11.5f
                         : (archetype == CharacterArchetype::TyrantRaest ? 11.0f
                         : (archetype == CharacterArchetype::AnomanderRake ? 10.0f : 8.5f))) * scale;
        float w_hem = (archetype == CharacterArchetype::Kruppe ? 11.0f
                    : (archetype == CharacterArchetype::QuickBenMage ? 9.5f : 7.5f)) * scale;

        float hip_y = foot_y - h * 0.34f + bob * 0.3f;
        float sh_y = foot_y - h * 0.72f + bob;
        float head_y = foot_y - h * 0.90f + bob;

        // 3. 背后长剑 / 披风轮廓（雷克的德拉格尼普尔长剑）
        if (archetype == CharacterArchetype::AnomanderRake) {
            // 背后斜挎黑剑 Dragnipur
            SDL_SetRenderDrawColor(renderer, 25, 22, 36, alpha_u8);
            SDL_RenderLine(renderer, cx - 12.0f * scale, head_y - 11.0f * scale, cx + 11.0f * scale, foot_y - 2.0f * scale);
            SDL_RenderLine(renderer, cx - 11.0f * scale, head_y - 11.0f * scale, cx + 12.0f * scale, foot_y - 2.0f * scale);
            SDL_SetRenderDrawColor(renderer, 165, 130, 235, static_cast<uint8_t>(180.0f * alpha));
            SDL_RenderLine(renderer, cx - 12.0f * scale, head_y - 11.0f * scale, cx - 5.0f * scale, sh_y - 3.0f * scale);
        }

        // 4. 下摆 / 长袍 / 腿部立体剪影（左暗右亮双面着色）
        draw_filled_quad(renderer,
                         {cx - w_shoulder * 0.75f, hip_y},
                         {cx, hip_y + 1.5f * scale},
                         {cx, foot_y},
                         {cx - w_hem, foot_y - 1.5f * scale},
                         body_dark);
        draw_filled_quad(renderer,
                         {cx, hip_y + 1.5f * scale},
                         {cx + w_shoulder * 0.75f, hip_y},
                         {cx + w_hem, foot_y - 1.5f * scale},
                         {cx, foot_y},
                         body_mid);

        // 5. 躯干与斗篷肩甲（左暗面 + 右受光面）
        draw_filled_quad(renderer,
                         {cx - w_shoulder, sh_y},
                         {cx, sh_y - 1.8f * scale},
                         {cx, hip_y + 1.5f * scale},
                         {cx - w_shoulder * 0.78f, hip_y},
                         body_dark);
        draw_filled_quad(renderer,
                         {cx, sh_y - 1.8f * scale},
                         {cx + w_shoulder, sh_y},
                         {cx + w_shoulder * 0.78f, hip_y},
                         {cx, hip_y + 1.5f * scale},
                         body_hi);

        // 胸前斜挂弹药带 / 领口腰带装饰
        if (archetype == CharacterArchetype::FiddlerSapper) {
            SDL_SetRenderDrawColor(renderer, 95, 62, 32, alpha_u8);
            SDL_RenderLine(renderer, cx - w_shoulder * 0.7f, sh_y, cx + w_shoulder * 0.7f, hip_y);
            SDL_FRect satchel{cx + w_shoulder * 0.35f, hip_y - 3.0f * scale, 5.5f * scale, 6.0f * scale};
            SDL_SetRenderDrawColor(renderer, 145, 92, 42, alpha_u8);
            SDL_RenderFillRect(renderer, &satchel);
        } else if (archetype == CharacterArchetype::Kruppe) {
            // 金色宽腰带
            SDL_SetRenderDrawColor(renderer, 250, 210, 80, alpha_u8);
            SDL_RenderLine(renderer, cx - w_shoulder * 0.85f, hip_y, cx + w_shoulder * 0.85f, hip_y);
            SDL_RenderLine(renderer, cx - w_shoulder * 0.85f, hip_y + 1.0f, cx + w_shoulder * 0.85f, hip_y + 1.0f);
        } else {
            // 细腰带高光
            SDL_SetRenderDrawColor(renderer, 230, 210, 155, static_cast<uint8_t>(165.0f * alpha));
            SDL_RenderLine(renderer, cx - w_shoulder * 0.65f, hip_y, cx + w_shoulder * 0.65f, hip_y);
        }

        // 6. 头部与标志性头饰/兜帽
        float head_r = 4.8f * scale;
        if (archetype == CharacterArchetype::KalamAssassin ||
            archetype == CharacterArchetype::ImperialClaw ||
            archetype == CharacterArchetype::CrokusThief) {
            // 尖顶刺客兜帽 + 阴影脸部
            draw_filled_tri(renderer,
                            {cx, head_y - head_r * 1.45f},
                            {cx + head_r * 1.35f, head_y + head_r * 0.8f},
                            {cx - head_r * 1.35f, head_y + head_r * 0.8f},
                            body_mid);
            draw_filled_ellipse(renderer, cx, head_y + 0.5f * scale, head_r * 0.68f, head_r * 0.72f, {0.06f, 0.07f, 0.10f, alpha}, 8);
            // 暗影中微亮双眼
            SDL_SetRenderDrawColor(renderer,
                                   archetype == CharacterArchetype::ImperialClaw ? 255 : 185,
                                   archetype == CharacterArchetype::ImperialClaw ? 90 : 245,
                                   archetype == CharacterArchetype::ImperialClaw ? 90 : 210,
                                   alpha_u8);
            SDL_FRect eye_l{cx - 2.0f * scale, head_y, 1.4f * scale, 1.2f * scale};
            SDL_FRect eye_r{cx + 0.8f * scale, head_y, 1.4f * scale, 1.2f * scale};
            SDL_RenderFillRect(renderer, &eye_l);
            SDL_RenderFillRect(renderer, &eye_r);
        } else if (archetype == CharacterArchetype::TyrantRaest) {
            // 杰古特暴君冰晶头冠与寒冰之眼
            draw_filled_ellipse(renderer, cx, head_y, head_r * 1.1f, head_r * 1.15f, {0.42f, 0.88f, 0.98f, alpha}, 10);
            draw_filled_tri(renderer, {cx - 5.0f * scale, head_y - 2.0f * scale},
                            {cx - 7.5f * scale, head_y - 10.0f * scale},
                            {cx - 1.5f * scale, head_y - 3.5f * scale}, {0.75f, 0.96f, 1.0f, alpha});
            draw_filled_tri(renderer, {cx + 5.0f * scale, head_y - 2.0f * scale},
                            {cx + 7.5f * scale, head_y - 10.0f * scale},
                            {cx + 1.5f * scale, head_y - 3.5f * scale}, {0.75f, 0.96f, 1.0f, alpha});
            draw_filled_tri(renderer, {cx, head_y - 11.0f * scale},
                            {cx + 2.5f * scale, head_y - 3.5f * scale},
                            {cx - 2.5f * scale, head_y - 3.5f * scale}, {0.85f, 1.0f, 1.0f, alpha});
        } else if (archetype == CharacterArchetype::AnomanderRake) {
            // 提斯·安迪尔银白长发 + 黑曜石皮肤
            draw_filled_tri(renderer, {cx, head_y - head_r * 1.1f},
                            {cx + head_r * 1.5f, sh_y + 5.0f * scale},
                            {cx - head_r * 1.5f, sh_y + 5.0f * scale}, {0.82f, 0.86f, 0.92f, alpha * 0.9f});
            draw_filled_ellipse(renderer, cx, head_y, head_r * 0.95f, head_r, {0.10f, 0.09f, 0.14f, alpha}, 10);
        } else if (archetype == CharacterArchetype::FiddlerSapper || archetype == CharacterArchetype::CityGuard) {
            // 钢盔造型
            draw_filled_ellipse(renderer, cx, head_y + 0.5f * scale, head_r * 0.92f, head_r * 0.92f, {0.82f, 0.68f, 0.56f, alpha}, 10);
            draw_filled_quad(renderer,
                             {cx - head_r * 1.15f, head_y - 1.0f * scale},
                             {cx + head_r * 1.15f, head_y - 1.0f * scale},
                             {cx + head_r * 0.85f, head_y - head_r * 1.15f},
                             {cx - head_r * 0.85f, head_y - head_r * 1.15f},
                             {0.62f, 0.66f, 0.72f, alpha});
        } else if (archetype == CharacterArchetype::ChaosDemon) {
            // 弯角虚空恶魔
            draw_filled_ellipse(renderer, cx, head_y, head_r, head_r, {0.26f, 0.08f, 0.36f, alpha}, 10);
            draw_filled_tri(renderer, {cx - 3.0f * scale, head_y - 2.0f * scale},
                            {cx - 8.5f * scale, head_y - 9.0f * scale},
                            {cx - 1.0f * scale, head_y - 4.0f * scale}, {0.95f, 0.35f, 0.98f, alpha});
            draw_filled_tri(renderer, {cx + 3.0f * scale, head_y - 2.0f * scale},
                            {cx + 8.5f * scale, head_y - 9.0f * scale},
                            {cx + 1.0f * scale, head_y - 4.0f * scale}, {0.95f, 0.35f, 0.98f, alpha});
        } else if (archetype == CharacterArchetype::TlanImass) {
            // 风化骷髅首级
            draw_filled_ellipse(renderer, cx, head_y, head_r * 0.9f, head_r, {0.88f, 0.84f, 0.72f, alpha}, 10);
        } else {
            // 通用 / 快本 / 克鲁普头部
            SDL_FColor skin = (archetype == CharacterArchetype::QuickBenMage)
                ? SDL_FColor{0.36f, 0.25f, 0.20f, alpha}
                : SDL_FColor{0.86f, 0.72f, 0.58f, alpha};
            draw_filled_ellipse(renderer, cx, head_y, head_r * 0.95f, head_r * 0.95f, skin, 10);
            if (archetype == CharacterArchetype::Kruppe) {
                draw_filled_ellipse(renderer, cx, head_y - head_r * 0.65f, head_r * 1.15f, head_r * 0.45f, {0.85f, 0.22f, 0.22f, alpha}, 8);
            }
        }

        // 7. 专属武器与法器
        if (archetype == CharacterArchetype::KalamAssassin) {
            // 双弯刀：右手奥塔拉尔锈红刀锋，左手精钢短刃
            SDL_SetRenderDrawColor(renderer, 235, 110, 45, alpha_u8);
            SDL_RenderLine(renderer, cx + w_shoulder * 0.8f, hip_y, cx + w_shoulder * 1.75f, sh_y + 2.0f * scale);
            SDL_RenderLine(renderer, cx + w_shoulder * 0.8f, hip_y + 1.0f, cx + w_shoulder * 1.75f, sh_y + 3.0f * scale);
            SDL_SetRenderDrawColor(renderer, 200, 215, 230, alpha_u8);
            SDL_RenderLine(renderer, cx - w_shoulder * 0.8f, hip_y, cx - w_shoulder * 1.65f, hip_y + 5.0f * scale);
        } else if (archetype == CharacterArchetype::QuickBenMage) {
            // 高法杖 + 悬浮紫青沃伦法球
            float sx = cx + w_shoulder * 1.05f;
            SDL_SetRenderDrawColor(renderer, 155, 118, 72, alpha_u8);
            SDL_RenderLine(renderer, sx, foot_y - 1.0f, sx + 1.5f * scale, head_y - 7.0f * scale);
            float orb_g = 0.7f + 0.3f * std::sin(pulse * 5.0f);
            draw_filled_ellipse(renderer, sx + 1.5f * scale, head_y - 8.5f * scale, 4.2f * scale, 4.2f * scale,
                                {0.65f, 0.32f, 1.0f, 0.55f * orb_g * alpha}, 10);
            draw_filled_ellipse(renderer, sx + 1.5f * scale, head_y - 8.5f * scale, 2.2f * scale, 2.2f * scale,
                                {0.65f, 0.95f, 1.0f, alpha}, 8);
        } else if (archetype == CharacterArchetype::ImperialClaw) {
            SDL_SetRenderDrawColor(renderer, 245, 95, 95, alpha_u8);
            SDL_RenderLine(renderer, cx + w_shoulder * 0.8f, hip_y, cx + w_shoulder * 1.65f, sh_y + 3.0f * scale);
            SDL_RenderLine(renderer, cx - w_shoulder * 0.8f, hip_y, cx - w_shoulder * 1.6f, sh_y + 4.0f * scale);
        } else if (archetype == CharacterArchetype::CityGuard) {
            // 长矛与圆盾
            SDL_SetRenderDrawColor(renderer, 185, 195, 210, alpha_u8);
            SDL_RenderLine(renderer, cx + w_shoulder * 1.1f, foot_y, cx + w_shoulder * 1.1f, head_y - 9.0f * scale);
            draw_filled_ellipse(renderer, cx - w_shoulder * 0.9f, hip_y - 2.0f * scale, 4.2f * scale, 5.2f * scale,
                                {0.48f, 0.56f, 0.66f, alpha}, 10);
        } else if (archetype == CharacterArchetype::TlanImass) {
            // 燧石长刀
            SDL_SetRenderDrawColor(renderer, 225, 220, 200, alpha_u8);
            SDL_RenderLine(renderer, cx + w_shoulder * 0.8f, hip_y, cx + w_shoulder * 1.9f, sh_y - 4.0f * scale);
        }

        // 8. 胸口紧凑身份徽章字母（保留战术可读性）
        SDL_FRect badge{cx - 5.5f, sh_y + 1.5f * scale, 11.0f, 11.0f};
        SDL_SetRenderDrawColor(renderer, 12, 16, 24, static_cast<uint8_t>(215.0f * alpha));
        SDL_RenderFillRect(renderer, &badge);
        SDL_SetRenderDrawColor(renderer, 235, 212, 145, static_cast<uint8_t>(235.0f * alpha));
        SDL_RenderRect(renderer, &badge);
        draw_mini_glyph(renderer, glyph, cx - 3.0f, sh_y + 3.0f * scale, {255, 255, 255, alpha_u8});

        // 9. 隐匿状态头顶暗影菱形标记
        if (is_stealthed) {
            float sy = head_y - head_r * 1.9f;
            SDL_SetRenderDrawColor(renderer, 130, 235, 255, 210);
            SDL_RenderLine(renderer, cx, sy - 4.0f, cx + 4.0f, sy);
            SDL_RenderLine(renderer, cx + 4.0f, sy, cx, sy + 4.0f);
            SDL_RenderLine(renderer, cx, sy + 4.0f, cx - 4.0f, sy);
            SDL_RenderLine(renderer, cx - 4.0f, sy, cx, sy - 4.0f);
        }
    }

    // 兼容旧调用接口：转发至 2.5D 角色立绘
    static void draw_iso_character_token(
        SDL_Renderer* renderer,
        float gx, float gy, float gz,
        float origin_x, float origin_y,
        SDL_FColor base_color,
        char glyph,
        float scale = 1.0f
    ) {
        draw_iso_character_figure(renderer, gx, gy, gz, origin_x, origin_y,
                                  base_color, glyph, CharacterArchetype::Generic,
                                  scale, 0.0f, false, false, false);
    }

    // 绘制工兵布设的莫兰斯定向地雷 (Sapper Directional Mine)
    static void draw_iso_sapper_mine(
        SDL_Renderer* renderer,
        float gx, float gy, float gz,
        float origin_x, float origin_y,
        float pulse
    ) {
        SDL_FPoint ground = world_to_screen(gx, gy, gz, origin_x, origin_y);
        SDL_FRect mine_base{ground.x - 8.0f, ground.y - 4.0f, 16.0f, 8.0f};
        SDL_SetRenderDrawColor(renderer, 26, 30, 36, 255);
        SDL_RenderFillRect(renderer, &mine_base);
        SDL_SetRenderDrawColor(renderer, 80, 85, 90, 255);
        SDL_RenderRect(renderer, &mine_base);

        // 闪烁的炼金激活指示灯 (Primer LED)
        float blink = 0.5f + 0.5f * std::sin(pulse * 9.0f);
        SDL_FRect primer_led{ground.x - 2.0f, ground.y - 2.0f, 4.0f, 4.0f};
        SDL_SetRenderDrawColor(renderer, 255, 40, 40, static_cast<uint8_t>(std::clamp(255.0f * blink, 0.0f, 255.0f)));
        SDL_RenderFillRect(renderer, &primer_led);
    }

    // 绘制异界空间撕裂维度旋涡 (Dynamic Warren Rift)
    static void draw_iso_warren_rift(
        SDL_Renderer* renderer,
        float gx, float gy, float gz,
        float origin_x, float origin_y,
        uint8_t rift_type,
        float pulse
    ) {
        SDL_FPoint ground = world_to_screen(gx, gy, gz, origin_x, origin_y);
        float r_screen = (TILE_W * 0.9f) + 4.0f * std::sin(pulse * 4.5f);

        SDL_FColor center_col{0.75f, 0.15f, 0.95f, 0.65f};
        SDL_FColor edge_col{0.35f, 0.05f, 0.55f, 0.0f};
        if (rift_type == 1) {
            center_col = {0.05f, 0.05f, 0.18f, 0.85f};
            edge_col = {0.15f, 0.15f, 0.35f, 0.0f};
        } else if (rift_type == 2) {
            center_col = {0.95f, 0.65f, 0.12f, 0.75f};
            edge_col = {0.85f, 0.25f, 0.05f, 0.0f};
        }

        constexpr int SEGMENTS = 14;
        std::vector<SDL_Vertex> verts;
        verts.push_back({ground, center_col, {0.0f, 0.0f}});
        for (int i = 0; i <= SEGMENTS; ++i) {
            float angle = (static_cast<float>(i) * 2.0f * 3.14159f) / static_cast<float>(SEGMENTS) + (pulse * 2.5f);
            float px = ground.x + std::cos(angle) * r_screen;
            float py = ground.y + std::sin(angle) * (r_screen * 0.5f);
            verts.push_back({{px, py}, edge_col, {0.0f, 0.0f}});
        }
        std::vector<int> idx;
        for (int i = 1; i <= SEGMENTS; ++i) {
            idx.push_back(0);
            idx.push_back(i);
            idx.push_back(i + 1);
        }
        SDL_RenderGeometry(renderer, nullptr, verts.data(), static_cast<int>(verts.size()),
                           idx.data(), static_cast<int>(idx.size()));

        SDL_FRect core{ground.x - 3.0f, ground.y - 12.0f, 6.0f, 24.0f};
        SDL_SetRenderDrawColor(renderer, 10, 5, 18, 255);
        SDL_RenderFillRect(renderer, &core);
        SDL_SetRenderDrawColor(renderer, 220, 160, 255, 200);
        SDL_RenderRect(renderer, &core);
    }

    // 绘制下水道与地下墓穴铸铁铁格栅 (Sewer Grate Stairs)
    static void draw_iso_sewer_grate(
        SDL_Renderer* renderer,
        float gx, float gy, float gz,
        float origin_x, float origin_y
    ) {
        SDL_FPoint p = world_to_screen(gx, gy, gz, origin_x, origin_y);
        SDL_FRect grate_base{p.x - 14.0f, p.y - 7.0f, 28.0f, 14.0f};
        SDL_SetRenderDrawColor(renderer, 10, 12, 16, 240);
        SDL_RenderFillRect(renderer, &grate_base);
        SDL_SetRenderDrawColor(renderer, 100, 95, 85, 255);
        SDL_RenderRect(renderer, &grate_base);
        for (float ox = -10.0f; ox <= 10.0f; ox += 4.0f) {
            SDL_RenderLine(renderer, p.x + ox, p.y - 7.0f, p.x + ox, p.y + 7.0f);
        }
        SDL_RenderLine(renderer, p.x - 14.0f, p.y, p.x + 14.0f, p.y);
    }

    // 绘制地下墓穴高压易爆瓦斯气云 (Combustible Gas Cloud)
    static void draw_iso_gas_cloud(
        SDL_Renderer* renderer,
        float gx, float gy, float gz,
        float origin_x, float origin_y,
        float concentration,
        float pulse
    ) {
        SDL_FPoint ground = world_to_screen(gx, gy, gz, origin_x, origin_y);
        float r_screen = (TILE_W * 0.75f) + 3.0f * std::sin(pulse * 2.5f + (gx + gy));

        SDL_FColor center_col{0.10f, 0.85f, 0.70f, std::min(0.55f, concentration / 140.0f)};
        SDL_FColor edge_col{0.05f, 0.35f, 0.30f, 0.0f};

        constexpr int SEGMENTS = 12;
        std::vector<SDL_Vertex> verts;
        verts.push_back({ground, center_col, {0.0f, 0.0f}});
        for (int i = 0; i <= SEGMENTS; ++i) {
            float angle = (static_cast<float>(i) * 2.0f * 3.14159f) / static_cast<float>(SEGMENTS);
            float px = ground.x + std::cos(angle) * r_screen;
            float py = ground.y + std::sin(angle) * (r_screen * 0.5f);
            verts.push_back({{px, py}, edge_col, {0.0f, 0.0f}});
        }
        std::vector<int> idx;
        for (int i = 1; i <= SEGMENTS; ++i) {
            idx.push_back(0);
            idx.push_back(i);
            idx.push_back(i + 1);
        }
        SDL_RenderGeometry(renderer, nullptr, verts.data(), static_cast<int>(verts.size()),
                           idx.data(), static_cast<int>(idx.size()));
    }

    // 绘制地下墓穴玄武岩古老坚壁 (Catacomb Subterranean Wall)
    static void draw_iso_catacomb_wall(
        SDL_Renderer* renderer,
        float gx, float gy,
        float origin_x, float origin_y
    ) {
        float gz = -1.0f;
        SDL_FPoint b_n = world_to_screen(gx, gy, gz, origin_x, origin_y);
        SDL_FPoint b_e = world_to_screen(gx + 1.0f, gy, gz, origin_x, origin_y);
        SDL_FPoint b_s = world_to_screen(gx + 1.0f, gy + 1.0f, gz, origin_x, origin_y);
        SDL_FPoint b_w = world_to_screen(gx, gy + 1.0f, gz, origin_x, origin_y);

        float wall_h = 24.0f;
        SDL_FPoint t_n = {b_n.x, b_n.y - wall_h};
        SDL_FPoint t_e = {b_e.x, b_e.y - wall_h};
        SDL_FPoint t_s = {b_s.x, b_s.y - wall_h};
        SDL_FPoint t_w = {b_w.x, b_w.y - wall_h};

        SDL_FColor side_color{0.07f, 0.08f, 0.10f, 1.0f};
        SDL_FColor top_color{0.13f, 0.15f, 0.18f, 1.0f};

        draw_filled_quad(renderer, t_w, t_s, b_s, b_w, side_color);
        draw_filled_quad(renderer, t_s, t_e, b_e, b_s, side_color);
        draw_filled_quad(renderer, t_n, t_e, t_s, t_w, top_color);

        SDL_SetRenderDrawColor(renderer, 50, 60, 75, 180);
        SDL_RenderLine(renderer, t_w.x, t_w.y, t_s.x, t_s.y);
        SDL_RenderLine(renderer, t_s.x, t_s.y, t_e.x, t_e.y);
    }

    // 绘制 2.5D 升级版达鲁基斯坦铸铁蓝火路灯与双层蓝光漫射光晕
    static void draw_iso_blue_gas_lamp(
        SDL_Renderer* renderer,
        float gx, float gy,
        float origin_x, float origin_y,
        float pulse
    ) {
        SDL_FPoint ground = world_to_screen(gx, gy, 0.0f, origin_x, origin_y);
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);

        // 1. 地面双层呼吸蓝光漫射 (Outer indigo + inner bright cyan pool)
        float glow_radius = (TILE_W * 1.75f) + 4.5f * std::sin(pulse * 3.8f);
        SDL_FColor glow_center{0.0f, 0.88f, 1.0f, 0.34f};
        SDL_FColor glow_edge{0.0f, 0.18f, 0.58f, 0.0f};

        constexpr int SEGMENTS = 12;
        std::vector<SDL_Vertex> light_verts;
        light_verts.push_back({ground, glow_center, {0.0f, 0.0f}});
        for (int i = 0; i <= SEGMENTS; ++i) {
            float angle = (static_cast<float>(i) * 2.0f * 3.14159f) / static_cast<float>(SEGMENTS);
            float px = ground.x + std::cos(angle) * glow_radius;
            float py = ground.y + std::sin(angle) * (glow_radius * 0.5f);
            light_verts.push_back({{px, py}, glow_edge, {0.0f, 0.0f}});
        }
        std::vector<int> light_idx;
        for (int i = 1; i <= SEGMENTS; ++i) {
            light_idx.push_back(0);
            light_idx.push_back(i);
            light_idx.push_back(i + 1);
        }
        SDL_RenderGeometry(renderer, nullptr, light_verts.data(), static_cast<int>(light_verts.size()),
                           light_idx.data(), static_cast<int>(light_idx.size()));

        // 2. 铸铁底座与灯柱
        draw_filled_ellipse(renderer, ground.x, ground.y, 6.0f, 3.0f, {0.10f, 0.12f, 0.16f, 0.95f}, 8);
        float lamp_top_y = ground.y - 34.0f;
        SDL_SetRenderDrawColor(renderer, 46, 54, 66, 255);
        SDL_RenderLine(renderer, ground.x, ground.y, ground.x, lamp_top_y);
        SDL_RenderLine(renderer, ground.x - 1.0f, ground.y, ground.x - 1.0f, lamp_top_y);
        // 顶部锻铁灯罩与横梁
        SDL_SetRenderDrawColor(renderer, 72, 84, 100, 255);
        SDL_RenderLine(renderer, ground.x - 5.0f, lamp_top_y + 2.0f, ground.x + 5.0f, lamp_top_y + 2.0f);
        draw_filled_tri(renderer, {ground.x, lamp_top_y - 10.0f},
                        {ground.x + 6.0f, lamp_top_y - 5.0f},
                        {ground.x - 6.0f, lamp_top_y - 5.0f}, {0.16f, 0.20f, 0.26f, 1.0f});

        // 3. 蓝火灯芯外晕与炽白核心
        float flame_glow = 0.80f + 0.20f * std::sin(pulse * 6.0f);
        draw_filled_ellipse(renderer, ground.x, lamp_top_y - 2.0f, 9.0f * flame_glow, 9.0f * flame_glow,
                            {0.0f, 0.82f, 1.0f, 0.28f}, 10);
        SDL_FRect flame_core{ground.x - 3.5f, lamp_top_y - 5.0f, 7.0f, 8.0f};
        SDL_SetRenderDrawColor(renderer, 0, 230, 255, static_cast<uint8_t>(std::clamp(255.0f * flame_glow, 0.0f, 255.0f)));
        SDL_RenderFillRect(renderer, &flame_core);

        SDL_FRect flame_hotspot{ground.x - 1.8f, lamp_top_y - 3.5f, 3.6f, 5.0f};
        SDL_SetRenderDrawColor(renderer, 235, 255, 255, 255);
        SDL_RenderFillRect(renderer, &flame_hotspot);
    }

    // 绘制奥塔拉尔（Otataral）反魔力场绝死光环 (生锈赭红微光脉冲)
    static void draw_iso_otataral_field(
        SDL_Renderer* renderer,
        float gx, float gy, float gz,
        float origin_x, float origin_y,
        float radius,
        float pulse
    ) {
        SDL_FPoint ground = world_to_screen(gx, gy, gz, origin_x, origin_y);

        float r_screen = (radius * TILE_W * 0.65f) + 2.0f * std::sin(pulse * 3.5f);
        SDL_FColor center_col{0.80f, 0.30f, 0.10f, 0.35f};
        SDL_FColor edge_col{0.60f, 0.20f, 0.05f, 0.0f};

        constexpr int SEGMENTS = 16;
        std::vector<SDL_Vertex> verts;
        verts.push_back({ground, center_col, {0.0f, 0.0f}});
        for (int i = 0; i <= SEGMENTS; ++i) {
            float angle = (static_cast<float>(i) * 2.0f * 3.14159f) / static_cast<float>(SEGMENTS);
            float px = ground.x + std::cos(angle) * r_screen;
            float py = ground.y + std::sin(angle) * (r_screen * 0.5f);
            verts.push_back({{px, py}, edge_col, {0.0f, 0.0f}});
        }
        std::vector<int> idx;
        for (int i = 1; i <= SEGMENTS; ++i) {
            idx.push_back(0);
            idx.push_back(i);
            idx.push_back(i + 1);
        }
        SDL_RenderGeometry(renderer, nullptr, verts.data(), static_cast<int>(verts.size()),
                           idx.data(), static_cast<int>(idx.size()));

        SDL_SetRenderDrawColor(renderer, 210, 80, 30, 160);
        for (int i = 0; i < SEGMENTS; ++i) {
            float a1 = (static_cast<float>(i) * 2.0f * 3.14159f) / static_cast<float>(SEGMENTS);
            float a2 = (static_cast<float>(i + 1) * 2.0f * 3.14159f) / static_cast<float>(SEGMENTS);
            SDL_RenderLine(renderer,
                           ground.x + std::cos(a1) * r_screen, ground.y + std::sin(a1) * (r_screen * 0.5f),
                           ground.x + std::cos(a2) * r_screen, ground.y + std::sin(a2) * (r_screen * 0.5f));
        }
    }

private:
    static void draw_mini_glyph(SDL_Renderer* renderer, char glyph, float cx, float cy, SDL_Color col) {
        SDL_SetRenderDrawColor(renderer, col.r, col.g, col.b, col.a);
        if (glyph == 'K') {
            SDL_RenderLine(renderer, cx, cy, cx, cy + 7.0f);
            SDL_RenderLine(renderer, cx, cy + 3.5f, cx + 5.0f, cy);
            SDL_RenderLine(renderer, cx, cy + 3.5f, cx + 5.0f, cy + 7.0f);
        } else if (glyph == 'Q') {
            SDL_FRect q{cx, cy, 5.0f, 6.0f};
            SDL_RenderRect(renderer, &q);
            SDL_RenderLine(renderer, cx + 3.0f, cy + 4.5f, cx + 6.0f, cy + 7.5f);
        } else if (glyph == 'F') {
            SDL_RenderLine(renderer, cx, cy, cx, cy + 7.0f);
            SDL_RenderLine(renderer, cx, cy, cx + 5.0f, cy);
            SDL_RenderLine(renderer, cx, cy + 3.5f, cx + 4.0f, cy + 3.5f);
        } else if (glyph == 'C') {
            SDL_RenderLine(renderer, cx + 5.0f, cy, cx, cy);
            SDL_RenderLine(renderer, cx, cy, cx, cy + 7.0f);
            SDL_RenderLine(renderer, cx, cy + 7.0f, cx + 5.0f, cy + 7.0f);
        } else if (glyph == 'R') {
            SDL_RenderLine(renderer, cx, cy, cx, cy + 7.0f);
            SDL_RenderLine(renderer, cx, cy, cx + 5.0f, cy);
            SDL_RenderLine(renderer, cx + 5.0f, cy, cx + 5.0f, cy + 3.5f);
            SDL_RenderLine(renderer, cx, cy + 3.5f, cx + 5.0f, cy + 3.5f);
            SDL_RenderLine(renderer, cx + 2.0f, cy + 3.5f, cx + 5.0f, cy + 7.0f);
        } else if (glyph == 'P') {
            SDL_RenderLine(renderer, cx, cy, cx, cy + 7.0f);
            SDL_RenderLine(renderer, cx, cy, cx + 5.0f, cy);
            SDL_RenderLine(renderer, cx + 5.0f, cy, cx + 5.0f, cy + 3.5f);
            SDL_RenderLine(renderer, cx, cy + 3.5f, cx + 5.0f, cy + 3.5f);
        } else if (glyph == 'O') {
            SDL_FRect o{cx, cy, 5.0f, 7.0f};
            SDL_RenderRect(renderer, &o);
        } else if (glyph == 'A') {
            SDL_RenderLine(renderer, cx + 2.5f, cy, cx, cy + 7.0f);
            SDL_RenderLine(renderer, cx + 2.5f, cy, cx + 5.0f, cy + 7.0f);
            SDL_RenderLine(renderer, cx + 1.0f, cy + 4.5f, cx + 4.0f, cy + 4.5f);
        } else if (glyph == 'G') {
            SDL_RenderLine(renderer, cx + 5.0f, cy, cx, cy);
            SDL_RenderLine(renderer, cx, cy, cx, cy + 7.0f);
            SDL_RenderLine(renderer, cx, cy + 7.0f, cx + 5.0f, cy + 7.0f);
            SDL_RenderLine(renderer, cx + 5.0f, cy + 3.5f, cx + 5.0f, cy + 7.0f);
            SDL_RenderLine(renderer, cx + 2.5f, cy + 3.5f, cx + 5.0f, cy + 3.5f);
        } else if (glyph == 'T') {
            SDL_RenderLine(renderer, cx, cy, cx + 5.0f, cy);
            SDL_RenderLine(renderer, cx + 2.5f, cy, cx + 2.5f, cy + 7.0f);
        } else if (glyph == 'D') {
            SDL_RenderLine(renderer, cx, cy, cx, cy + 7.0f);
            SDL_RenderLine(renderer, cx, cy, cx + 4.0f, cy + 2.0f);
            SDL_RenderLine(renderer, cx + 4.0f, cy + 2.0f, cx + 4.0f, cy + 5.0f);
            SDL_RenderLine(renderer, cx + 4.0f, cy + 5.0f, cx, cy + 7.0f);
        }
    }
};

} // namespace Malazan
