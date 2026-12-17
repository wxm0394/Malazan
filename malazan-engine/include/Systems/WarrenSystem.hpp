#pragma once
#include "Core/ECS.hpp"
#include "Core/WorldState.hpp"
#include "Components/Components.hpp"
#include "Components/BossComponent.hpp"
#include "Core/DataLoader.hpp"
#include "Systems/OtataralSystem.hpp"
#include "Systems/CombatSystem.hpp"
#include <algorithm>
#include <iostream>
#include <random>
#include <vector>
#include <string>

namespace Malazan {

struct SpellWeaveNode {
    WarrenType warren;
    float intensity; // 抽取能量强度
};

class WarrenSystem {
public:
    // 按 spells.json 顺序懒加载并缓存法术列表（供法术栏 [1]..[4] 严格对齐）
    static const std::vector<SpellDefinition>& ordered_spells() {
        static const std::vector<SpellDefinition> spells =
            DataLoader::load_spells_ordered("assets/data/spells.json");
        return spells;
    }

    static const std::unordered_map<std::string, SpellDefinition>& spell_book() {
        static const std::unordered_map<std::string, SpellDefinition> book = []() {
            std::unordered_map<std::string, SpellDefinition> m;
            for (const auto& s : ordered_spells()) {
                m[s.id] = s;
            }
            return m;
        }();
        return book;
    }

