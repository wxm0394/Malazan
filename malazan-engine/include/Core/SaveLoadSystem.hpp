#pragma once
#include "Core/ECS.hpp"
#include "Core/Types.hpp"
#include "Core/WorldState.hpp"
#include "Core/json.hpp"
#include "Core/AssetPaths.hpp"
#include "Components/Components.hpp"
#include "Components/AIComponent.hpp"
#include "Components/InventoryComponent.hpp"
#include "Components/OtataralComponent.hpp"
#include "Components/DragnipurComponent.hpp"
#include "Components/FactionReputationComponent.hpp"
#include "Components/BossComponent.hpp"
#include "Components/StatusEffectComponent.hpp"
#include "Items/Item.hpp"
#include "World/DarujhistanMap.hpp"
#include "World/WorldSector.hpp"
#include "Story/StorylineSystem.hpp"

#include <chrono>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace Malazan {

using json = nlohmann::json;

inline void to_json(json& j, const Entity& e) {
    j = json{{"index", e.index}, {"gen", e.generation}};
}

inline void from_json(const json& j, Entity& e) {
    if (j.is_object()) {
        e = Entity{j.value("index", Entity::INVALID_INDEX), j.value("gen", 0u)};
    } else if (j.is_number_unsigned() || j.is_number_integer()) {
        e = Entity::from_legacy_id(j.get<uint32_t>());
    } else {
        e = NULL_ENTITY;
    }
}

#ifndef MALAZAN_ENGINE_VERSION
#define MALAZAN_ENGINE_VERSION "0.6.0"
#endif

class SaveLoadSystem {
public:
    static constexpr int32_t SAVE_FORMAT_VERSION = 2;

    static std::string serialize_rng(const std::mt19937& rng) {
        std::ostringstream oss;
        oss << rng;
        return oss.str();
    }

    static void deserialize_rng(std::mt19937& rng, const std::string& data) {
        if (data.empty()) return;
        std::istringstream iss(data);
        std::mt19937 tmp;
        if (iss >> tmp) {
            rng = tmp;
        }
    }
    static std::string current_utc_timestamp() {
        auto now = std::chrono::system_clock::now();
        std::time_t t = std::chrono::system_clock::to_time_t(now);
        std::tm utc_tm{};
#if defined(_WIN32)
        gmtime_s(&utc_tm, &t);
#else
        gmtime_r(&t, &utc_tm);
#endif
        std::ostringstream oss;
        oss << std::put_time(&utc_tm, "%Y-%m-%dT%H:%M:%SZ");
        return oss.str();
    }

    // 读档全量重建后，按角色特征重新解析核心实体句柄（供视口与小队协同使用）
    static void resolve_key_entities(
        Registry& reg,
        Entity& out_quick_ben,
        Entity& out_claw
    ) {
        out_quick_ben = NULL_ENTITY;
        out_claw = NULL_ENTITY;
        for (auto [ent, actor] : reg.view<ActorComponent>()) {
            if (out_quick_ben == NULL_ENTITY && actor.actor_id == "quick_ben") {
                out_quick_ben = ent;
            }
            if (out_claw == NULL_ENTITY && actor.faction == Faction::ImperialClaw) {
                out_claw = ent;
            }
        }
    }

