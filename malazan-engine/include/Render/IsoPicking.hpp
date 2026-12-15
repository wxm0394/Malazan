#pragma once
#include "Core/Types.hpp"
#include <cmath>
#include <cstdint>
#include <optional>
#include <utility>

namespace Malazan {

// 通用 2D UI 点击命中区域（零 SDL 依赖，便于无头回归测试）
struct UiHitBox {
    float x{0.0f};
    float y{0.0f};
    float w{0.0f};
    float h{0.0f};
    uint32_t action_key{0}; // 对应 SDL_Keycode 或自定义动作码
    int32_t payload{0};     // 可选参数（如对话选项索引、区块索引等）

    [[nodiscard]] bool contains(float mx, float my) const {
        return mx >= x && mx <= (x + w) && my >= y && my <= (y + h);
    }
};

// 2.5D 等距投影与屏幕反向拾取纯数学工具（零 SDL 依赖）
struct IsoPicking {
    static constexpr float TILE_W = 54.0f;
    static constexpr float TILE_H = 27.0f;
    static constexpr float ELEVATION_STEP = 36.0f;
    static constexpr float DEFAULT_ORIGIN_X = 440.0f;
    static constexpr float DEFAULT_ORIGIN_Y = 120.0f;

    static constexpr float elevation_to_z(ElevationLevel elev) {
        if (elev == ElevationLevel::Rooftop) return 1.0f;
        if (elev == ElevationLevel::Underground) return -1.0f;
        return 0.0f;
    }

    static std::pair<float, float> world_to_screen(
        float gx, float gy, float gz,
        float origin_x = DEFAULT_ORIGIN_X,
        float origin_y = DEFAULT_ORIGIN_Y
    ) {
        float sx = (gx - gy) * (TILE_W * 0.5f) + origin_x;
        float sy = (gx + gy) * (TILE_H * 0.5f) - (gz * ELEVATION_STEP) + origin_y;
        return {sx, sy};
    }

    static Vec2i screen_to_world(
        float sx, float sy, float gz,
        float origin_x = DEFAULT_ORIGIN_X,
        float origin_y = DEFAULT_ORIGIN_Y
    ) {
        float dx = (sx - origin_x) / (TILE_W * 0.5f);
        float dy = (sy - origin_y + gz * ELEVATION_STEP) / (TILE_H * 0.5f);
        float fgx = (dx + dy) * 0.5f;
        float fgy = (dy - dx) * 0.5f;
        return {
            static_cast<int32_t>(std::lround(fgx)),
            static_cast<int32_t>(std::lround(fgy))
        };
    }
};

// 跨区块小地图布局与点击拾取几何（左下角悬浮面板，零 SDL 依赖）
struct MinimapGeometry {
    static constexpr float PANEL_X = 16.0f;
    static constexpr float PANEL_W = 266.0f;
    static constexpr float PANEL_H = 236.0f;
    static constexpr float TAB_Y_OFFSET = 22.0f;
    static constexpr float TAB_H = 20.0f;
    static constexpr float GRID_X_OFFSET = 43.0f;
    static constexpr float GRID_Y_OFFSET = 48.0f;
    static constexpr float GRID_SIZE = 180.0f; // 20x20 网格每格 9px

    static float panel_y(int viewport_height) {
        return static_cast<float>(viewport_height) - PANEL_H - 12.0f;
    }

    static bool in_panel(float mx, float my, int viewport_height) {
        float py = panel_y(viewport_height);
        return mx >= PANEL_X && mx <= (PANEL_X + PANEL_W) && my >= py && my <= (py + PANEL_H);
    }

    // 返回命中的区块标签页索引 (0=客栈, 1=古墓, 2=丘陵, 3=庄园, 4=蓝湖)，未命中返回 -1
    static int sector_tab_at(float mx, float my, int viewport_height) {
        float py = panel_y(viewport_height) + TAB_Y_OFFSET;
        if (my < py || my > py + TAB_H) return -1;
        float tab_w = (PANEL_W - 16.0f) / 5.0f;
        for (int i = 0; i < 5; ++i) {
            float tx = PANEL_X + 8.0f + static_cast<float>(i) * tab_w;
            if (mx >= tx && mx < tx + tab_w - 2.0f) {
                return i;
            }
        }
        return -1;
    }

    // 将小地图网格内的鼠标点击转换为地图格坐标 (gx, gy)
    static std::optional<Vec2i> grid_coord_at(
        float mx, float my, int viewport_height, int32_t map_w, int32_t map_h
    ) {
        if (map_w <= 0 || map_h <= 0) return std::nullopt;
        float gx0 = PANEL_X + GRID_X_OFFSET;
        float gy0 = panel_y(viewport_height) + GRID_Y_OFFSET;
        if (mx < gx0 || mx >= gx0 + GRID_SIZE || my < gy0 || my >= gy0 + GRID_SIZE) {
            return std::nullopt;
        }
        float cell_w = GRID_SIZE / static_cast<float>(map_w);
        float cell_h = GRID_SIZE / static_cast<float>(map_h);
        int32_t tx = static_cast<int32_t>((mx - gx0) / cell_w);
        int32_t ty = static_cast<int32_t>((my - gy0) / cell_h);
        if (tx < 0 || tx >= map_w || ty < 0 || ty >= map_h) return std::nullopt;
        return Vec2i{tx, ty};
    }
};

} // namespace Malazan