    // 按 spells.json 中的 spell_id 施法，统一校验目标类型、射程、冷却、伤害类型与治疗/增益
    static bool cast_spell_by_id(
        Entity caster,
        Registry& reg,
        WorldState& state,
        const std::string& spell_id,
        Vec2i target_coord,
        std::vector<std::string>* out_logs = nullptr,
        bool enforce_cooldown = true,
        Entity target_ent = NULL_ENTITY
    ) {
        auto log_msg = [&](const std::string& s) {
            if (out_logs) out_logs->push_back(s);
        };
        const auto& book = spell_book();
        auto it = book.find(spell_id);
        if (it == book.end()) {
            log_msg("[施法失败] spells.json 中未找到法术: " + spell_id);
            return false;
        }
        const SpellDefinition& def = it->second;

        if (!reg.has<WarrenChannelerComponent>(caster) || !reg.has<ActorComponent>(caster) ||
            !reg.get<ActorComponent>(caster).is_alive) {
            log_msg("[施法失败] 施法者已阵亡或不具备沃伦引导能力。");
            return false;
        }

        if (enforce_cooldown) {
            auto cd_it = state.warren.spell_cooldowns.find(spell_id);
            if (cd_it != state.warren.spell_cooldowns.end() && cd_it->second > 0) {
                log_msg("[法术冷却中] 【" + def.name + "】还需等待 " +
                        std::to_string(cd_it->second) + " 回合。");
                return false;
            }
        }

        // 解析实际目标实体与坐标
        Entity resolved_ally = NULL_ENTITY;
        Vec2i resolved_coord = target_coord;
        if (def.target == SpellTargetType::Self) {
            resolved_ally = caster;
            if (reg.has<PositionComponent>(caster)) {
                resolved_coord = reg.get<PositionComponent>(caster).coord;
            }
        } else if (def.target == SpellTargetType::Ally) {
            const auto& caster_act = reg.get<ActorComponent>(caster);
            if (target_ent != NULL_ENTITY && reg.has<ActorComponent>(target_ent) &&
                reg.get<ActorComponent>(target_ent).is_alive &&
                reg.get<ActorComponent>(target_ent).faction == caster_act.faction) {
                resolved_ally = target_ent;
                if (reg.has<PositionComponent>(target_ent)) {
                    resolved_coord = reg.get<PositionComponent>(target_ent).coord;
                }
            } else {
                // 自动挑选射程内受伤最重的同阵营友方（包含施法者自身）
                Entity best = caster;
                int32_t most_missing = -1;
                if (reg.has<PositionComponent>(caster)) {
                    const auto& cpos = reg.get<PositionComponent>(caster);
                    for (auto [e, pos, act] : reg.view<PositionComponent, ActorComponent>()) {
                        if (!act.is_alive || act.faction != caster_act.faction) continue;
                        if (pos.sector != cpos.sector) continue;
                        if (def.range > 0 && cpos.coord.manhattan_dist(pos.coord) > def.range) continue;
                        int32_t missing = act.max_hp - act.hp;
                        if (missing > most_missing) {
                            most_missing = missing;
                            best = e;
                        }
                    }
                }
                resolved_ally = best;
                if (reg.has<PositionComponent>(best)) {
                    resolved_coord = reg.get<PositionComponent>(best).coord;
                }
            }
        }

        if (def.range > 0 && reg.has<PositionComponent>(caster)) {
            int32_t dist = reg.get<PositionComponent>(caster).coord.manhattan_dist(resolved_coord);
            if (dist > def.range) {
                log_msg("[射程不足] 【" + def.name + "】最大射程 " + std::to_string(def.range) +
                        " 格，当前目标距离 " + std::to_string(dist) + " 格！");
                return false;
            }
        }

        std::vector<SpellWeaveNode> weave;
        weave.reserve(def.weave.size());
        for (const auto& [wt, intensity] : def.weave) {
            weave.push_back(SpellWeaveNode{wt, intensity});
        }

        int32_t aoe_radius = (spell_id == "wave_of_tellann") ? 1 : 0;
        if (def.target == SpellTargetType::Enemy && target_ent != NULL_ENTITY &&
            reg.has<ActorComponent>(target_ent) && reg.get<ActorComponent>(target_ent).is_alive) {
            const auto& target_act = reg.get<ActorComponent>(target_ent);
            Faction caster_fac = reg.get<ActorComponent>(caster).faction;
            bool any_hostile = FactionSystem::are_factions_hostile(caster_fac, target_act.faction);
            if (!any_hostile && aoe_radius > 0 && reg.has<PositionComponent>(caster)) {
                SectorId csec = reg.get<PositionComponent>(caster).sector;
                for (auto [e, pos, act] : reg.view<PositionComponent, ActorComponent>()) {
                    (void)e;
                    if (!act.is_alive || pos.sector != csec) continue;
                    if (pos.coord.manhattan_dist(resolved_coord) <= aoe_radius &&
                        FactionSystem::are_factions_hostile(caster_fac, act.faction)) {
                        any_hostile = true;
                        break;
                    }
                }
            }
            if (!any_hostile) {
                log_msg("[目标非敌对] 【" + def.name + "】对非敌对目标 [" + target_act.name +
                        "] 无效，已取消施法（不消耗压力与冷却）。");
                return false;
            }
        }

        bool ok = cast_multi_warren_spell(
            caster, reg, state, def.name, weave, resolved_coord, out_logs,
            def.damage, def.damage_type, aoe_radius
        );
        if (ok) {
            if (def.heal > 0) {
                Entity heal_target = (resolved_ally != NULL_ENTITY) ? resolved_ally : caster;
                if (reg.has<ActorComponent>(heal_target)) {
                    auto& act = reg.get<ActorComponent>(heal_target);
                    int32_t before = act.hp;
                    act.hp = std::min(act.max_hp, act.hp + def.heal);
                    int32_t gained = act.hp - before;
                    log_msg("    * [" + act.name + "] 接受德努尔生命复苏，恢复生命 +" + std::to_string(gained) +
                            " (当前 HP: " + std::to_string(act.hp) + "/" + std::to_string(act.max_hp) + ")");
                }
                if (reg.has<WarrenChannelerComponent>(caster)) {
                    auto& chan = reg.get<WarrenChannelerComponent>(caster);
                    chan.current_stress = std::max(0.0f, chan.current_stress - 10.0f);
                }
            }
            if (def.damage > 0 && reg.has<StealthComponent>(caster) && reg.get<StealthComponent>(caster).in_stealth) {
                reg.get<StealthComponent>(caster).in_stealth = false;
                reg.get<StealthComponent>(caster).stealth_turns = 0;
                log_msg("    * 进攻性沃伦施法扰动暗影，施法者隐匿状态已解除！");
            }
            if (spell_id == "rashan_veil") {
                SectorId csec = reg.has<PositionComponent>(caster)
                    ? reg.get<PositionComponent>(caster).sector : SectorId::PhoenixInnQuarter;
                auto apply_veil = [&](Entity e) {
                    if (e == NULL_ENTITY || !reg.has<ActorComponent>(e) || !reg.get<ActorComponent>(e).is_alive) return;
                    if (reg.has<PositionComponent>(e) && reg.get<PositionComponent>(e).sector != csec) return;
                    if (reg.has<StealthComponent>(e)) {
                        auto& st = reg.get<StealthComponent>(e);
                        st.in_stealth = true;
                        st.stealth_turns = 4;
                    } else {
                        reg.emplace<StealthComponent>(e, StealthComponent{
                            .in_stealth = true, .stealth_power = 85.0f, .stealth_turns = 4
                        });
                    }
                };
                apply_veil(caster);
                apply_veil(state.squad.kalam_entity);
                apply_veil(state.squad.quick_ben_entity);
                apply_veil(state.squad.fiddler_entity);
                log_msg("    * 拉山暗影斗篷笼罩焚桥者小队，同区块小队成员进入隐匿状态（持续 3 回合）！");
            }
            if (enforce_cooldown && def.cooldown > 0) {
                state.warren.spell_cooldowns[spell_id] = def.cooldown;
                state.warren.just_cast_spell_id = spell_id;
            }
        }
        return ok;
    }