    static bool save_game(
        const std::string& filepath,
        Registry& reg,
        const DarujhistanMap& map,
        const WorldState& state,
        Entity player,
        std::vector<std::string>& out_logs,
        const WorldManager* world = nullptr
    ) {
        try {
            std::string resolved_save = resolve_writable_path(filepath);
            std::filesystem::path p(resolved_save);
            if (p.has_parent_path()) {
                std::filesystem::create_directories(p.parent_path());
            }

            json root;
            root["save_format_version"] = SAVE_FORMAT_VERSION;
            root["engine_version"] = std::string("Malazan-") + MALAZAN_ENGINE_VERSION + "-FullEntity";
            root["save_timestamp"] = current_utc_timestamp();

            // 1. 世界全局状态 (WorldState)
            root["global_tick"] = state.turn.global_tick_count;
            json azath_arr = json::array();
            for (const auto& tp : state.storyline.azath_sealed_tiles) {
                azath_arr.push_back({{"x", tp.x}, {"y", tp.y}});
            }
            root["storyline"] = {
                {"current_act", static_cast<uint8_t>(state.storyline.current_act)},
                {"claws_eliminated", state.storyline.claws_eliminated},
                {"claws_required", state.storyline.claws_required},
                {"boss_raest_entity", state.storyline.boss_raest_entity},
                {"azath_sealed_tiles", azath_arr},
                {"destroyed_claw_demon_corpses", state.storyline.destroyed_claw_demon_corpses}
            };
            root["azath_alertness"] = state.warren.azath_house_alertness;
            root["active_tarot_card"] = {
                {"title", state.deck.active_card.title},
                {"house", static_cast<uint8_t>(state.deck.active_card.house)},
                {"patron_name", state.deck.active_card.patron_name},
                {"omen_description", state.deck.active_card.omen_description},
                {"warren_power_mult", state.deck.active_card.warren_power_mult},
                {"stealth_mult", state.deck.active_card.stealth_mult},
                {"oponn_gamble_chance", state.deck.active_card.oponn_gamble_chance},
                {"backfire_mult", state.deck.active_card.backfire_mult},
                {"moranth_blast_mult", state.deck.active_card.moranth_blast_mult}
            };
            root["active_sector"] = static_cast<uint8_t>(world ? world->active_sector_id() : SectorId::PhoenixInnQuarter);
            root["player_entity"] = player;
            root["next_entity_id"] = reg.next_entity_id();
            root["entity_generations"] = reg.generations();

            // 2. 全实体级完整序列化（覆盖所有 NPC、队友、敌人、Boss、蓝火节点与全部 15 种 ECS 组件）
            json entities_arr = json::array();
            for (Entity ent : reg.active_entities()) {
                json ej;
                ej["id"] = ent;

                if (reg.has<ActorComponent>(ent)) {
                    const auto& a = reg.get<ActorComponent>(ent);
                    ej["actor"] = {
                        {"name", a.name},
                        {"faction", static_cast<uint8_t>(a.faction)},
                        {"hp", a.hp},
                        {"max_hp", a.max_hp},
                        {"is_alive", a.is_alive},
                        {"actor_id", a.actor_id},
                        {"death_turn", a.death_turn}
                    };
                }

                if (reg.has<PositionComponent>(ent)) {
                    const auto& pos = reg.get<PositionComponent>(ent);
                    ej["position"] = {
                        {"x", pos.coord.x},
                        {"y", pos.coord.y},
                        {"elevation", static_cast<uint8_t>(pos.elevation)},
                        {"can_climb_roofs", pos.can_climb_roofs},
                        {"rooftop_jump_range", pos.rooftop_jump_range},
                        {"sector", static_cast<uint8_t>(pos.sector)}
                    };
                }

                if (reg.has<TurnEnergyComponent>(ent)) {
                    const auto& te = reg.get<TurnEnergyComponent>(ent);
                    ej["turn_energy"] = {
                        {"energy", te.energy},
                        {"speed", te.speed}
                    };
                }

                if (reg.has<WarrenChannelerComponent>(ent)) {
                    const auto& wc = reg.get<WarrenChannelerComponent>(ent);
                    json aff_obj = json::object();
                    for (const auto& [wtype, val] : wc.affinities) {
                        aff_obj[std::to_string(static_cast<uint8_t>(wtype))] = val;
                    }
                    ej["warren_channeler"] = {
                        {"affinities", aff_obj},
                        {"current_stress", wc.current_stress},
                        {"max_safe_stress", wc.max_safe_stress},
                        {"chaos_corruption", wc.chaos_corruption}
                    };
                }

                if (reg.has<ReactionComponent>(ent)) {
                    ej["reactions"] = reg.get<ReactionComponent>(ent).reactions;
                }

                if (reg.has<MoraleComponent>(ent)) {
                    const auto& mc = reg.get<MoraleComponent>(ent);
                    ej["morale"] = {
                        {"morale", mc.morale},
                        {"bravery", mc.bravery},
                        {"bravery_exp", mc.bravery_exp},
                        {"panicked_turns", mc.panicked_turns}
                    };
                }

                if (reg.has<StealthComponent>(ent)) {
                    const auto& st = reg.get<StealthComponent>(ent);
                    ej["stealth"] = {
                        {"in_stealth", st.in_stealth},
                        {"stealth_power", st.stealth_power},
                        {"noise_radius", st.noise_radius},
                        {"stealth_turns", st.stealth_turns}
                    };
                }

                if (reg.has<BlueFireNodeComponent>(ent)) {
                    const auto& bf = reg.get<BlueFireNodeComponent>(ent);
                    ej["blue_fire_node"] = {
                        {"x", bf.coord.x},
                        {"y", bf.coord.y},
                        {"gas_pressure", bf.gas_pressure},
                        {"is_lit", bf.is_lit},
                        {"is_leaking", bf.is_leaking},
                        {"blast_yield", bf.blast_yield},
                        {"blast_radius", bf.blast_radius},
                        {"sector", static_cast<uint8_t>(bf.sector)},
                        {"elevation", static_cast<uint8_t>(bf.elevation)}
                    };
                }

                if (reg.has<MoranthMunitionComponent>(ent)) {
                    const auto& mm = reg.get<MoranthMunitionComponent>(ent);
                    json ammo_obj = json::object();
                    for (const auto& [mtype, count] : mm.ammo) {
                        ammo_obj[std::to_string(static_cast<uint8_t>(mtype))] = count;
                    }
                    ej["moranth_munition"] = {{"ammo", ammo_obj}};
                }

                if (reg.has<TacticalElevationComponent>(ent)) {
                    const auto& tec = reg.get<TacticalElevationComponent>(ent);
                    ej["tactical_elevation"] = {
                        {"high_ground_dmg_bonus", tec.high_ground_dmg_bonus},
                        {"low_ground_hit_penalty", tec.low_ground_hit_penalty}
                    };
                }

                if (reg.has<AIComponent>(ent)) {
                    const auto& ai = reg.get<AIComponent>(ent);
                    json wps = json::array();
                    for (const auto& wp : ai.patrol_waypoints) {
                        wps.push_back({wp.x, wp.y});
                    }
                    ej["ai"] = {
                        {"state", static_cast<uint8_t>(ai.state)},
                        {"target_x", ai.target_interest_pos.x},
                        {"target_y", ai.target_interest_pos.y},
                        {"sight_range", ai.sight_range},
                        {"hearing_range", ai.hearing_range},
                        {"attack_range", ai.attack_range},
                        {"attack_power", ai.attack_power},
                        {"alert_meter", ai.alert_meter},
                        {"patrol_waypoints", wps},
                        {"current_waypoint_idx", ai.current_waypoint_idx},
                        {"skill_cooldown", ai.skill_cooldown}
                    };
                }

                if (reg.has<JaghutTyrantComponent>(ent)) {
                    const auto& jt = reg.get<JaghutTyrantComponent>(ent);
                    ej["jaghut_tyrant"] = {
                        {"is_empowered", jt.is_empowered},
                        {"omtose_blizzard_timer", jt.omtose_blizzard_timer},
                        {"frost_armor", jt.frost_armor},
                        {"aura_radius", jt.aura_radius},
                        {"is_sealed_in_azath", jt.is_sealed_in_azath},
                        {"phase", static_cast<uint8_t>(jt.phase)},
                        {"bulwark_cooldown", jt.bulwark_cooldown},
                        {"phase3_rift_opened", jt.phase3_rift_opened}
                    };
                }

                if (reg.has<FinnestRelicComponent>(ent)) {
                    const auto& fr = reg.get<FinnestRelicComponent>(ent);
                    ej["finnest_relic"] = {
                        {"x", fr.current_coord.x},
                        {"y", fr.current_coord.y},
                        {"is_unsealed", fr.is_unsealed},
                        {"chaotic_attraction", fr.chaotic_attraction}
                    };
                }

                if (reg.has<DragnipurComponent>(ent)) {
                    const auto& drag = reg.get<DragnipurComponent>(ent);
                    json souls_arr = json::array();
                    for (const auto& s : drag.trapped_souls) {
                        souls_arr.push_back({
                            {"name", s.name},
                            {"former_faction", static_cast<uint8_t>(s.former_faction)},
                            {"combat_power", s.combat_power},
                            {"pull_effort", s.pull_effort}
                        });
                    }
                    ej["dragnipur"] = {
                        {"trapped_souls", souls_arr},
                        {"wagon_weight", drag.wagon_weight},
                        {"chaos_pursuit_distance", drag.chaos_pursuit_distance},
                        {"terror_aura_radius", drag.terror_aura_radius},
                        {"is_drawn", drag.is_drawn}
                    };
                }

                if (reg.has<InventoryComponent>(ent)) {
                    const auto& inv = reg.get<InventoryComponent>(ent);
                    json inv_j;
                    inv_j["max_capacity"] = inv.max_capacity;
                    if (inv.equipped_main_hand.has_value()) {
                        inv_j["equipped_main_hand"] = serialize_item(*inv.equipped_main_hand);
                    }
                    if (inv.equipped_off_hand.has_value()) {
                        inv_j["equipped_off_hand"] = serialize_item(*inv.equipped_off_hand);
                    }
                    if (inv.equipped_armor.has_value()) {
                        inv_j["equipped_armor"] = serialize_item(*inv.equipped_armor);
                    }
                    if (inv.equipped_relic.has_value()) {
                        inv_j["equipped_relic"] = serialize_item(*inv.equipped_relic);
                    }
                    json bp_arr = json::array();
                    for (const auto& item : inv.backpack) {
                        bp_arr.push_back(serialize_item(item));
                    }
                    inv_j["backpack"] = bp_arr;
                    ej["inventory"] = inv_j;
                }

                if (reg.has<OtataralComponent>(ent)) {
                    const auto& ota = reg.get<OtataralComponent>(ent);
                    ej["otataral"] = {
                        {"radius", ota.radius},
                        {"deaden_intensity", ota.deaden_intensity},
                        {"is_active", ota.is_active}
                    };
                }

                if (reg.has<FactionReputationComponent>(ent)) {
                    const auto& rep = reg.get<FactionReputationComponent>(ent);
                    json rep_j = json::object();
                    for (const auto& [fac, val] : rep.standing) {
                        rep_j[std::to_string(static_cast<uint8_t>(fac))] = val;
                    }
                    ej["faction_reputation"] = {{"standing", rep_j}};
                }

                if (reg.has<StatusEffectComponent>(ent)) {
                    const auto& st = reg.get<StatusEffectComponent>(ent);
                    json st_arr = json::array();
                    for (const auto& inst : st.effects) {
                        st_arr.push_back({
                            {"type", static_cast<uint8_t>(inst.type)},
                            {"remaining_turns", inst.remaining_turns},
                            {"potency", inst.potency}
                        });
                    }
                    ej["status_effects"] = st_arr;
                }

                entities_arr.push_back(std::move(ej));
            }
            root["entities"] = std::move(entities_arr);

            // 3. 地图状态保存 (支持多区块坍塌屋顶 + 单地图兼容)
            if (world) {
                json sector_roofs = json::object();
                json sector_covers = json::object();
                for (const auto& [sid, sec_ptr] : world->sectors()) {
                    if (!sec_ptr) continue;
                    std::string skey = std::to_string(static_cast<uint8_t>(sid));
                    sector_roofs[skey] = collect_collapsed_roofs(sec_ptr->map());
                    sector_covers[skey] = collect_destroyed_covers(sec_ptr->map());
                }
                root["sector_collapsed_roofs"] = std::move(sector_roofs);
                root["sector_destroyed_covers"] = std::move(sector_covers);
            }
            root["map_collapsed_roofs"] = collect_collapsed_roofs(map);
            root["map_destroyed_covers"] = collect_destroyed_covers(map);

            // 4. 灾害系统 (瓦斯气云)
            json gas_arr = json::array();
            for (const auto& g : state.hazards.active_gas_clouds) {
                gas_arr.push_back({
                    {"x", g.pos.x},
                    {"y", g.pos.y},
                    {"elevation", static_cast<uint8_t>(g.elev)},
                    {"concentration", g.concentration},
                    {"is_combustible", g.is_combustible},
                    {"sector", static_cast<uint8_t>(g.sector)}
                });
            }
            root["gas_clouds"] = gas_arr;
            json fire_arr = json::array();
            for (const auto& f : state.hazards.active_fires) {
                fire_arr.push_back({
                    {"x", f.pos.x},
                    {"y", f.pos.y},
                    {"elevation", static_cast<uint8_t>(f.elev)},
                    {"turns_remaining", f.turns_remaining},
                    {"burn_damage", f.burn_damage},
                    {"sector", static_cast<uint8_t>(f.sector)},
                    {"spread_generation", f.spread_generation}
                });
            }
            root["burning_tiles"] = fire_arr;

            auto collect_scorched = [](const DarujhistanMap& m) {
                json arr = json::array();
                for (int32_t sy = 0; sy < m.height(); ++sy) {
                    for (int32_t sx = 0; sx < m.width(); ++sx) {
                        for (ElevationLevel se : {ElevationLevel::Underground, ElevationLevel::Street, ElevationLevel::Rooftop}) {
                            if (m.get_cell({sx, sy}, se).is_scorched) {
                                arr.push_back({{"x", sx}, {"y", sy}, {"elevation", static_cast<uint8_t>(se)}});
                            }
                        }
                    }
                }
                return arr;
            };
            root["scorched_tiles"] = collect_scorched(map);
            if (world) {
                json sec_sc = json::object();
                for (const auto& [sid, sec_ptr] : world->sectors()) {
                    if (!sec_ptr) continue;
                    sec_sc[std::to_string(static_cast<uint8_t>(sid))] = collect_scorched(sec_ptr->map());
                }
                root["sector_scorched_tiles"] = sec_sc;
            }

            // 5. 沃伦裂隙状态
            root["local_planar_stress"] = state.rifts.local_planar_stress;
            json rifts_arr = json::array();
            for (const auto& r : state.rifts.active_rifts) {
                rifts_arr.push_back({
                    {"x", r.pos.x},
                    {"y", r.pos.y},
                    {"elevation", static_cast<uint8_t>(r.elev)},
                    {"type", static_cast<uint8_t>(r.type)},
                    {"instability", r.instability},
                    {"danger_radius", r.danger_radius},
                    {"demon_spawned", r.demon_spawned},
                    {"is_open", r.is_open},
                    {"sector", static_cast<uint8_t>(r.sector)}
                });
            }
            root["warren_rifts"] = rifts_arr;

            // 6. 工兵已布设地雷
            json mines_arr = json::array();
            for (const auto& m : state.squad.deployed_mines) {
                mines_arr.push_back({
                    {"x", m.pos.x},
                    {"y", m.pos.y},
                    {"elevation", static_cast<uint8_t>(m.elev)},
                    {"damage", m.damage},
                    {"trigger_dist", m.trigger_dist},
                    {"placed_by", static_cast<uint8_t>(m.placed_by)},
                    {"is_armed", m.is_armed},
                    {"sector", static_cast<uint8_t>(m.sector)}
                });
            }
            root["deployed_mines"] = mines_arr;

            // 7. 跨区块支线与事件状态 (SideQuestState)
            json quests_arr = json::array();
            for (const auto& q : state.quests.quests) {
                quests_arr.push_back({
                    {"id", static_cast<uint8_t>(q.id)},
                    {"title", q.title},
                    {"objective", q.objective},
                    {"target_sector", static_cast<uint8_t>(q.target_sector)},
                    {"status", static_cast<uint8_t>(q.status)},
                    {"progress", q.progress},
                    {"required", q.required},
                    {"baseline_count", q.baseline_count}
                });
            }
            root["side_quests"] = {
                {"quests", quests_arr},
                {"catacombs_entered", state.quests.catacombs_entered},
                {"barrow_entered", state.quests.barrow_entered},
                {"barrow_ambush_spawned", state.quests.barrow_ambush_spawned},
                {"raest_finnest_weakened", state.quests.raest_finnest_weakened},
                {"estate_entered", state.quests.estate_entered},
                {"lake_entered", state.quests.lake_entered},
                {"estate_cast_spawned", state.quests.estate_cast_spawned},
                {"lake_cast_spawned", state.quests.lake_cast_spawned}
            };
            root["audio"] = {
                {"current_bgm", static_cast<uint8_t>(state.audio.current_bgm)},
                {"muted", state.audio.muted}
            };
            json chron_arr = json::array();
            for (const auto& ce : state.narrative.chronicle) {
                chron_arr.push_back({
                    {"tick", ce.tick},
                    {"pov", static_cast<uint8_t>(ce.pov)},
                    {"title", ce.title},
                    {"text", ce.text}
                });
            }
            root["narrative"] = {
                {"active_pov", static_cast<uint8_t>(state.narrative.active_pov)},
                {"unlocked_ending", static_cast<uint8_t>(state.narrative.unlocked_ending)},
                {"lorn_finnest_planted", state.narrative.lorn_finnest_planted},
                {"rake_pact_sealed", state.narrative.rake_pact_sealed},
                {"kruppe_dream_council", state.narrative.kruppe_dream_council},
                {"vorcan_guild_truce", state.narrative.vorcan_guild_truce},
                {"crokus_coin_flipped", state.narrative.crokus_coin_flipped},
                {"baruk_council_intel", state.narrative.baruk_council_intel},
                {"paran_finnest_alliance", state.narrative.paran_finnest_alliance},
                {"epilogue_modal_pending", state.narrative.epilogue_modal_pending},
                {"chronicle", chron_arr}
            };

            // 战利品掉落状态持久化
            json drops_arr = json::array();
            for (const auto& gd : state.loot.ground_drops) {
                drops_arr.push_back({
                    {"drop_id", gd.drop_id},
                    {"sector", static_cast<uint8_t>(gd.sector)},
                    {"x", gd.coord.x},
                    {"y", gd.coord.y},
                    {"elevation", static_cast<uint8_t>(gd.elevation)},
                    {"item", serialize_item(gd.item)},
                    {"source_name", gd.source_name}
                });
            }
            root["loot"] = {
                {"next_drop_id", state.loot.next_drop_id},
                {"total_drops_generated", state.loot.total_drops_generated},
                {"total_items_looted", state.loot.total_items_looted},
                {"ground_drops", drops_arr}
            };

            // 阵营遭遇战状态持久化
            json sk_arr = json::array();
            for (const auto& sk : state.skirmishes.skirmishes) {
                sk_arr.push_back({
                    {"id", static_cast<uint8_t>(sk.id)},
                    {"title", sk.title},
                    {"sector", static_cast<uint8_t>(sk.sector)},
                    {"started", sk.started},
                    {"resolved", sk.resolved},
                    {"current_wave", sk.current_wave},
                    {"max_waves", sk.max_waves},
                    {"turns_elapsed", sk.turns_elapsed},
                    {"faction_a_kills", sk.faction_a_kills},
                    {"faction_b_kills", sk.faction_b_kills},
                    {"victor_summary", sk.victor_summary}
                });
            }
            root["skirmishes"] = sk_arr;

            // Phase 11: 三人小队主控与合击协同状态持久化
            root["squad_tactics"] = {
                {"active_slot", static_cast<uint8_t>(state.squad.active_slot)},
                {"combo_gauge", state.squad.combo_gauge},
                {"combo_cooldown", state.squad.combo_cooldown},
                {"covering_fire_cooldown", state.squad.covering_fire_cooldown},
                {"total_combos_executed", state.squad.total_combos_executed},
                {"follow_leader", state.squad.follow_leader},
                {"formation", static_cast<uint8_t>(state.squad.formation)}
            };

            // Phase 13: 战术警戒哨戒与状态统计持久化
            json ow_arr = json::array();
            for (const auto& ow : state.tactics.active_overwatches) {
                ow_arr.push_back({
                    {"watcher", ow.watcher},
                    {"slot", static_cast<uint8_t>(ow.slot)},
                    {"sector", static_cast<uint8_t>(ow.sector)},
                    {"range", ow.range},
                    {"shots_remaining", ow.shots_remaining}
                });
            }
            root["tactics"] = {
                {"active_overwatches", ow_arr},
                {"total_overwatch_triggers", state.tactics.total_overwatch_triggers},
                {"total_flanks_executed", state.tactics.total_flanks_executed},
                {"total_high_ground_strikes", state.tactics.total_high_ground_strikes},
                {"total_status_ticks", state.tactics.total_status_ticks},
                {"total_covers_destroyed", state.tactics.total_covers_destroyed},
                {"total_sniper_shots", state.tactics.total_sniper_shots}
            };

            // Batch C2: 序列化法术冷却、已领取对话奖励与全部 RNG 状态
            json scd_obj = json::object();
            for (const auto& [sid, cd] : state.warren.spell_cooldowns) {
                scd_obj[sid] = cd;
            }
            root["warren_spell_cooldowns"] = scd_obj;
            root["warren_just_cast_spell_id"] = state.warren.just_cast_spell_id;

            json claimed_arr = json::array();
            for (const auto& key : state.narrative.claimed_dialogue_rewards) {
                claimed_arr.push_back(key);
            }
            root["claimed_dialogue_rewards"] = claimed_arr;

            root["rng_state"] = {
                {"deck", serialize_rng(state.deck.rng)},
                {"warren", serialize_rng(state.warren.rng)},
                {"ai", serialize_rng(state.ai_rng)}
            };

            // 原子写入：先写入 .tmp 并校验落盘完整，再 rename 替换目标存档，杜绝半截坏档
            std::filesystem::path tmp_path(resolved_save + ".tmp");
            {
                std::ofstream out_file(tmp_path, std::ios::out | std::ios::trunc | std::ios::binary);
                if (!out_file.is_open()) {
                    out_logs.push_back("[存档失败] 无法创建临时存档文件: " + tmp_path.string());
                    return false;
                }
                const std::string payload = root.dump(2);
                out_file.write(payload.data(), static_cast<std::streamsize>(payload.size()));
                out_file.flush();
                if (!out_file.good()) {
                    out_file.close();
                    std::error_code ec;
                    std::filesystem::remove(tmp_path, ec);
                    out_logs.push_back("[存档失败] 写入临时存档时发生 I/O 错误: " + filepath);
                    return false;
                }
            }
            std::error_code ren_ec;
            std::filesystem::rename(tmp_path, p, ren_ec);
            if (ren_ec) {
                // Windows 上若目标已存在时某些环境 rename 需先移除旧目标
                std::error_code rm_ec;
                std::filesystem::remove(p, rm_ec);
                ren_ec.clear();
                std::filesystem::rename(tmp_path, p, ren_ec);
                if (ren_ec) {
                    std::error_code cl_ec;
                    std::filesystem::remove(tmp_path, cl_ec);
                    out_logs.push_back("[存档失败] 原子替换存档文件失败: " + ren_ec.message());
                    return false;
                }
            }
            out_logs.push_back("=================================================================");
            out_logs.push_back("【全实体世界存档成功】进度已安全写入: " + filepath);
            out_logs.push_back("已序列化实体数: " + std::to_string(reg.entity_count())
                               + " | 时间片: Tick " + std::to_string(state.turn.global_tick_count)
                               + " | 剧幕: " + StorylineSystem::get_act_title(state));
            out_logs.push_back("=================================================================");
            return true;
        } catch (const std::exception& e) {
            out_logs.push_back(std::string("[存档异常] ") + e.what());
            return false;
        }
    }

