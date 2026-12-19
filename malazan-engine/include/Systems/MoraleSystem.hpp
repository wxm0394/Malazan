#pragma once
#include "Core/ECS.hpp"
#include "Core/Types.hpp"
#include "Core/WorldState.hpp"
#include "Components/Components.hpp"
#include "Components/AIComponent.hpp"
#include "Components/BossComponent.hpp"
#include "Components/StatusEffectComponent.hpp"
#include "Systems/FactionSystem.hpp"
#include "Systems/VfxSystem.hpp"

#include <algorithm>
#include <cmath>
#include <random>
#include <string>
#include <vector>

namespace Malazan {

// OpenXcom 风格士气与恐慌系统：
// - 独立于沃伦施法压力（WarrenChannelerComponent.current_stress），专管战斗心理与 AI 恐慌
// - 受伤、友军阵亡、身处蓝火瓦斯/烈焰中会掉士气；着火时几乎必定触发恐慌判定（除非勇气极高）
// - 成功抵抗恐慌会累积勇气经验（bravery_exp），满 3 次永久提升勇气（bravery +5，上限 100）
class MoraleSystem {
public:
    static constexpr int32_t PANIC_THRESHOLD = 40;
    static constexpr int32_t FIRE_IMMUNE_BRAVERY = 90;
    static constexpr int32_t BRAVERY_EXP_PER_LEVEL = 3;
    static constexpr int32_t BRAVERY_LEVEL_GAIN = 5;

    static MoraleComponent& ensure_morale(Entity ent, Registry& reg) {
        if (!reg.has<MoraleComponent>(ent)) {
            reg.emplace<MoraleComponent>(ent, MoraleComponent{});
        }
        return reg.get<MoraleComponent>(ent);
    }

    static void apply_morale_delta(
        Entity ent,
        int32_t delta,
        Registry& reg,
        std::vector<std::string>* out_logs = nullptr,
        const char* reason = nullptr
    ) {
        if (ent == NULL_ENTITY || delta == 0 || !reg.has<ActorComponent>(ent) || !reg.get<ActorComponent>(ent).is_alive) {
            return;
        }
        auto& mc = ensure_morale(ent, reg);
        int32_t prev = mc.morale;
        mc.morale = std::clamp(mc.morale + delta, 0, 100);
        if (out_logs && reason && mc.morale != prev && delta <= -10) {
            const auto& act = reg.get<ActorComponent>(ent);
            out_logs->push_back("【士气动摇】[" + act.name + "] 因" + reason + "士气 " +
                                std::to_string(mc.morale - prev) + "（当前 " + std::to_string(mc.morale) + "/100）");
        }
    }

