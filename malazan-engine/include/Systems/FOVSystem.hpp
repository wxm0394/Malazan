#pragma once
#include "Core/Types.hpp"
#include "Core/WorldState.hpp"
#include "World/DarujhistanMap.hpp"
#include <vector>
#include <cmath>

namespace Malazan {

enum class VisibilityState : uint8_t {
    Unexplored, // 未探索（完全黑雾，不显示地形与实体）
    Explored,   // 记忆区（已知地形，呈暗淡灰度，不显示敌对活动实体）
    Visible     // 视线内（当前完全可见，全彩高光与动态光影）
};

class FOVSystem {
public:
    // OpenXcom 风格沿途累积遮蔽阈值：射线经过多格瓦斯云/蓝火烟雾，累积遮蔽度 >= 100 时后方视野被遮断
    static constexpr float OBSCURATION_THRESHOLD = 100.0f;

    // 计算单格环境的视线遮蔽贡献（蓝火瓦斯浓度 + 燃烧火墙烟雾）
    [[nodiscard]] static float tile_obscuration(
        Vec2i coord,
        ElevationLevel elev,
        const WorldState* state,
        SectorId sector
    ) {
        if (!state) return 0.0f;
        float obs = 0.0f;
        for (const auto& g : state->hazards.active_gas_clouds) {
            if (g.sector != sector || g.pos != coord || g.concentration <= 0.0f) continue;
            if (g.elev == elev) {
                // 标准浓度 80 贡献 52 遮蔽度：单格仍可看穿，连续穿越 2 格及以上累积 >= 100 截断视线
                obs += g.concentration * 0.65f;
            } else if (elev == ElevationLevel::Rooftop && g.elev == ElevationLevel::Street) {
                // 街面浓瓦斯上涌对屋顶俯瞰产生部分朦胧遮蔽
                obs += g.concentration * 0.30f;
            }
        }
        for (const auto& f : state->hazards.active_fires) {
            if (f.sector != sector || f.pos != coord || f.turns_remaining <= 0) continue;
            if (f.elev == elev) {
                obs += 35.0f;
            } else if (elev == ElevationLevel::Rooftop && f.elev == ElevationLevel::Street) {
                obs += 18.0f;
            }
        }
        return obs;
    }

    static void compute_fov(
        Vec2i origin,
        ElevationLevel elevation,
        int32_t sight_radius,
        const DarujhistanMap& map,
        std::vector<VisibilityState>& out_fog_grid,
        const WorldState* state = nullptr,
        SectorId sector = SectorId::PhoenixInnQuarter
    ) {
        int32_t w = map.width();
        int32_t h = map.height();

        if (static_cast<int32_t>(out_fog_grid.size()) != w * h) {
            out_fog_grid.assign(static_cast<size_t>(w * h), VisibilityState::Unexplored);
        }

        // 1. 将上次的 Visible 降级为 Explored 记忆区
        for (auto& vis : out_fog_grid) {
            if (vis == VisibilityState::Visible) {
                vis = VisibilityState::Explored;
            }
        }

        // 起始点始终可见
        if (map.in_bounds(origin)) {
            out_fog_grid[static_cast<size_t>(origin.y * w + origin.x)] = VisibilityState::Visible;
        }

        // 高度优势：屋顶视野半径提升 +4 格
        int32_t actual_radius = sight_radius + (elevation == ElevationLevel::Rooftop ? 4 : 0);

        // 2. 360 度圆周光线投射 (Raycasting FOV) + 沿途累积瓦斯/烟雾遮蔽度
        constexpr int NUM_RAYS = 180;
        for (int i = 0; i < NUM_RAYS; ++i) {
            float angle = (static_cast<float>(i) * 2.0f * 3.14159265f) / static_cast<float>(NUM_RAYS);
            float cos_a = std::cos(angle);
            float sin_a = std::sin(angle);

            float cx = static_cast<float>(origin.x) + 0.5f;
            float cy = static_cast<float>(origin.y) + 0.5f;

            bool left_origin_roof = false;
            bool in_other_building = false;
            int32_t buildings_crossed = 0;
            float accum_obscuration = 0.0f;
            Vec2i last_tile = origin;

            for (int r = 1; r <= actual_radius; ++r) {
                cx += cos_a;
                cy += sin_a;

                int32_t gx = static_cast<int32_t>(cx);
                int32_t gy = static_cast<int32_t>(cy);
                Vec2i cur{gx, gy};

                if (!map.in_bounds(cur)) break;

                size_t idx = static_cast<size_t>(gy * w + gx);
                out_fog_grid[idx] = VisibilityState::Visible;

                if (elevation == ElevationLevel::Rooftop) {
                    // 屋顶视角先检查屋顶层遮挡；脚下本栋建筑不阻断视野，离开本栋屋顶后最多越过 1 栋街面建筑
                    const auto& roof_cell = map.get_cell(cur, ElevationLevel::Rooftop);
                    if (roof_cell.blocks_sight) break;

                    bool on_roof = (roof_cell.terrain != TileTerrain::EmptyAir);
                    if (!left_origin_roof) {
                        if (!on_roof) {
                            left_origin_roof = true;
                        }
                    } else {
                        const auto& street_cell = map.get_cell(cur, ElevationLevel::Street);
                        if (street_cell.blocks_sight) {
                            if (!in_other_building) {
                                in_other_building = true;
                                buildings_crossed++;
                            }
                            if (buildings_crossed >= 2) {
                                break;
                            }
                        } else {
                            in_other_building = false;
                        }
                    }
                } else {
                    // 地下层检测 CatacombWall，街面层检测 BuildingWall
                    ElevationLevel sample_elev = (elevation == ElevationLevel::Underground)
                        ? ElevationLevel::Underground : ElevationLevel::Street;
                    const auto& cell = map.get_cell(cur, sample_elev);
                    if (cell.blocks_sight) {
                        break;
                    }
                }

                // 沿途累积瓦斯/火墙烟雾遮蔽度（同一格不重复计入；当前烟雾格本身可见，超过阈值后截断后方视线）
                if (state && cur != last_tile) {
                    accum_obscuration += tile_obscuration(cur, elevation, state, sector);
                    last_tile = cur;
                    if (accum_obscuration >= OBSCURATION_THRESHOLD) {
                        break;
                    }
                }
            }
        }
    }
};

} // namespace Malazan