    // 支持从完全空的 Registry + 初始 WorldState 完整重建所有动态生成的 NPC、敌人、Boss 与环境状态
    static bool load_game(
        const std::string& filepath,
        Registry& reg,
        DarujhistanMap& map,
        WorldState& state,
        Entity& player,
        std::vector<std::string>& out_logs,
        WorldManager* world = nullptr
    ) {
        try {
            std::string resolved_load = resolve_asset_path(filepath);
            if (!std::filesystem::exists(resolved_load)) resolved_load = resolve_writable_path(filepath);
            std::ifstream in_file(resolved_load);
            if (!in_file.is_open()) {
                out_logs.push_back("[读档失败] 未找到存档文件: " + filepath);
                return false;
            }

            json root = json::parse(in_file);
            if (!root.is_object()) {
                out_logs.push_back("[读档失败] 存档根结构无效（非 JSON 对象）。");
                return false;
            }
            if (root.contains("save_format_version")) {
                if (!root["save_format_version"].is_number_integer()) {
                    out_logs.push_back("[读档失败] 存档版本号字段格式损坏。");
                    return false;
                }
                int32_t fmt_ver = root["save_format_version"].get<int32_t>();
                if (fmt_ver < 1 || fmt_ver > SAVE_FORMAT_VERSION) {
                    out_logs.push_back("[读档失败] 不支持的存档格式版本 v" + std::to_string(fmt_ver) +
                                       "（当前引擎支持 v1~v" + std::to_string(SAVE_FORMAT_VERSION) + "）。");
                    return false;
                }
            }
            if (root.contains("entities") && !root["entities"].is_array()) {
                out_logs.push_back("[读档失败] 存档 entities 字段格式损坏。");
                return false;
            }

            // 事务性读档：先备份当前实时状态（含全部区块地图与单图），若反序列化中途抛异常则全量无损回滚
            Registry backup_reg = std::move(reg);
            WorldState backup_state = state;
            Entity backup_player = player;
            SectorId backup_sector = world ? world->active_sector_id() : SectorId::PhoenixInnQuarter;
            DarujhistanMap backup_map = map;
            std::unordered_map<SectorId, DarujhistanMap> backup_sector_maps;
            if (world) {
                for (auto& [sid, sec_ptr] : world->sectors()) {
                    if (sec_ptr) backup_sector_maps.emplace(sid, sec_ptr->map());
                }
            }
            try {
            // 1. 先撤回上一局遗留的阿扎斯封印墙体，避免读入封印前存档时旧墙残留
            if (!state.storyline.azath_sealed_tiles.empty()) {
                DarujhistanMap& prev_az_map = (world && world->has_sector(SectorId::PhoenixInnQuarter))
                    ? world->get_sector(SectorId::PhoenixInnQuarter).map()
                    : map;
                for (const auto& tp : state.storyline.azath_sealed_tiles) {
                    if (prev_az_map.in_bounds(tp)) {
                        auto& street = prev_az_map.get_cell(tp, ElevationLevel::Street);
                        if (street.terrain == TileTerrain::AzathRootNode) {
                            street.terrain = street.original_street_terrain;
                            bool orig_wall = (street.original_street_terrain == TileTerrain::BuildingWall);
                            street.blocks_movement = orig_wall;
                            street.blocks_sight = orig_wall;
                        }
                    }
                }
            }

            // 清空现有世界与 ECS 注册表，确保可从空 Registry 无损重建
            state.reset();
            reg.clear();

            // 2. 恢复 WorldState 全局状态
            state.turn.global_tick_count = root.value("global_tick", static_cast<uint64_t>(0));
            if (root.contains("storyline") && root["storyline"].is_object()) {
                const auto& st = root["storyline"];
                state.storyline.current_act = static_cast<StoryAct>(st.value("current_act", static_cast<uint8_t>(StoryAct::Act1_Infiltration)));
                state.storyline.claws_eliminated = st.value("claws_eliminated", 0);
                state.storyline.claws_required = st.value("claws_required", 1);
                state.storyline.boss_raest_entity = st.value("boss_raest_entity", NULL_ENTITY);
                state.storyline.destroyed_claw_demon_corpses = st.value("destroyed_claw_demon_corpses", static_cast<uint32_t>(0));
                state.storyline.azath_sealed_tiles.clear();
                if (st.contains("azath_sealed_tiles") && st["azath_sealed_tiles"].is_array()) {
                    DarujhistanMap& az_map = (world && world->has_sector(SectorId::PhoenixInnQuarter))
                        ? world->get_sector(SectorId::PhoenixInnQuarter).map()
                        : map;
                    for (const auto& t : st["azath_sealed_tiles"]) {
                        Vec2i tp{t.value("x", 0), t.value("y", 0)};
                        state.storyline.azath_sealed_tiles.push_back(tp);
                        if (az_map.in_bounds(tp)) {
                            auto& street = az_map.get_cell(tp, ElevationLevel::Street);
                            street.terrain = TileTerrain::AzathRootNode;
                            street.blocks_movement = true;
                            street.blocks_sight = true;
                        }
                    }
                }
            } else {
                state.storyline.current_act = static_cast<StoryAct>(root.value("current_act", static_cast<uint8_t>(StoryAct::Act1_Infiltration)));
            }

            state.warren.azath_house_alertness = root.value("azath_alertness", 0.0f);
            if (world && root.contains("active_sector")) {
                world->set_active_sector(static_cast<SectorId>(root["active_sector"].get<uint8_t>()));
            }

            if (root.contains("active_tarot_card")) {
                if (root["active_tarot_card"].is_object()) {
                    const auto& c = root["active_tarot_card"];
                    state.deck.active_card = TarotCard{
                        .title = c.value("title", "沉睡地母 (The Sleeping Mother)"),
                        .house = static_cast<DeckHouse>(c.value("house", static_cast<uint8_t>(DeckHouse::HighHouseLife))),
                        .patron_name = c.value("patron_name", "伯恩 (Burn)"),
                        .omen_description = c.value("omen_description", ""),
                        .warren_power_mult = c.value("warren_power_mult", 1.0f),
                        .stealth_mult = c.value("stealth_mult", 1.0f),
                        .oponn_gamble_chance = c.value("oponn_gamble_chance", 0.0f),
                        .backfire_mult = c.value("backfire_mult", 1.0f),
                        .moranth_blast_mult = c.value("moranth_blast_mult", 1.0f)
                    };
                } else if (root["active_tarot_card"].is_string()) {
                    std::string saved_title = root["active_tarot_card"].get<std::string>();
                    for (const auto& card : state.deck.deck) {
                        if (card.title == saved_title) {
                            state.deck.active_card = card;
                            break;
                        }
                    }
                }
            }

            // 3. 全实体重建
            if (root.contains("entities") && root["entities"].is_array()) {
                for (const auto& ej : root["entities"]) {
                    Entity ent = reg.create_entity_with_id(ej.value("id", NULL_ENTITY));

                    if (ej.contains("actor")) {
                        const auto& a = ej["actor"];
                        std::string loaded_name = a.value("name", std::string{"Unnamed"});
                        std::string loaded_id = a.value("actor_id", std::string{});
                        if (loaded_id.empty()) {
                            loaded_id = ActorComponent::infer_actor_id(loaded_name);
                        }
                        reg.emplace<ActorComponent>(ent, ActorComponent{
                            .name = std::move(loaded_name),
                            .faction = static_cast<Faction>(a.value("faction", static_cast<uint8_t>(Faction::NeutralCivilians))),
                            .hp = a.value("hp", 100),
                            .max_hp = a.value("max_hp", 100),
                            .is_alive = a.value("is_alive", true),
                            .actor_id = std::move(loaded_id),
                            .death_turn = a.value("death_turn", -1)
                        });
                    }

                    if (ej.contains("position")) {
                        const auto& pos = ej["position"];
                        reg.emplace<PositionComponent>(ent, PositionComponent{
                            .coord = {pos.value("x", 0), pos.value("y", 0)},
                            .elevation = static_cast<ElevationLevel>(pos.value("elevation", static_cast<uint8_t>(ElevationLevel::Street))),
                            .can_climb_roofs = pos.value("can_climb_roofs", false),
                            .rooftop_jump_range = pos.value("rooftop_jump_range", 2),
                            .sector = static_cast<SectorId>(pos.value("sector", static_cast<uint8_t>(SectorId::PhoenixInnQuarter)))
                        });
                    }

                    if (ej.contains("turn_energy")) {
                        const auto& te = ej["turn_energy"];
                        reg.emplace<TurnEnergyComponent>(ent, TurnEnergyComponent{
                            .energy = te.value("energy", 0),
                            .speed = te.value("speed", 1000)
                        });
                    }

                    if (ej.contains("warren_channeler")) {
                        const auto& wc_j = ej["warren_channeler"];
                        WarrenChannelerComponent wc;
                        wc.current_stress = wc_j.value("current_stress", 0.0f);
                        wc.max_safe_stress = wc_j.value("max_safe_stress", 100.0f);
                        wc.chaos_corruption = wc_j.value("chaos_corruption", 0.0f);
                        if (wc_j.contains("affinities") && wc_j["affinities"].is_object()) {
                            for (auto& [k, v] : wc_j["affinities"].items()) {
                                wc.affinities[static_cast<WarrenType>(std::stoi(k))] = v.get<float>();
                            }
                        }
                        reg.emplace<WarrenChannelerComponent>(ent, std::move(wc));
                    }

                    if (ej.contains("reactions")) {
                        reg.emplace<ReactionComponent>(ent, ReactionComponent{
                            .reactions = ej.value("reactions", 50)
                        });
                    } else if (ej.contains("actor")) {
                        reg.emplace<ReactionComponent>(ent, ReactionComponent{.reactions = 50});
                    }

                    if (ej.contains("morale") && ej["morale"].is_object()) {
                        const auto& mj = ej["morale"];
                        reg.emplace<MoraleComponent>(ent, MoraleComponent{
                            .morale = mj.value("morale", 100),
                            .bravery = mj.value("bravery", 55),
                            .bravery_exp = mj.value("bravery_exp", 0),
                            .panicked_turns = mj.value("panicked_turns", 0)
                        });
                    } else if (ej.contains("actor")) {
                        reg.emplace<MoraleComponent>(ent, MoraleComponent{});
                    }

                    if (ej.contains("stealth")) {
                        const auto& st = ej["stealth"];
                        bool loaded_stealth = st.value("in_stealth", false);
                        int32_t loaded_turns = st.value("stealth_turns", 0);
                        if (loaded_stealth && loaded_turns <= 0) {
                            loaded_turns = 3; // 兼容旧存档：补齐默认隐匿持续回合，避免永久隐身
                        }
                        reg.emplace<StealthComponent>(ent, StealthComponent{
                            .in_stealth = loaded_stealth,
                            .stealth_power = st.value("stealth_power", 60.0f),
                            .noise_radius = st.value("noise_radius", 0.0f),
                            .stealth_turns = loaded_turns
                        });
                    }

                    if (ej.contains("blue_fire_node")) {
                        const auto& bf = ej["blue_fire_node"];
                        reg.emplace<BlueFireNodeComponent>(ent, BlueFireNodeComponent{
                            .coord = {bf.value("x", 0), bf.value("y", 0)},
                            .gas_pressure = bf.value("gas_pressure", 100.0f),
                            .is_lit = bf.value("is_lit", true),
                            .is_leaking = bf.value("is_leaking", false),
                            .blast_yield = bf.value("blast_yield", 65),
                            .blast_radius = bf.value("blast_radius", 3),
                            .sector = static_cast<SectorId>(bf.value("sector", static_cast<uint8_t>(SectorId::PhoenixInnQuarter))),
                            .elevation = static_cast<ElevationLevel>(bf.value("elevation", static_cast<uint8_t>(ElevationLevel::Street)))
                        });
                    }

                    if (ej.contains("moranth_munition")) {
                        const auto& mm_j = ej["moranth_munition"];
                        MoranthMunitionComponent mm;
                        if (mm_j.contains("ammo") && mm_j["ammo"].is_object()) {
                            for (auto& [k, v] : mm_j["ammo"].items()) {
                                mm.ammo[static_cast<MoranthMunitionType>(std::stoi(k))] = v.get<uint32_t>();
                            }
                        }
                        reg.emplace<MoranthMunitionComponent>(ent, std::move(mm));
                    }

                    if (ej.contains("tactical_elevation")) {
                        const auto& tec = ej["tactical_elevation"];
                        reg.emplace<TacticalElevationComponent>(ent, TacticalElevationComponent{
                            .high_ground_dmg_bonus = tec.value("high_ground_dmg_bonus", 0.35f),
                            .low_ground_hit_penalty = tec.value("low_ground_hit_penalty", 0.25f)
                        });
                    }

                    if (ej.contains("ai")) {
                        const auto& ai_j = ej["ai"];
                        AIComponent ai;
                        ai.state = static_cast<AIBehaviorState>(ai_j.value("state", static_cast<uint8_t>(AIBehaviorState::Patrol)));
                        ai.target_interest_pos = {ai_j.value("target_x", 0), ai_j.value("target_y", 0)};
                        ai.sight_range = ai_j.value("sight_range", 6);
                        ai.hearing_range = ai_j.value("hearing_range", 8);
                        ai.attack_range = ai_j.value("attack_range", 2);
                        ai.attack_power = ai_j.value("attack_power", 28);
                        ai.alert_meter = ai_j.value("alert_meter", 0.0f);
                        ai.current_waypoint_idx = ai_j.value("current_waypoint_idx", static_cast<size_t>(0));
                        ai.skill_cooldown = ai_j.value("skill_cooldown", 0);
                        if (ai_j.contains("patrol_waypoints") && ai_j["patrol_waypoints"].is_array()) {
                            for (const auto& wp : ai_j["patrol_waypoints"]) {
                                ai.patrol_waypoints.push_back({wp[0].get<int32_t>(), wp[1].get<int32_t>()});
                            }
                        }
                        reg.emplace<AIComponent>(ent, std::move(ai));
                    }

                    if (ej.contains("jaghut_tyrant")) {
                        const auto& jt = ej["jaghut_tyrant"];
                        reg.emplace<JaghutTyrantComponent>(ent, JaghutTyrantComponent{
                            .is_empowered = jt.value("is_empowered", true),
                            .omtose_blizzard_timer = jt.value("omtose_blizzard_timer", 0.0f),
                            .frost_armor = jt.value("frost_armor", 80),
                            .aura_radius = jt.value("aura_radius", 4),
                            .is_sealed_in_azath = jt.value("is_sealed_in_azath", false),
                            .phase = static_cast<BossPhase>(jt.value("phase", static_cast<uint8_t>(BossPhase::Phase1_FrostBastion))),
                            .bulwark_cooldown = jt.value("bulwark_cooldown", 0),
                            .phase3_rift_opened = jt.value("phase3_rift_opened", false)
                        });
                    }

                    if (ej.contains("finnest_relic")) {
                        const auto& fr = ej["finnest_relic"];
                        reg.emplace<FinnestRelicComponent>(ent, FinnestRelicComponent{
                            .current_coord = {fr.value("x", 10), fr.value("y", 6)},
                            .is_unsealed = fr.value("is_unsealed", false),
                            .chaotic_attraction = fr.value("chaotic_attraction", 100.0f)
                        });
                    }

                    if (ej.contains("dragnipur")) {
                        const auto& d_j = ej["dragnipur"];
                        DragnipurComponent drag;
                        drag.wagon_weight = d_j.value("wagon_weight", 1200.0f);
                        drag.chaos_pursuit_distance = d_j.value("chaos_pursuit_distance", 85.0f);
                        drag.terror_aura_radius = d_j.value("terror_aura_radius", 5.0f);
                        drag.is_drawn = d_j.value("is_drawn", true);
                        if (d_j.contains("trapped_souls") && d_j["trapped_souls"].is_array()) {
                            for (const auto& s : d_j["trapped_souls"]) {
                                drag.trapped_souls.push_back(TrappedSoul{
                                    .name = s.value("name", "Unknown Soul"),
                                    .former_faction = static_cast<Faction>(s.value("former_faction", static_cast<uint8_t>(Faction::NeutralCivilians))),
                                    .combat_power = s.value("combat_power", 100),
                                    .pull_effort = s.value("pull_effort", 1.0f)
                                });
                            }
                        }
                        reg.emplace<DragnipurComponent>(ent, std::move(drag));
                    }

                    if (ej.contains("inventory")) {
                        const auto& inv_j = ej["inventory"];
                        InventoryComponent inv;
                        inv.max_capacity = inv_j.value("max_capacity", static_cast<size_t>(16));
                        if (inv_j.contains("equipped_main_hand")) {
                            inv.equipped_main_hand = deserialize_item(inv_j["equipped_main_hand"]);
                        }
                        if (inv_j.contains("equipped_off_hand")) {
                            inv.equipped_off_hand = deserialize_item(inv_j["equipped_off_hand"]);
                        }
                        if (inv_j.contains("equipped_armor")) {
                            inv.equipped_armor = deserialize_item(inv_j["equipped_armor"]);
                        }
                        if (inv_j.contains("equipped_relic")) {
                            inv.equipped_relic = deserialize_item(inv_j["equipped_relic"]);
                        }
                        if (inv_j.contains("backpack") && inv_j["backpack"].is_array()) {
                            for (const auto& ij : inv_j["backpack"]) {
                                inv.backpack.push_back(deserialize_item(ij));
                            }
                        }
                        reg.emplace<InventoryComponent>(ent, std::move(inv));
                    }

                    if (ej.contains("otataral")) {
                        const auto& ota = ej["otataral"];
                        reg.emplace<OtataralComponent>(ent, OtataralComponent{
                            .radius = ota.value("radius", 3.5f),
                            .deaden_intensity = ota.value("deaden_intensity", 1.0f),
                            .is_active = ota.value("is_active", true)
                        });
                    }

                    if (ej.contains("faction_reputation")) {
                        const auto& rep_j = ej["faction_reputation"];
                        FactionReputationComponent rep;
                        rep.standing.clear();
                        if (rep_j.contains("standing") && rep_j["standing"].is_object()) {
                            for (auto& [k, v] : rep_j["standing"].items()) {
                                rep.standing[static_cast<Faction>(std::stoi(k))] = v.get<int32_t>();
                            }
                        }
                        reg.emplace<FactionReputationComponent>(ent, std::move(rep));
                    }

                    if (ej.contains("status_effects") && ej["status_effects"].is_array()) {
                        StatusEffectComponent st;
                        for (const auto& sj : ej["status_effects"]) {
                            st.effects.push_back(StatusEffectInstance{
                                .type = static_cast<StatusEffectType>(sj.value("type", static_cast<uint8_t>(0))),
                                .remaining_turns = sj.value("remaining_turns", 1),
                                .potency = sj.value("potency", 8)
                            });
                        }
                        reg.emplace<StatusEffectComponent>(ent, std::move(st));
                    }
                }
            }

            if (root.contains("next_entity_id")) {
                if (root["next_entity_id"].is_object()) {
                    reg.set_next_entity_id(root["next_entity_id"].value("index", 1u));
                } else {
                    reg.set_next_entity_id(root["next_entity_id"].get<uint32_t>());
                }
            }
            if (root.contains("entity_generations") && root["entity_generations"].is_array()) {
                reg.restore_generations(root["entity_generations"].get<std::vector<uint32_t>>());
            }
            player = root.value("player_entity", NULL_ENTITY);

            // 4. 恢复多区块/单地图坍塌屋顶
            if (world && root.contains("sector_collapsed_roofs") && root["sector_collapsed_roofs"].is_object()) {
                for (auto& [sid, sec_ptr] : world->sectors()) {
                    if (!sec_ptr) continue;
                    sec_ptr->map().restore_all_rooftops();
                    std::string key = std::to_string(static_cast<uint8_t>(sid));
                    if (root["sector_collapsed_roofs"].contains(key)) {
                        for (const auto& c_pt : root["sector_collapsed_roofs"][key]) {
                            sec_ptr->map().collapse_rooftop({c_pt[0].get<int32_t>(), c_pt[1].get<int32_t>()});
                        }
                    }
                }
            } else {
                map.restore_all_rooftops();
                if (root.contains("map_collapsed_roofs")) {
                    for (const auto& c_pt : root["map_collapsed_roofs"]) {
                        map.collapse_rooftop({c_pt[0].get<int32_t>(), c_pt[1].get<int32_t>()});
                    }
                }
            }

            // 4b. 恢复多区块/单地图被摧毁的可破坏掩体
            if (world && root.contains("sector_destroyed_covers") && root["sector_destroyed_covers"].is_object()) {
                for (auto& [sid, sec_ptr] : world->sectors()) {
                    if (!sec_ptr) continue;
                    sec_ptr->map().restore_all_destroyed_cover();
                    std::string key = std::to_string(static_cast<uint8_t>(sid));
                    if (root["sector_destroyed_covers"].contains(key)) {
                        for (const auto& c_pt : root["sector_destroyed_covers"][key]) {
                            sec_ptr->map().force_destroy_cover({c_pt[0].get<int32_t>(), c_pt[1].get<int32_t>()});
                        }
                    }
                }
            } else {
                map.restore_all_destroyed_cover();
                if (root.contains("map_destroyed_covers")) {
                    for (const auto& c_pt : root["map_destroyed_covers"]) {
                        map.force_destroy_cover({c_pt[0].get<int32_t>(), c_pt[1].get<int32_t>()});
                    }
                }
            }

            // 5. 恢复瓦斯气云
            if (root.contains("gas_clouds")) {
                state.hazards.active_gas_clouds.clear();
                for (const auto& g : root["gas_clouds"]) {
                    state.hazards.active_gas_clouds.push_back(GasCloud{
                        .pos = {g.value("x", 0), g.value("y", 0)},
                        .elev = static_cast<ElevationLevel>(g.value("elevation", static_cast<uint8_t>(ElevationLevel::Street))),
                        .concentration = g.value("concentration", 80.0f),
                        .is_combustible = g.value("is_combustible", true),
                        .sector = static_cast<SectorId>(g.value("sector", static_cast<uint8_t>(SectorId::PhoenixInnQuarter)))
                    });
                }
            }

            state.hazards.active_fires.clear();
            if (root.contains("burning_tiles")) {
                for (const auto& f : root["burning_tiles"]) {
                    state.hazards.active_fires.push_back(BurningTile{
                        .pos = {f.value("x", 0), f.value("y", 0)},
                        .elev = static_cast<ElevationLevel>(f.value("elevation", static_cast<uint8_t>(ElevationLevel::Street))),
                        .turns_remaining = f.value("turns_remaining", 2),
                        .burn_damage = f.value("burn_damage", 18),
                        .sector = static_cast<SectorId>(f.value("sector", static_cast<uint8_t>(SectorId::PhoenixInnQuarter))),
                        .spread_generation = f.value("spread_generation", 0)
                    });
                }
            }

            // 读档前先清空全部焦痕地格，避免回退至起火前存档时残留焦痕与防火效果
            map.clear_all_scorch_marks();
            if (world) {
                for (auto& [sid, sec_ptr] : world->sectors()) {
                    (void)sid;
                    if (sec_ptr) sec_ptr->map().clear_all_scorch_marks();
                }
            }
            if (world && root.contains("sector_scorched_tiles") && root["sector_scorched_tiles"].is_object()) {
                for (auto& [sid, sec_ptr] : world->sectors()) {
                    if (!sec_ptr) continue;
                    std::string key = std::to_string(static_cast<uint8_t>(sid));
                    if (root["sector_scorched_tiles"].contains(key) && root["sector_scorched_tiles"][key].is_array()) {
                        for (const auto& sc : root["sector_scorched_tiles"][key]) {
                            Vec2i sp{sc.value("x", 0), sc.value("y", 0)};
                            auto se = static_cast<ElevationLevel>(sc.value("elevation", static_cast<uint8_t>(ElevationLevel::Street)));
                            if (sec_ptr->map().in_bounds(sp)) {
                                sec_ptr->map().get_cell(sp, se).is_scorched = true;
                            }
                        }
                    }
                }
            } else if (root.contains("scorched_tiles") && root["scorched_tiles"].is_array()) {
                for (const auto& sc : root["scorched_tiles"]) {
                    Vec2i sp{sc.value("x", 0), sc.value("y", 0)};
                    auto se = static_cast<ElevationLevel>(sc.value("elevation", static_cast<uint8_t>(ElevationLevel::Street)));
                    if (map.in_bounds(sp)) {
                        map.get_cell(sp, se).is_scorched = true;
                    }
                }
            }

            // 6. 恢复沃伦裂隙
            state.rifts.local_planar_stress = root.value("local_planar_stress", 0.0f);
            if (root.contains("warren_rifts")) {
                state.rifts.active_rifts.clear();
                for (const auto& r : root["warren_rifts"]) {
                    Vec2i rp{r.value("x", 0), r.value("y", 0)};
                    auto re = static_cast<ElevationLevel>(r.value("elevation", static_cast<uint8_t>(ElevationLevel::Street)));
                    state.rifts.active_rifts.push_back(WarrenRift{
                        .pos = rp,
                        .elev = re,
                        .coord = rp,
                        .elevation = re,
                        .type = static_cast<RiftType>(r.value("type", static_cast<uint8_t>(RiftType::ChaosDistortion))),
                        .instability = r.value("instability", 100.0f),
                        .danger_radius = r.value("danger_radius", 2),
                        .demon_spawned = r.value("demon_spawned", false),
                        .is_open = r.value("is_open", true),
                        .sector = static_cast<SectorId>(r.value("sector", static_cast<uint8_t>(SectorId::PhoenixInnQuarter)))
                    });
                }
            }

            // 7. 恢复工兵地雷
            if (root.contains("deployed_mines")) {
                state.squad.deployed_mines.clear();
                for (const auto& m : root["deployed_mines"]) {
                    Vec2i mp{m.value("x", 0), m.value("y", 0)};
                    auto me = static_cast<ElevationLevel>(m.value("elevation", static_cast<uint8_t>(ElevationLevel::Street)));
                    state.squad.deployed_mines.push_back(SapperMine{
                        .pos = mp,
                        .elev = me,
                        .coord = mp,
                        .elevation = me,
                        .damage = m.value("damage", 125),
                        .trigger_dist = m.value("trigger_dist", 1),
                        .placed_by = static_cast<Faction>(m.value("placed_by", static_cast<uint8_t>(Faction::Bridgeburners))),
                        .is_armed = m.value("is_armed", true),
                        .sector = static_cast<SectorId>(m.value("sector", static_cast<uint8_t>(SectorId::PhoenixInnQuarter)))
                    });
                }
            }

            // 8. 恢复跨区块支线与音频状态
            if (root.contains("side_quests") && root["side_quests"].is_object()) {
                const auto& sq = root["side_quests"];
                state.quests.catacombs_entered = sq.value("catacombs_entered", false);
                state.quests.barrow_entered = sq.value("barrow_entered", false);
                state.quests.barrow_ambush_spawned = sq.value("barrow_ambush_spawned", false);
                state.quests.raest_finnest_weakened = sq.value("raest_finnest_weakened", false);
                state.quests.estate_entered = sq.value("estate_entered", false);
                state.quests.lake_entered = sq.value("lake_entered", false);
                state.quests.estate_cast_spawned = sq.value("estate_cast_spawned", false);
                state.quests.lake_cast_spawned = sq.value("lake_cast_spawned", false);
                if (sq.contains("quests") && sq["quests"].is_array()) {
                    state.quests.quests.clear();
                    for (const auto& qj : sq["quests"]) {
                        auto qid = static_cast<SideQuestId>(qj.value("id", static_cast<uint8_t>(0)));
                        auto qstatus = static_cast<QuestStatus>(qj.value("status", static_cast<uint8_t>(0)));
                        int32_t loaded_baseline = qj.value("baseline_count", 0);
                        if (qid == SideQuestId::MoonSpawnWhisper && qstatus == QuestStatus::Active &&
                            !qj.contains("baseline_count")) {
                            int32_t slain = static_cast<int32_t>(state.storyline.destroyed_claw_demon_corpses);
                            for (auto [e, actor] : reg.view<ActorComponent>()) {
                                (void)e;
                                if (!actor.is_alive &&
                                    (actor.faction == Faction::ImperialClaw || actor.faction == Faction::ChaosVoidDemons)) {
                                    slain++;
                                }
                            }
                            loaded_baseline = slain; // 兼容旧存档：按当前尸体数补齐基线，避免读档瞬间误完成
                        }
                        state.quests.quests.push_back(SideQuestRecord{
                            .id = qid,
                            .title = qj.value("title", ""),
                            .objective = qj.value("objective", ""),
                            .target_sector = static_cast<SectorId>(qj.value("target_sector", static_cast<uint8_t>(0))),
                            .status = qstatus,
                            .progress = qj.value("progress", 0),
                            .required = qj.value("required", 1),
                            .baseline_count = loaded_baseline
                        });
                    }
                }
            }
            if (root.contains("audio") && root["audio"].is_object()) {
                state.audio.current_bgm = static_cast<BgmTrack>(root["audio"].value("current_bgm", static_cast<uint8_t>(BgmTrack::DarujhistanNight)));
                state.audio.muted = root["audio"].value("muted", false);
            }
            if (root.contains("narrative") && root["narrative"].is_object()) {
                const auto& nv = root["narrative"];
                state.narrative.active_pov = static_cast<NarrativePov>(nv.value("active_pov", static_cast<uint8_t>(NarrativePov::Kalam_Bridgeburners)));
                state.narrative.unlocked_ending = static_cast<EndingId>(nv.value("unlocked_ending", static_cast<uint8_t>(EndingId::None)));
                state.narrative.lorn_finnest_planted = nv.value("lorn_finnest_planted", false);
                state.narrative.rake_pact_sealed = nv.value("rake_pact_sealed", false);
                state.narrative.kruppe_dream_council = nv.value("kruppe_dream_council", false);
                state.narrative.vorcan_guild_truce = nv.value("vorcan_guild_truce", false);
                state.narrative.crokus_coin_flipped = nv.value("crokus_coin_flipped", false);
                state.narrative.baruk_council_intel = nv.value("baruk_council_intel", false);
                state.narrative.paran_finnest_alliance = nv.value("paran_finnest_alliance", false);
                state.narrative.epilogue_modal_pending = nv.value("epilogue_modal_pending", false);
                state.narrative.chronicle.clear();
                if (nv.contains("chronicle") && nv["chronicle"].is_array()) {
                    for (const auto& ce : nv["chronicle"]) {
                        state.narrative.chronicle.push_back(ChronicleEntry{
                            .tick = ce.value("tick", static_cast<uint64_t>(0)),
                            .pov = static_cast<NarrativePov>(ce.value("pov", static_cast<uint8_t>(NarrativePov::Kalam_Bridgeburners))),
                            .title = ce.value("title", ""),
                            .text = ce.value("text", "")
                        });
                    }
                }
            }

            if (root.contains("loot") && root["loot"].is_object()) {
                const auto& lj = root["loot"];
                state.loot.next_drop_id = lj.value("next_drop_id", static_cast<uint64_t>(1));
                state.loot.total_drops_generated = lj.value("total_drops_generated", static_cast<uint32_t>(0));
                state.loot.total_items_looted = lj.value("total_items_looted", static_cast<uint32_t>(0));
                state.loot.ground_drops.clear();
                if (lj.contains("ground_drops") && lj["ground_drops"].is_array()) {
                    for (const auto& dj : lj["ground_drops"]) {
                        GroundLoot gd;
                        gd.drop_id = dj.value("drop_id", static_cast<uint64_t>(0));
                        gd.sector = static_cast<SectorId>(dj.value("sector", static_cast<uint8_t>(0)));
                        gd.coord = {dj.value("x", 0), dj.value("y", 0)};
                        gd.elevation = static_cast<ElevationLevel>(dj.value("elevation", static_cast<uint8_t>(1)));
                        if (dj.contains("item")) gd.item = deserialize_item(dj["item"]);
                        gd.source_name = dj.value("source_name", "");
                        state.loot.ground_drops.push_back(std::move(gd));
                    }
                }
            }

            if (root.contains("skirmishes") && root["skirmishes"].is_array()) {
                state.skirmishes.skirmishes.clear();
                for (const auto& skj : root["skirmishes"]) {
                    SkirmishRecord sk;
                    sk.id = static_cast<SkirmishId>(skj.value("id", static_cast<uint8_t>(0)));
                    sk.title = skj.value("title", "");
                    sk.sector = static_cast<SectorId>(skj.value("sector", static_cast<uint8_t>(0)));
                    sk.started = skj.value("started", false);
                    sk.resolved = skj.value("resolved", false);
                    sk.current_wave = skj.value("current_wave", 0);
                    sk.max_waves = skj.value("max_waves", 3);
                    sk.turns_elapsed = skj.value("turns_elapsed", 0);
                    sk.faction_a_kills = skj.value("faction_a_kills", 0);
                    sk.faction_b_kills = skj.value("faction_b_kills", 0);
                    sk.victor_summary = skj.value("victor_summary", "");
                    state.skirmishes.skirmishes.push_back(std::move(sk));
                }
            }

            if (root.contains("squad_tactics") && root["squad_tactics"].is_object()) {
                const auto& sqj = root["squad_tactics"];
                state.squad.active_slot = static_cast<SquadMemberSlot>(sqj.value("active_slot", static_cast<uint8_t>(SquadMemberSlot::Kalam)));
                state.squad.combo_gauge = sqj.value("combo_gauge", 60);
                state.squad.combo_cooldown = sqj.value("combo_cooldown", 0);
                state.squad.covering_fire_cooldown = sqj.value("covering_fire_cooldown", 0);
                state.squad.total_combos_executed = sqj.value("total_combos_executed", static_cast<uint32_t>(0));
                state.squad.follow_leader = sqj.value("follow_leader", true);
                state.squad.formation = static_cast<SquadFormation>(sqj.value("formation", static_cast<uint8_t>(SquadFormation::WedgeAssault)));
            }

            // 读档后自动重新绑定三人小队实体句柄 (卡拉姆 / 快本 / 费德勒)
            state.squad.kalam_entity = player;
            state.squad.quick_ben_entity = NULL_ENTITY;
            state.squad.fiddler_entity = NULL_ENTITY;
            for (auto [ent, act] : reg.view<ActorComponent>()) {
                if (act.faction != Faction::Bridgeburners) continue;
                if (act.actor_id == "quick_ben") {
                    state.squad.quick_ben_entity = ent;
                } else if (act.actor_id == "fiddler") {
                    state.squad.fiddler_entity = ent;
                }
            }

            if (root.contains("tactics") && root["tactics"].is_object()) {
                const auto& tj = root["tactics"];
                state.tactics.total_overwatch_triggers = tj.value("total_overwatch_triggers", static_cast<uint32_t>(0));
                state.tactics.total_flanks_executed = tj.value("total_flanks_executed", static_cast<uint32_t>(0));
                state.tactics.total_high_ground_strikes = tj.value("total_high_ground_strikes", static_cast<uint32_t>(0));
                state.tactics.total_status_ticks = tj.value("total_status_ticks", static_cast<uint32_t>(0));
                state.tactics.total_covers_destroyed = tj.value("total_covers_destroyed", static_cast<uint32_t>(0));
                state.tactics.total_sniper_shots = tj.value("total_sniper_shots", static_cast<uint32_t>(0));
                state.tactics.active_overwatches.clear();
                if (tj.contains("active_overwatches") && tj["active_overwatches"].is_array()) {
                    for (const auto& owj : tj["active_overwatches"]) {
                        auto slot = static_cast<SquadMemberSlot>(owj.value("slot", static_cast<uint8_t>(SquadMemberSlot::Kalam)));
                        Entity watcher = owj.value("watcher", NULL_ENTITY);
                        if (slot == SquadMemberSlot::Kalam && state.squad.kalam_entity != NULL_ENTITY) watcher = state.squad.kalam_entity;
                        else if (slot == SquadMemberSlot::QuickBen && state.squad.quick_ben_entity != NULL_ENTITY) watcher = state.squad.quick_ben_entity;
                        else if (slot == SquadMemberSlot::Fiddler && state.squad.fiddler_entity != NULL_ENTITY) watcher = state.squad.fiddler_entity;
                        state.tactics.active_overwatches.push_back(OverwatchOrder{
                            .watcher = watcher,
                            .slot = slot,
                            .sector = static_cast<SectorId>(owj.value("sector", static_cast<uint8_t>(SectorId::PhoenixInnQuarter))),
                            .range = owj.value("range", 4),
                            .shots_remaining = owj.value("shots_remaining", 1)
                        });
                    }
                }
            }

            if (root.contains("warren_spell_cooldowns") && root["warren_spell_cooldowns"].is_object()) {
                state.warren.spell_cooldowns.clear();
                for (auto it = root["warren_spell_cooldowns"].begin(); it != root["warren_spell_cooldowns"].end(); ++it) {
                    int32_t cd = it.value().get<int32_t>();
                    if (cd > 0) state.warren.spell_cooldowns[it.key()] = cd;
                }
            }
            state.warren.just_cast_spell_id = root.value("warren_just_cast_spell_id", std::string{});
            if (root.contains("claimed_dialogue_rewards") && root["claimed_dialogue_rewards"].is_array()) {
                state.narrative.claimed_dialogue_rewards.clear();
                for (const auto& k : root["claimed_dialogue_rewards"]) {
                    if (k.is_string()) state.narrative.claimed_dialogue_rewards.insert(k.get<std::string>());
                }
            }
            if (root.contains("rng_state") && root["rng_state"].is_object()) {
                const auto& rj = root["rng_state"];
                if (rj.contains("deck") && rj["deck"].is_string()) deserialize_rng(state.deck.rng, rj["deck"].get<std::string>());
                if (rj.contains("warren") && rj["warren"].is_string()) deserialize_rng(state.warren.rng, rj["warren"].get<std::string>());
                if (rj.contains("ai") && rj["ai"].is_string()) deserialize_rng(state.ai_rng, rj["ai"].get<std::string>());
            }

            int32_t player_hp = (player != NULL_ENTITY && reg.has<ActorComponent>(player))
                ? reg.get<ActorComponent>(player).hp : 0;
            out_logs.push_back("=================================================================");
            out_logs.push_back("【全实体世界读档成功】已从存档完整重建达鲁基斯坦战术局势!");
            out_logs.push_back("重建实体数: " + std::to_string(reg.entity_count())
                               + " | 当前主线: " + StorylineSystem::get_act_title(state)
                               + " | 玩家 HP: " + std::to_string(player_hp)
                               + " | Tick " + std::to_string(state.turn.global_tick_count));
            out_logs.push_back("=================================================================");
            return true;
            } catch (...) {
                reg = std::move(backup_reg);
                state = std::move(backup_state);
                player = backup_player;
                map = std::move(backup_map);
                if (world) {
                    for (auto& [sid, sec_map] : backup_sector_maps) {
                        if (world->has_sector(sid)) {
                            world->get_sector(sid).map() = std::move(sec_map);
                        }
                    }
                    world->set_active_sector(backup_sector);
                }
                throw;
            }
        } catch (const std::exception& e) {
            out_logs.push_back(std::string("[读档异常] ") + e.what());
            return false;
        }
    }

private:
    static json collect_collapsed_roofs(const DarujhistanMap& map) {
        json collapsed_arr = json::array();
        for (int32_t y = 0; y < map.height(); ++y) {
            for (int32_t x = 0; x < map.width(); ++x) {
                Vec2i p_tile{x, y};
                if (map.get_cell(p_tile, ElevationLevel::Rooftop).roof_collapsed) {
                    collapsed_arr.push_back({x, y});
                }
            }
        }
        return collapsed_arr;
    }

