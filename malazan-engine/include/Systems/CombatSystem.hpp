#pragma once
#include "Core/ECS.hpp"
#include "Core/Types.hpp"
#include "Core/WorldState.hpp"
#include "Components/Components.hpp"
#include "Components/BossComponent.hpp"
#include "Components/InventoryComponent.hpp"
#include "Systems/FactionSystem.hpp"
#include "Systems/LootSystem.hpp"
#include "Systems/VfxSystem.hpp"
#include "Systems/MoraleSystem.hpp"

#include <algorithm>
#include <cmath>
#include <random>
#include <string>
#include <vector>

namespace Malazan {

struct DamageSpec {
    Entity attacker{NULL_ENTITY};
    Entity target{NULL_ENTITY};
    int32_t base_damage{0};
    float multiplier{1.0f};
    DamageType dmg_type{DamageType::PhysicalSlash};
    bool apply_armor_reduction{false};
    bool allow_oponn_crit{false};
    bool emit_vfx{true};
    bool is_crit{false};
    std::string floating_suffix{};
};

struct DamageOutcome {
    int32_t raw_damage{0};
    int32_t final_damage{0};
    int32_t frost_armor_absorbed{0};
    int32_t hp_damage{0};
    bool is_crit{false};
    bool frost_armor_shattered{false};
    bool target_killed{false};
};

// 全引擎统一伤害与击杀结算入口：
// 修正倍率/护甲减伤/奥彭暴击 -> 暴君坚冰护甲吸收 -> 生命扣减 -> 阵营声望 -> 敌对掉落 -> 视觉特效
class CombatSystem {
public:
    // OpenXcom 风格统一 3D 爆炸衰减参数：威力 = 最大威力 - 10*水平距离 - 15*高度层差
    static constexpr int32_t BLAST_HORIZ_FALLOFF_PER_TILE = 10;
    static constexpr int32_t BLAST_ELEV_FALLOFF_PER_LEVEL = 15;

    [[nodiscard]] static int32_t elevation_level_rank(ElevationLevel elev) {
        if (elev == ElevationLevel::Underground) return 0;
        if (elev == ElevationLevel::Street) return 1;
        return 2; // Rooftop
    }

    [[nodiscard]] static int32_t compute_blast_damage(
        int32_t max_power,
        Vec2i center,
        ElevationLevel center_elev,
        Vec2i target,
        ElevationLevel target_elev,
        float mult = 1.0f,
        int32_t horiz_falloff = BLAST_HORIZ_FALLOFF_PER_TILE,
        int32_t elev_falloff = BLAST_ELEV_FALLOFF_PER_LEVEL
    ) {
        int32_t h_dist = center.manhattan_dist(target);
        int32_t z_diff = std::abs(elevation_level_rank(center_elev) - elevation_level_rank(target_elev));
        int32_t raw = max_power - horiz_falloff * h_dist - elev_falloff * z_diff;
        if (raw <= 0) return 0;
        return std::max(0, static_cast<int32_t>(std::lround(static_cast<float>(raw) * mult)));
    }

