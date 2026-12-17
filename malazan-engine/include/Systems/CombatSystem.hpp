#pragma once
#include "Core/ECS.hpp"
#include "Core/Types.hpp"
#include "Core/WorldState.hpp"
#include "Components/Components.hpp"
#include "Components/BossComponent.hpp"
#include "Systems/FactionSystem.hpp"
#include "Systems/LootSystem.hpp"
#include "Systems/VfxSystem.hpp"

#include <algorithm>
#include <string>
#include <vector>

namespace Malazan {

struct DamageOutcome {
    int32_t raw_damage{0};
    int32_t frost_armor_absorbed{0};
    int32_t hp_damage{0};
    bool frost_armor_shattered{false};
    bool target_killed{false};
};

// 全引擎统一伤害与击杀结算入口（护甲吸收 -> 生命扣减 -> 阵营击杀声望 -> 战利品掉落 -> 视觉特效）
class CombatSystem {
public:
    static DamageOutcome apply_damage(
        Entity attacker,
        Entity target,
        int32_t amount,
        DamageType dmg_type,
        Registry& reg,
        WorldState* state = nullptr,
        std::vector<std::string>* out_logs = nullptr,
        bool emit_vfx = true,
        bool is_crit = false
    ) {
        DamageOutcome out;
        out.raw_damage = amount;
        if (target == NULL_ENTITY || amount <= 0 || !reg.has<ActorComponent>(target)) {
            return out;
        }

        auto& target_act = reg.get<ActorComponent>(target);
        if (!target_act.is_alive) {
            return out;
        }

        const bool was_alive = target_act.is_alive;
        int32_t remaining = amount;

        // 1. 贾格特暴君坚冰护甲优先吸收（击破后溢出伤害不丢失，顺延到本体）
        if (reg.has<JaghutTyrantComponent>(target)) {
            auto& tyrant = reg.get<JaghutTyrantComponent>(target);
            if (tyrant.frost_armor > 0) {
                int32_t absorbed = std::min(tyrant.frost_armor, remaining);
                tyrant.frost_armor -= absorbed;
                remaining -= absorbed;
                out.frost_armor_absorbed = absorbed;
                if (out_logs) {
                    out_logs->push_back("       [坚冰护甲吸收] 暴君的 Omtose 冰晶护甲吸收 " +
                                        std::to_string(absorbed) + " 点伤害! 护甲剩余: " +
                                        std::to_string(std::max(0, tyrant.frost_armor)));
                }
                if (tyrant.frost_armor <= 0) {
                    out.frost_armor_shattered = true;
                    if (out_logs) {
                        out_logs->push_back("       【暴君护甲爆碎!】雷斯特发出惊天怒吼，本体暴露在炽热蓝火之下!");
                    }
                }
            }
        }

        // 2. 扣减本体生命值
        if (remaining > 0) {
            int32_t hp_before = target_act.hp;
            target_act.take_damage(remaining, dmg_type);
            out.hp_damage = std::max(0, hp_before - target_act.hp);
        }

        // 3. 命中火花与扣血浮字
        if (state && emit_vfx && reg.has<PositionComponent>(target)) {
            const auto& pos = reg.get<PositionComponent>(target);
            VfxSystem::spawn_hit_sparks(*state, pos.sector, pos.coord, pos.elevation, is_crit);
            int32_t shown = out.hp_damage + out.frost_armor_absorbed;
            if (shown > 0) {
                uint8_t r = is_crit ? 255 : 240;
                uint8_t g = is_crit ? 225 : 95;
                uint8_t b = is_crit ? 70 : 80;
                if (out.frost_armor_absorbed > 0 && out.hp_damage == 0) {
                    r = 110; g = 220; b = 255;
                }
                VfxSystem::spawn_floating_text(
                    *state, pos.sector, pos.coord, pos.elevation,
                    "-" + std::to_string(shown) + (is_crit ? "!" : ""),
                    r, g, b, is_crit ? 1.35f : 1.1f
                );
            }
        }

        // 4. 统一击杀后置结算：阵营声望 + 战利品掉落（避免漏掉声望或掉落）
        if (was_alive && !target_act.is_alive) {
            out.target_killed = true;
            std::vector<std::string> kill_logs;
            if (attacker != NULL_ENTITY && reg.has<ActorComponent>(attacker)) {
                Entity rep_owner = attacker;
                if (state && state->squad.kalam_entity != NULL_ENTITY &&
                    reg.has<FactionReputationComponent>(state->squad.kalam_entity) &&
                    reg.get<ActorComponent>(attacker).faction == Faction::Bridgeburners) {
                    rep_owner = state->squad.kalam_entity;
                }
                FactionSystem::on_kill(rep_owner, target, reg, kill_logs);
            }
            if (state && target_act.faction != Faction::Bridgeburners) {
                LootSystem::roll_enemy_loot(target, reg, *state, kill_logs);
            }
            if (out_logs) {
                for (const auto& kl : kill_logs) out_logs->push_back(kl);
            }
        }

        return out;
    }
};

} // namespace Malazan