    // 恐慌检定：返回 true 表示本次进入/维持恐慌；返回 false 表示成功抵抗并累积勇气经验
    static bool roll_panic_check(
        Entity ent,
        bool on_fire,
        Registry& reg,
        WorldState* state = nullptr,
        std::vector<std::string>* out_logs = nullptr
    ) {
        if (ent == NULL_ENTITY || !reg.has<ActorComponent>(ent) || !reg.get<ActorComponent>(ent).is_alive) {
            return false;
        }
        // 贾格特暴君首领不受恐慌状态影响，避免写入无人消费的 panicked_turns 残留值
        if (reg.has<JaghutTyrantComponent>(ent)) {
            return false;
        }
        auto& mc = ensure_morale(ent, reg);
        const auto& act = reg.get<ActorComponent>(ent);

        if (!on_fire && mc.morale >= PANIC_THRESHOLD) {
            return false;
        }

        // 着火时高勇气单位（如雷克、泰兰古冢武士、暴君）可稳定抗住，普通单位极易恐慌
        float panic_chance = 0.0f;
        if (on_fire) {
            if (mc.bravery >= FIRE_IMMUNE_BRAVERY) {
                panic_chance = 0.0f;
            } else {
                panic_chance = std::clamp(
                    static_cast<float>(100 - mc.bravery) / 100.0f + 0.35f,
                    0.15f, 0.95f
                );
            }
        } else {
            float deficit = static_cast<float>(PANIC_THRESHOLD - mc.morale) / static_cast<float>(PANIC_THRESHOLD);
            float bravery_mitigation = 1.0f - (static_cast<float>(mc.bravery) / 130.0f);
            panic_chance = std::clamp(deficit * bravery_mitigation, 0.05f, 0.90f);
        }

        float roll = 0.5f;
        if (state) {
            std::uniform_real_distribution<float> dist(0.0f, 1.0f);
            roll = dist(state->ai_rng);
        }

        if (panic_chance > 0.0f && roll < panic_chance) {
            mc.panicked_turns = std::max(mc.panicked_turns, on_fire ? 2 : 1);
            // 普通 AI 实体立刻切入 Panicked 状态（Boss 暴君不丢失首领状态机，但保留士气记录）
            if (reg.has<AIComponent>(ent) && !reg.has<JaghutTyrantComponent>(ent)) {
                reg.get<AIComponent>(ent).state = AIBehaviorState::Panicked;
            }
            if (out_logs) {
                out_logs->push_back("【士气崩溃】[" + act.name + "] 陷入恐慌！" +
                                    (on_fire ? "（烈焰焚身引发惊恐）" : "（士气 " + std::to_string(mc.morale) + "）"));
            }
            if (state && reg.has<PositionComponent>(ent)) {
                const auto& pos = reg.get<PositionComponent>(ent);
                VfxSystem::spawn_floating_text(*state, pos.sector, pos.coord, pos.elevation,
                                               "恐慌!", 235, 110, 255, 1.3f);
            }
            return true;
        }

        // 成功抵抗恐慌 -> 累积勇气经验（OpenXcom 长期成长）
        mc.bravery_exp++;
        if (mc.bravery_exp >= BRAVERY_EXP_PER_LEVEL) {
            mc.bravery_exp -= BRAVERY_EXP_PER_LEVEL;
            if (mc.bravery < 100) {
                mc.bravery = std::min(100, mc.bravery + BRAVERY_LEVEL_GAIN);
                if (out_logs) {
                    out_logs->push_back("【勇气成长】[" + act.name + "] 顶住战火恐慌，勇气提升至 " +
                                        std::to_string(mc.bravery) + "！");
                }
            }
        }
        return false;
    }

    // 受伤时扣除士气；若受火焰伤害（蓝火/燃烧），额外大幅掉士气并立即触发着火恐慌检定
    static void on_damage_taken(
        Entity target,
        int32_t hp_damage,
        DamageType dmg_type,
        Registry& reg,
        WorldState* state = nullptr,
        std::vector<std::string>* out_logs = nullptr
    ) {
        if (target == NULL_ENTITY || hp_damage <= 0 || !reg.has<ActorComponent>(target)) return;
        const auto& act = reg.get<ActorComponent>(target);
        if (!act.is_alive || act.max_hp <= 0) return;

        int32_t loss = std::clamp(
            static_cast<int32_t>(std::lround(static_cast<double>(hp_damage) * 45.0 / static_cast<double>(act.max_hp))),
            4, 30
        );
        bool is_fire = (dmg_type == DamageType::WarrenFire);
        if (is_fire) {
            loss += 14;
        }
        apply_morale_delta(target, -loss, reg, out_logs, is_fire ? "蓝火灼烧" : nullptr);

        if (is_fire) {
            roll_panic_check(target, true, reg, state, out_logs);
        }
    }

    // 同区块同阵营友军阵亡时，目击/同队成员士气受挫
    static void on_ally_killed(
        Entity victim,
        Registry& reg,
        WorldState* state = nullptr,
        std::vector<std::string>* out_logs = nullptr
    ) {
        if (victim == NULL_ENTITY || !reg.has<ActorComponent>(victim) || !reg.has<PositionComponent>(victim)) return;
        const auto& v_act = reg.get<ActorComponent>(victim);
        const auto& v_pos = reg.get<PositionComponent>(victim);

        std::vector<Entity> witnesses;
        for (auto [ent, act, pos] : reg.view<ActorComponent, PositionComponent>()) {
            if (ent == victim || !act.is_alive) continue;
            if (act.faction != v_act.faction) continue;
            if (pos.sector != v_pos.sector) continue;
            witnesses.push_back(ent);
        }

        for (Entity w : witnesses) {
            auto& mc = ensure_morale(w, reg);
            int32_t loss = std::max(6, 22 - mc.bravery / 6);
            apply_morale_delta(w, -loss, reg, out_logs, "队友阵亡");
            if (mc.morale < PANIC_THRESHOLD && mc.panicked_turns == 0) {
                roll_panic_check(w, false, reg, state, out_logs);
            }
        }
    }

