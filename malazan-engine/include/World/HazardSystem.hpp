#pragma once
#include "Core/ECS.hpp"
#include "Core/Types.hpp"
#include "Core/WorldState.hpp"
#include "Components/Components.hpp"
#include "World/DarujhistanMap.hpp"
#include <vector>
#include <string>
#include <unordered_map>
#include <queue>

namespace Malazan {

class HazardSystem {
public:
    static void spawn_gas_leak(WorldState& state, Vec2i pos, ElevationLevel elev, float conc = 85.0f) {
        state.hazards.active_gas_clouds.push_back(GasCloud{
            .pos = pos,
            .elev = elev,
            .concentration = conc,
            .is_combustible = true
        });
    }

    // 明火诱爆判定：当火之沃伦 (Telas)、莫兰斯燃烧弹或蓝火火花触及瓦斯气云时，引发全区域连环云爆
    static bool check_and_detonate_gas(
        Vec2i spark_pos,
        ElevationLevel elev,
        Registry& reg,
        DarujhistanMap& map,
        WorldState& state,
        std::vector<std::string>& out_logs
    ) {
        auto& clouds = state.hazards.active_gas_clouds;
        std::vector<size_t> ignited_indices;
        for (size_t i = 0; i < clouds.size(); ++i) {
            auto& cloud = clouds[i];
            if (cloud.elev == elev && cloud.pos.manhattan_dist(spark_pos) <= 2 && cloud.concentration >= 30.0f) {
                ignited_indices.push_back(i);
            }
        }

        if (ignited_indices.empty()) return false;

        out_logs.push_back("=================================================================");
        out_logs.push_back("【高压瓦斯云爆轰鸣!】空气中的悬浮蓝火煤气被明火引爆！");
        out_logs.push_back("高压冲击波瞬间充斥整个地下墓穴与管网甬道！");

        for (size_t idx : ignited_indices) {
            Vec2i blast_p = clouds[idx].pos;
            map.collapse_rooftop(blast_p);

            for (auto [ent, pos, actor] : reg.view<PositionComponent, ActorComponent>()) {
                if (!actor.is_alive) continue;
                if (pos.elevation == elev && pos.coord.manhattan_dist(blast_p) <= 2) {
                    actor.take_damage(65, DamageType::MoranthExplosive);
                    out_logs.push_back("    * [" + actor.name + "] 遭受瓦斯云爆冲击！承受 65 点剧烈爆震伤害！(HP: "
                                       + std::to_string(actor.hp) + ")");
                }
            }
        }

        clouds.clear();
        out_logs.push_back("=================================================================");
        return true;
    }
};

} // namespace Malazan