    static json collect_destroyed_covers(const DarujhistanMap& map) {
        json arr = json::array();
        for (int32_t y = 0; y < map.height(); ++y) {
            for (int32_t x = 0; x < map.width(); ++x) {
                if (map.get_cell({x, y}, ElevationLevel::Street).cover_destroyed) {
                    arr.push_back({x, y});
                }
            }
        }
        return arr;
    }

    static json serialize_item(const Item& item) {
        return json{
            {"id", item.id},
            {"name", item.name},
            {"description", item.description},
            {"category", static_cast<uint8_t>(item.category)},
            {"rarity", static_cast<uint8_t>(item.rarity)},
            {"damage", item.damage},
            {"damage_type", static_cast<uint8_t>(item.damage_type)},
            {"armor_bonus", item.armor_bonus},
            {"has_otataral", item.has_otataral},
            {"otataral_radius", item.otataral_radius},
            {"is_munition", item.is_munition},
            {"munition_type", static_cast<uint8_t>(item.munition_type)},
            {"heal_amount", item.heal_amount},
            {"charges", item.charges},
            {"max_charges", item.max_charges},
            {"affix", static_cast<uint8_t>(item.affix)},
            {"crit_chance_pct", item.crit_chance_pct},
            {"stealth_bonus", item.stealth_bonus},
            {"max_hp_bonus", item.max_hp_bonus},
            {"warren_power_bonus", item.warren_power_bonus}
        };
    }

