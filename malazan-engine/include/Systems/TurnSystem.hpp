#pragma once
#include "Core/ECS.hpp"
#include "Core/WorldState.hpp"
#include "Components/Components.hpp"
#include <vector>
#include <iostream>

namespace Malazan {

class TurnSystem {
public:
    // 寻找当前拥有行动权的实体（能量 >= 1000）
    // 若没有，则步进推进世界时间片（所有实体根据自身 speed 累加能量）；内置死循环保护
    static Entity advance_until_actor_ready(Registry& registry, WorldState& state) {
        constexpr int32_t MAX_TICKS_GUARD = 10000;
        for (int32_t step = 0; step < MAX_TICKS_GUARD; ++step) {
            Entity ready_entity = NULL_ENTITY;
            int32_t highest_energy = -1;
            bool any_can_progress = false;

            for (auto [ent, energy, actor] : registry.view<TurnEnergyComponent, ActorComponent>()) {
                if (!actor.is_alive) continue;
                if (energy.speed > 0 || energy.can_act()) {
                    any_can_progress = true;
                }
                if (energy.can_act() && energy.energy > highest_energy) {
                    highest_energy = energy.energy;
                    ready_entity = ent;
                }
            }

            if (ready_entity != NULL_ENTITY) {
                return ready_entity;
            }
            if (!any_can_progress) {
                return NULL_ENTITY;
            }

            state.turn.global_tick_count++;
            for (auto [ent, energy, actor] : registry.view<TurnEnergyComponent, ActorComponent>()) {
                if (actor.is_alive && energy.speed > 0) {
                    energy.energy += energy.speed;
                }
            }
        }
        return NULL_ENTITY;
    }
};

} // namespace Malazan
