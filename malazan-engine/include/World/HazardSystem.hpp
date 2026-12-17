#pragma once
#include "Core/ECS.hpp"
#include "Core/Types.hpp"
#include "Core/WorldState.hpp"
#include "Components/Components.hpp"
#include "World/DarujhistanMap.hpp"
#include "Systems/CombatSystem.hpp"
#include <algorithm>
#include <cmath>
#include <vector>
#include <string>

namespace Malazan {

class HazardSystem {
public:
    static void spawn_gas_leak(
        WorldState& state,
        Vec2i pos,
        ElevationLevel elev,
        float conc,
        SectorId sector
    ) {
        state.hazards.active_gas_clouds.push_back(GasCloud{
            .pos = pos,
            .elev = elev,
            .concentration = conc,
            .is_combustible = true,
            .sector = sector
        });
    }

    // 明火诱爆判定：按区块与高度层精准引爆触及的瓦斯气云，仅移除已引爆的气云
    static bool check_and_detonate_gas(
        Vec2i spark_pos,
        ElevationLevel elev,
        Registry& reg,
        DarujhistanMap& map,
        WorldState& state,
        std::vector<std::string>& out_logs,
        SectorId sector
    ) {
        auto& clouds = state.hazards.active_gas_clouds;
        std::vector<size_t> ignited_indices;
        for (size_t i = 0; i < clouds.size(); ++i) {
            auto& cloud = clouds[i];
            if (cloud.sector == sector && cloud.elev == elev &&
                cloud.pos.manhattan_dist(spark_pos) <= 2 && cloud.concentration >= 30.0f) {
                ignited_indices.push_back(i);
            }
        }

        if (ignited_indices.empty()) return false;

        out_logs.push_back("=================================================================");
        out_logs.push_back("【高压瓦斯云爆轰鸣!】空气中的悬浮蓝火煤气被明火引爆！");
        out_logs.push_back("高压冲击波瞬间席卷受波及区域！");

        for (size_t idx : ignited_indices) {
            Vec2i blast_p = clouds[idx].pos;
            map.collapse_rooftop(blast_p);

            for (auto [ent, pos, actor] : reg.view<PositionComponent, ActorComponent>()) {
                if (!actor.is_alive) continue;
                if (pos.sector == sector && pos.elevation == elev && pos.coord.manhattan_dist(blast_p) <= 2) {
                    int32_t gas_dmg = std::max(1, static_cast<int32_t>(std::round(65.0f * state.deck.active_card.moranth_blast_mult)));
                    CombatSystem::apply_damage(NULL_ENTITY, ent, gas_dmg, DamageType::MoranthExplosive, reg, &state, &out_logs);
                    out_logs.push_back("    * [" + actor.name + "] 遭受瓦斯云爆冲击！承受 " + std::to_string(gas_dmg) + " 点剧烈爆震伤害！(HP: "
                                       + std::to_string(actor.hp) + ")");
                }
            }
        }

        // 仅删除已被引爆的气云，保留其他未点燃或异区/异层气云
        for (auto it = ignited_indices.rbegin(); it != ignited_indices.rend(); ++it) {
            clouds.erase(clouds.begin() + static_cast<std::ptrdiff_t>(*it));
        }
        out_logs.push_back("=================================================================");
        return true;
    }
};

} // namespace Malazan