    static Item deserialize_item(const json& j) {
        if (j.is_string()) {
            return ItemFactory::create_by_id(j.get<std::string>());
        }
        Item item = ItemFactory::create_by_id(j.value("id", "unknown_item"), j.value("charges", 1));
        if (j.contains("name")) item.name = j["name"].get<std::string>();
        if (j.contains("description")) item.description = j["description"].get<std::string>();
        if (j.contains("category")) item.category = static_cast<ItemCategory>(j["category"].get<uint8_t>());
        if (j.contains("rarity")) item.rarity = static_cast<ItemRarity>(j["rarity"].get<uint8_t>());
        if (j.contains("damage")) item.damage = j["damage"].get<int32_t>();
        if (j.contains("damage_type")) item.damage_type = static_cast<DamageType>(j["damage_type"].get<uint8_t>());
        if (j.contains("armor_bonus")) item.armor_bonus = j["armor_bonus"].get<int32_t>();
        if (j.contains("has_otataral")) item.has_otataral = j["has_otataral"].get<bool>();
        if (j.contains("otataral_radius")) item.otataral_radius = j["otataral_radius"].get<float>();
        if (j.contains("is_munition")) item.is_munition = j["is_munition"].get<bool>();
        if (j.contains("munition_type")) item.munition_type = static_cast<MoranthMunitionType>(j["munition_type"].get<uint8_t>());
        if (j.contains("heal_amount")) item.heal_amount = j["heal_amount"].get<int32_t>();
        if (j.contains("charges")) item.charges = j["charges"].get<int32_t>();
        if (j.contains("max_charges")) item.max_charges = j["max_charges"].get<int32_t>();
        if (j.contains("affix")) item.affix = static_cast<ItemAffix>(j["affix"].get<uint8_t>());
        if (j.contains("crit_chance_pct")) item.crit_chance_pct = j["crit_chance_pct"].get<int32_t>();
        if (j.contains("stealth_bonus")) item.stealth_bonus = j["stealth_bonus"].get<int32_t>();
        if (j.contains("max_hp_bonus")) item.max_hp_bonus = j["max_hp_bonus"].get<int32_t>();
        if (j.contains("warren_power_bonus")) item.warren_power_bonus = j["warren_power_bonus"].get<float>();
        return item;
    }
};

} // namespace Malazan