    // 复合沃伦编织施法（快本 Quick Ben 的招牌绝技）
    static bool cast_multi_warren_spell(
        Entity caster,
        Registry& reg,
        WorldState& state,
        const std::string& spell_name,
        const std::vector<SpellWeaveNode>& weave,
        Vec2i target_coord,
        std::vector<std::string>* out_logs = nullptr,
        int32_t base_damage_override = -1,
        DamageType dmg_type = DamageType::WarrenFire,
        int32_t aoe_radius = 0
    ) {
        if (!reg.has<WarrenChannelerComponent>(caster) || !reg.has<ActorComponent>(caster) ||
            !reg.get<ActorComponent>(caster).is_alive) {
            return false;
        }

        auto& channeler = reg.get<WarrenChannelerComponent>(caster);
        auto& actor = reg.get<ActorComponent>(caster);

        auto log_msg = [&](const std::string& s) {
            std::cout << s << "\n";
            if (out_logs) out_logs->push_back(s);
        };

        log_msg(">>> [沃伦施法] " + actor.name + " 开始引导复合术式: 【" + spell_name + "】");

        // 0. 奥塔拉尔反魔力场压制与扼杀检定
        std::vector<std::string> ota_logs;
        if (OtataralSystem::check_and_suppress_spell(caster, target_coord, reg, ota_logs)) {
            for (const auto& l : ota_logs) log_msg("  " + l);
            return false;
        }

        float total_stress = 0.0f;

        for (const auto& node : weave) {
            float affinity = channeler.get_affinity(node.warren);
            if (affinity <= 0.0f) {
                log_msg("    [失败] " + actor.name + " 无法感知或触碰未契约的沃伦通道!");
                return false;
            }

            float efficiency = std::clamp(affinity / 100.0f, 0.2f, 1.0f);
            float stress_cost = node.intensity * (1.2f - efficiency * 0.5f);
            total_stress += stress_cost;

            log_msg("    * 抽取沃伦通道强度: " + std::to_string(node.intensity).substr(0, 4)
                    + " (亲和度: " + std::to_string(affinity).substr(0, 4) + "%)");
        }

        channeler.current_stress += total_stress;

        // 全局阿扎斯监测累加（剧烈的法术回响向地脉深处蔓延）
        state.warren.azath_house_alertness += total_stress * 0.12f;
        log_msg("    * 施法压力 +" + std::to_string(total_stress).substr(0, 4)
                + " (当前负荷: " + std::to_string(channeler.current_stress).substr(0, 4) + "/"
                + std::to_string(channeler.max_safe_stress).substr(0, 4) + ")");
        log_msg("    * 达鲁基斯坦地脉异动: 阿扎斯警觉度上升至 "
                + std::to_string(state.warren.azath_house_alertness).substr(0, 4) + "%");

        if (channeler.current_stress > channeler.max_safe_stress) {
            trigger_overdraw_backfire(caster, reg, actor, channeler, state, out_logs);
        }

        if (base_damage_override != 0) {
            SectorId cast_sector = SectorId::PhoenixInnQuarter;
            ElevationLevel cast_elev = ElevationLevel::Street;
            if (reg.has<PositionComponent>(caster)) {
                const auto& cpos = reg.get<PositionComponent>(caster);
                cast_sector = cpos.sector;
                cast_elev = cpos.elevation;
            }
            resolve_spell_impact(
                caster, actor.faction, cast_sector, cast_elev, reg, state,
                spell_name, weave, target_coord, out_logs,
                base_damage_override, dmg_type, aoe_radius
            );
        }
        return true;
    }