    // 每回合结算：战斗压力自然衰减、蓝火/瓦斯环境侵蚀、恐慌回合递减与恢复、低士气恐慌检定
    static void tick_turn_morale(
        Registry& reg,
        WorldState& state,
        SectorId active_sector,
        std::vector<std::string>& out_logs
    ) {
        // 检查当前区块是否仍有敌对势力活跃（决定焚桥者小队处于战斗压力还是休整恢复）
        bool hostile_present = false;
        for (auto [ent, act, pos] : reg.view<ActorComponent, PositionComponent>()) {
            (void)ent;
            if (!act.is_alive || pos.sector != active_sector) continue;
            if (FactionSystem::are_factions_hostile(Faction::Bridgeburners, act.faction)) {
                hostile_present = true;
                break;
            }
        }

        std::vector<Entity> candidates;
        for (auto [ent, act, pos] : reg.view<ActorComponent, PositionComponent>()) {
            if (!act.is_alive || pos.sector != active_sector) continue;
            if (reg.has<MoraleComponent>(ent)) {
                candidates.push_back(ent);
            }
        }

        for (Entity ent : candidates) {
            if (!reg.has<MoraleComponent>(ent) || !reg.has<ActorComponent>(ent) || !reg.has<PositionComponent>(ent)) {
                continue;
            }
            auto& mc = reg.get<MoraleComponent>(ent);
            const auto& act = reg.get<ActorComponent>(ent);
            const auto& pos = reg.get<PositionComponent>(ent);

            // 1. 恐慌回合递减与恢复
            if (mc.panicked_turns > 0) {
                mc.panicked_turns--;
                if (mc.panicked_turns == 0) {
                    mc.morale = std::min(100, mc.morale + 14);
                    if (reg.has<AIComponent>(ent) && reg.get<AIComponent>(ent).state == AIBehaviorState::Panicked) {
                        reg.get<AIComponent>(ent).state = AIBehaviorState::Suspicious;
                    }
                    out_logs.push_back("【镇定恢复】[" + act.name + "] 从恐慌中缓过神来（士气恢复至 " +
                                       std::to_string(mc.morale) + "）。");
                }
            }

            // 2. 检测当前格子的蓝火/燃烧状态与浓瓦斯云
            bool on_fire = false;
            if (reg.has<StatusEffectComponent>(ent) &&
                reg.get<StatusEffectComponent>(ent).has(StatusEffectType::Burning)) {
                on_fire = true;
            }
            if (!on_fire) {
                for (const auto& f : state.hazards.active_fires) {
                    if (f.sector == pos.sector && f.pos == pos.coord && f.elev == pos.elevation && f.turns_remaining > 0) {
                        on_fire = true;
                        break;
                    }
                }
            }

            bool in_gas = false;
            for (const auto& g : state.hazards.active_gas_clouds) {
                if (g.sector == pos.sector && g.pos == pos.coord && g.elev == pos.elevation && g.concentration >= 25.0f) {
                    in_gas = true;
                    break;
                }
            }

            if (on_fire) {
                apply_morale_delta(ent, -16, reg, &out_logs, "身陷蓝火烈焰");
            } else if (in_gas) {
                apply_morale_delta(ent, -8, reg, nullptr, nullptr);
            } else {
                // 战斗压力微幅消耗或脱离战斗后自然回稳
                bool in_combat = (act.faction == Faction::Bridgeburners)
                    ? hostile_present
                    : (reg.has<AIComponent>(ent) && reg.get<AIComponent>(ent).state == AIBehaviorState::Combat);
                if (in_combat) {
                    mc.morale = std::max(0, mc.morale - 2);
                } else {
                    mc.morale = std::min(100, mc.morale + 3);
                }
            }

            // 3. 着火或士气跌破阈值时触发恐慌检定
            if (on_fire || (mc.morale < PANIC_THRESHOLD && mc.panicked_turns == 0)) {
                roll_panic_check(ent, on_fire, reg, &state, &out_logs);
            }
        }
    }
};

} // namespace Malazan
