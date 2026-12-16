#pragma once
#include "Core/ECS.hpp"
#include "Core/Types.hpp"
#include "Core/WorldState.hpp"
#include "Components/Components.hpp"
#include "Systems/FactionSystem.hpp"
#include <algorithm>

namespace Malazan {

class InteractionSystem {
public:
    // 寻找玩家周边可交互的目标（NPC、商人、同阵营非小队盟友如帕兰）：
    // 按区块与高度层过滤，仅排除玩家小队成员实体与敌对阵营
    static Entity find_nearby_interactable(
        Entity player,
        Registry& reg,
        int32_t max_dist = 2,
        const WorldState* state = nullptr
    ) {
        if (!reg.has<PositionComponent>(player)) return NULL_ENTITY;
        auto& p_pos = reg.get<PositionComponent>(player);
        bool has_p_act = reg.has<ActorComponent>(player);
        Faction player_faction = has_p_act ? reg.get<ActorComponent>(player).faction : Faction::Bridgeburners;

        Entity best_entity = NULL_ENTITY;
        int32_t best_dist = 9999;

        for (auto [ent, pos, actor] : reg.view<PositionComponent, ActorComponent>()) {
            if (ent == player || !actor.is_alive) continue;
            // 按区块与高度层过滤
            if (pos.sector != p_pos.sector || pos.elevation != p_pos.elevation) continue;
            // 仅排除实际的小队成员实体（不按阵营排除，确保帕兰等非小队焚桥者可正常对话）
            if (state != nullptr) {
                if (ent == state->squad.kalam_entity ||
                    ent == state->squad.quick_ben_entity ||
                    ent == state->squad.fiddler_entity) {
                    continue;
                }
            }
            // 敌对阵营不可进行日常交谈
            if (FactionSystem::are_factions_hostile(player_faction, actor.faction)) continue;

            int32_t dist = pos.coord.manhattan_dist(p_pos.coord);
            if (dist <= max_dist && dist < best_dist) {
                best_dist = dist;
                best_entity = ent;
            }
        }

        return best_entity;
    }
};

} // namespace Malazan