    // 每回合施法压力自然衰减 + 阿扎斯地脉警觉度缓慢平复 + 法术冷却递减
    static void tick_stress_decay(
        Registry& reg,
        WorldState& state,
        float stress_decay = 14.0f,
        std::vector<std::string>* out_logs = nullptr
    ) {
        for (auto [ent, channeler, actor] : reg.view<WarrenChannelerComponent, ActorComponent>()) {
            (void)ent;
            if (!actor.is_alive) continue;
            if (channeler.current_stress > 0.0f) {
                channeler.current_stress = std::max(0.0f, channeler.current_stress - stress_decay);
                if (out_logs) {
                    out_logs->push_back("【沃伦调息】" + actor.name + " 舒缓法门负荷，当前压力降至 " +
                                        std::to_string(static_cast<int32_t>(channeler.current_stress)) + "/" +
                                        std::to_string(static_cast<int32_t>(channeler.max_safe_stress)));
                }
            }
        }
        if (state.warren.azath_house_alertness > 0.0f) {
            state.warren.azath_house_alertness = std::max(0.0f, state.warren.azath_house_alertness - 1.5f);
        }
        state.warren.tick_cooldowns();
    }

private:
    static void trigger_overdraw_backfire(
        Entity ent,
        Registry& reg,
        ActorComponent& actor,
        WarrenChannelerComponent& channeler,
        WorldState& state,
        std::vector<std::string>* out_logs
    ) {
        float overflow = channeler.current_stress - channeler.max_safe_stress;
        auto log_msg = [&](const std::string& s) {
            std::cout << s << "\n";
            if (out_logs) out_logs->push_back(s);
        };

        log_msg("    [警告!] 沃伦通道过载反噬! 溢出量: " + std::to_string(overflow).substr(0, 4));

        std::uniform_real_distribution<float> dist(0.0f, 1.0f);

        if (dist(state.warren.rng) < (overflow * 0.03f * state.deck.active_card.backfire_mult)) {
            int32_t chaos_dmg = static_cast<int32_t>(overflow * 1.5f);
            log_msg("    [反噬灾难!] 现实空间被撕裂，混沌能量灼烧法师神经! "
                    + actor.name + " 承受 " + std::to_string(chaos_dmg) + " 点真实混沌伤害!");
            CombatSystem::apply_damage(NULL_ENTITY, ent, chaos_dmg, DamageType::ChaosDisruption, reg, &state, out_logs);
            channeler.chaos_corruption += 15.0f;
        } else {
            log_msg("    [微度震颤] 脉轮过热，法门暂时出现啸鸣。");
        }
    }

    static void resolve_spell_impact(
        Entity caster,
        Faction caster_faction,
        SectorId cast_sector,
        ElevationLevel cast_elev,
        Registry& reg,
        WorldState& state,
        const std::string& spell_name,
        const std::vector<SpellWeaveNode>& weave,
        Vec2i target_coord,
        std::vector<std::string>* out_logs,
        int32_t base_damage_override = -1,
        DamageType dmg_type = DamageType::WarrenFire,
        int32_t aoe_radius = 0
    ) {
        (void)spell_name;
        auto log_msg = [&](const std::string& s) {
            std::cout << s << "\n";
            if (out_logs) out_logs->push_back(s);
        };

        for (auto [target_ent, pos, target_actor] : reg.view<PositionComponent, ActorComponent>()) {
            if (target_ent == caster || !target_actor.is_alive) continue;
            if (!FactionSystem::are_factions_hostile(caster_faction, target_actor.faction)) continue; // 仅命中敌对阵营，保护凤凰客栈/提斯·安迪尔/平民
            if (pos.sector != cast_sector) continue;              // 严格区块隔离
            // 地下层与地表隔离；屋顶可向街面倾泻法术，反之同层命中
            bool elev_ok = (pos.elevation == cast_elev) ||
                           (cast_elev == ElevationLevel::Rooftop && pos.elevation == ElevationLevel::Street);
            if (!elev_ok) continue;

            if (pos.coord.manhattan_dist(target_coord) <= aoe_radius) {
                int32_t total_dmg = 0;
                if (base_damage_override >= 0) {
                    total_dmg = static_cast<int32_t>(
                        static_cast<float>(base_damage_override) * state.deck.active_card.warren_power_mult);
                } else {
                    for (const auto& node : weave) {
                        total_dmg += static_cast<int32_t>(node.intensity * 1.2f * state.deck.active_card.warren_power_mult);
                    }
                }
                if (total_dmg <= 0) continue;

                log_msg("    => 命中目标 [" + target_actor.name + "] 于坐标 ("
                        + std::to_string(pos.coord.x) + ", " + std::to_string(pos.coord.y) + ")! 造成 "
                        + std::to_string(total_dmg) + " 点综合沃伦杀伤!");

                CombatSystem::apply_damage(
                    caster, target_ent, total_dmg, dmg_type,
                    reg, &state, out_logs, true, false
                );
                log_msg("       [" + target_actor.name + "] 剩余生命值: " + std::to_string(target_actor.hp));
            }
        }
    }
};

} // namespace Malazan