    static DamageOutcome apply_damage(
        const DamageSpec& spec,
        Registry& reg,
        WorldState* state = nullptr,
        std::vector<std::string>* out_logs = nullptr
    ) {
        DamageOutcome out;
        out.raw_damage = spec.base_damage;
        if (spec.target == NULL_ENTITY || spec.base_damage <= 0 || !reg.has<ActorComponent>(spec.target)) {
            return out;
        }

        auto& target_act = reg.get<ActorComponent>(spec.target);
        if (!target_act.is_alive) {
            return out;
        }

        const bool was_alive = target_act.is_alive;
        int32_t dmg = std::max(1, static_cast<int32_t>(std::round(static_cast<float>(spec.base_damage) * spec.multiplier)));

        // 1. 目标装备护甲减伤（物理/战术打击启用）
        if (spec.apply_armor_reduction && reg.has<InventoryComponent>(spec.target)) {
            int32_t armor = reg.get<InventoryComponent>(spec.target).get_total_armor_bonus();
            if (armor > 0) {
                dmg = std::max(4, dmg - armor / 2);
            }
        }

        // 2. 奥彭双子好运暴击检定
        bool crit = spec.is_crit;
        if (spec.allow_oponn_crit && state && state->deck.active_card.oponn_gamble_chance > 0.0f) {
            std::uniform_real_distribution<float> dist(0.0f, 1.0f);
            if (dist(state->ai_rng) < state->deck.active_card.oponn_gamble_chance) {
                dmg *= 2;
                crit = true;
                if (out_logs) {
                    out_logs->push_back("【奥彭硬币反转!】攻势受命运眷顾，暴击翻倍!");
                }
            }
        }

        out.final_damage = dmg;
        out.is_crit = crit;
        int32_t remaining = dmg;

        // 3. 贾格特暴君坚冰护甲优先吸收（近战、俯冲、瓦斯、地雷、裂隙、法术统一受此机制约束）
        if (reg.has<JaghutTyrantComponent>(spec.target)) {
            auto& tyrant = reg.get<JaghutTyrantComponent>(spec.target);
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

        // 4. 扣减本体生命值
        if (remaining > 0) {
            int32_t hp_before = target_act.hp;
            target_act.take_damage(remaining, spec.dmg_type);
            out.hp_damage = std::max(0, hp_before - target_act.hp);
        }

        // 4b. 受创士气冲击（含蓝火灼烧着火恐慌检定）
        if (out.hp_damage > 0 && target_act.is_alive && reg.has<MoraleComponent>(spec.target)) {
            MoraleSystem::on_damage_taken(spec.target, out.hp_damage, spec.dmg_type, reg, state, out_logs);
        }

        // 5. 命中火花与扣血浮字
        if (state && spec.emit_vfx && reg.has<PositionComponent>(spec.target)) {
            const auto& pos = reg.get<PositionComponent>(spec.target);
            VfxSystem::spawn_hit_sparks(*state, pos.sector, pos.coord, pos.elevation, crit);
            int32_t shown = out.hp_damage + out.frost_armor_absorbed;
            if (shown > 0) {
                uint8_t r = crit ? 255 : 240;
                uint8_t g = crit ? 225 : 95;
                uint8_t b = crit ? 70 : 80;
                if (out.frost_armor_absorbed > 0 && out.hp_damage == 0) {
                    r = 110; g = 220; b = 255;
                }
                std::string label = "-" + std::to_string(shown) + spec.floating_suffix + (crit ? "!" : "");
                VfxSystem::spawn_floating_text(
                    *state, pos.sector, pos.coord, pos.elevation,
                    label, r, g, b, crit ? 1.35f : 1.1f
                );
            }
        }

        // 6. 统一击杀后置结算：阵营声望 + 仅敌对阵营掉落战利品
        if (was_alive && !target_act.is_alive) {
            out.target_killed = true;
            if (state) {
                target_act.death_turn = static_cast<int32_t>(state->turn.global_tick_count);
            }
            std::vector<std::string> kill_logs;
            if (spec.attacker != NULL_ENTITY && reg.has<ActorComponent>(spec.attacker)) {
                Entity rep_owner = spec.attacker;
                if (state && state->squad.kalam_entity != NULL_ENTITY &&
                    reg.has<FactionReputationComponent>(state->squad.kalam_entity) &&
                    reg.get<ActorComponent>(spec.attacker).faction == Faction::Bridgeburners) {
                    rep_owner = state->squad.kalam_entity;
                }
                FactionSystem::on_kill(rep_owner, spec.target, reg, kill_logs);
            }
            bool is_friendly_no_loot =
                (target_act.faction == Faction::Bridgeburners ||
                 target_act.faction == Faction::PhoenixInnCircle ||
                 target_act.faction == Faction::TisteAndii ||
                 target_act.faction == Faction::NeutralCivilians);
            if (state && !is_friendly_no_loot) {
                LootSystem::roll_enemy_loot(spec.target, reg, *state, kill_logs);
            }
            if (out_logs) {
                for (const auto& kl : kill_logs) out_logs->push_back(kl);
            }
            // 同区块同阵营友军阵亡触发士气受挫
            MoraleSystem::on_ally_killed(spec.target, reg, state, out_logs);
        }

        return out;
    }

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
        return apply_damage(
            DamageSpec{
                .attacker = attacker,
                .target = target,
                .base_damage = amount,
                .multiplier = 1.0f,
                .dmg_type = dmg_type,
                .apply_armor_reduction = false,
                .allow_oponn_crit = false,
                .emit_vfx = emit_vfx,
                .is_crit = is_crit
            },
            reg, state, out_logs
        );
    }

    // 定期清理过期普通敌军尸体并释放 ECS 实体槽位（保留小队、Boss 与剧情关键角色）
    static size_t cleanup_expired_corpses(
        Registry& reg,
        WorldState& state,
        int32_t current_turn,
        Entity* selected_target = nullptr,
        int32_t corpse_ttl_turns = 8
    ) {
        auto is_protected = [&](Entity ent, const ActorComponent& act) -> bool {
            if (ent == state.squad.kalam_entity ||
                ent == state.squad.quick_ben_entity ||
                ent == state.squad.fiddler_entity ||
                ent == state.storyline.boss_raest_entity) {
                return true;
            }
            if (reg.has<JaghutTyrantComponent>(ent)) return true;
            const std::string& id = act.actor_id;
            return id == "kalam_mekhar" || id == "quick_ben" || id == "fiddler" ||
                   id == "kruppe" || id == "crokus" || id == "anomander_rake" ||
                   id == "vorcan" || id == "baruk" || id == "adjunct_lorn" ||
                   id == "ganos_paran" || id == "rallick_nom" || id == "apsalar" ||
                   id == "shadow_hound" || id == "raest_tyrant";
        };

        std::vector<std::pair<Entity, Faction>> to_destroy;
        for (auto [ent, act] : reg.view<ActorComponent>()) {
            if (act.is_alive || is_protected(ent, act)) continue;
            if (act.death_turn < 0) {
                act.death_turn = current_turn;
                continue;
            }
            if (current_turn - act.death_turn >= corpse_ttl_turns) {
                to_destroy.emplace_back(ent, act.faction);
            }
        }

        for (const auto& [ent, fac] : to_destroy) {
            if (fac == Faction::ImperialClaw || fac == Faction::ChaosVoidDemons) {
                state.storyline.destroyed_claw_demon_corpses++;
            }
            if (selected_target && *selected_target == ent) {
                *selected_target = NULL_ENTITY;
            }
            reg.destroy_entity(ent);
        }
        return to_destroy.size();
    }
};

} // namespace Malazan
