#pragma once
#include "Core/ECS.hpp"
#include "Core/Types.hpp"
#include "Core/WorldState.hpp"
#include "Core/DataLoader.hpp"
#include "Components/Components.hpp"
#include "Components/InventoryComponent.hpp"
#include "Systems/OtataralSystem.hpp"
#include "Systems/FactionSystem.hpp"
#include "Systems/LootSystem.hpp"
#include "Systems/CombatSystem.hpp"
#include "Systems/VfxSystem.hpp"
#include "World/DarujhistanMap.hpp"
#include "World/HazardSystem.hpp"
#include "Render/ScreenEffects.hpp"

#include <vector>
#include <string>
#include <algorithm>

namespace Malazan {

class SquadTacticsSystem {
public:
    // 1. 工兵战术布雷 (Deploy Directional Mine)
    static bool deploy_mine(
        Entity sapper,
        Vec2i pos,
        ElevationLevel elev,
        Registry& reg,
        WorldState& state,
        std::vector<std::string>& out_logs
    ) {
        bool has_mine = false;
        if (reg.has<InventoryComponent>(sapper)) {
            auto& inv = reg.get<InventoryComponent>(sapper);
            for (size_t i = 0; i < inv.backpack.size(); ++i) {
                if (inv.backpack[i].id == "moranth_directional_mine") {
                    inv.backpack[i].charges--;
                    if (inv.backpack[i].charges <= 0) {
                        inv.remove_item(i);
                    }
                    has_mine = true;
                    break;
                }
            }
        }

        if (!has_mine) {
            out_logs.push_back("[工兵提示] 行囊中缺少【焚桥者莫兰斯定向地雷】，可在工坊 [C] 组装！");
            return false;
        }

        Faction placer_faction = Faction::Bridgeburners;
        std::string placer_name = "工兵";
        if (reg.has<ActorComponent>(sapper)) {
            const auto& sapper_act = reg.get<ActorComponent>(sapper);
            placer_faction = sapper_act.faction;
            placer_name = sapper_act.name;
        }

        SectorId placer_sec = SectorId::PhoenixInnQuarter;
        if (reg.has<PositionComponent>(sapper)) {
            placer_sec = reg.get<PositionComponent>(sapper).sector;
        }
        state.squad.deployed_mines.push_back(SapperMine{
            .pos = pos,
            .elev = elev,
            .coord = pos,
            .elevation = elev,
            .damage = 125,
            .trigger_dist = 1,
            .placed_by = placer_faction,
            .is_armed = true,
            .sector = placer_sec
        });

        out_logs.push_back(">>> 【工兵布设完成】" + placer_name + " 在 (" + std::to_string(pos.x) + ", "
                           + std::to_string(pos.y) + ") 埋设了莫兰斯定向死域雷！");
        return true;
    }

    // 2. 地雷触发行走检测 (Trigger Detection)
    static void check_mine_triggers(
        Registry& reg,
        DarujhistanMap& map,
        WorldState& state,
        std::vector<std::string>& out_logs
    ) {
        auto& deployed_mines = state.squad.deployed_mines;
        for (auto it = deployed_mines.begin(); it != deployed_mines.end(); ) {
            auto& mine = *it;
            if (!mine.is_armed) {
                ++it;
                continue;
            }

            bool triggered = false;
            for (auto [ent, pos, actor] : reg.view<PositionComponent, ActorComponent>()) {
                if (!actor.is_alive) continue;
                if (pos.sector != mine.sector) continue;
                if (pos.elevation != mine.elev) continue;
                if (actor.faction == mine.placed_by) continue;

                if (pos.coord.manhattan_dist(mine.pos) <= mine.trigger_dist) {
                    triggered = true;
                    out_logs.push_back("=================================================================");
                    out_logs.push_back("【轰——! 定向破片雷引爆!】[" + actor.name + "] 踩中工兵死域地雷！");

                    int32_t mine_dmg = CombatSystem::compute_blast_damage(
                        mine.damage, mine.pos, mine.elev, pos.coord, pos.elevation, 1.0f
                    );
                    CombatSystem::apply_damage(NULL_ENTITY, ent, mine_dmg, DamageType::MoranthExplosive, reg, &state, &out_logs, false);
                    out_logs.push_back("    * 几丁质钢片撕裂血肉！承受 " + std::to_string(mine_dmg)
                                       + " 点毁灭伤害！(剩余 HP: " + std::to_string(actor.hp) + ")");

                    ScreenEffects::add_trauma(state.screen_fx, 0.75f);
                    VfxSystem::spawn_blue_fire_explosion(state, pos.sector, mine.pos, mine.elev, 24);
                    VfxSystem::spawn_floating_text(state, pos.sector, mine.pos, mine.elev,
                                                   "-" + std::to_string(mine.damage) + " 定向雷!", 40, 230, 255, 1.5f);
                    HazardSystem::check_and_detonate_gas(mine.pos, mine.elev, reg, map, state, out_logs, mine.sector);

                    if (mine.elev == ElevationLevel::Rooftop) {
                        map.collapse_rooftop(mine.pos);
                    } else if (mine.elev == ElevationLevel::Street) {
                        const Vec2i cdirs[] = {{0,0},{1,0},{-1,0},{0,1},{0,-1}};
                        for (const auto& d : cdirs) {
                            bool lamp_rup = false;
                            Vec2i pt = mine.pos + d;
                            if (map.damage_cover_at(pt, ElevationLevel::Street, 80, &lamp_rup)) {
                                state.tactics.total_covers_destroyed++;
                                out_logs.push_back("    * 定向雷冲击波摧毁了 (" + std::to_string(pt.x) + "," + std::to_string(pt.y) + ") 处街面掩体！");
                                if (lamp_rup) {
                                    state.hazards.active_gas_clouds.push_back(GasCloud{.pos = pt, .elev = ElevationLevel::Street, .concentration = 90.0f, .is_combustible = true, .sector = mine.sector});
                                }
                            }
                        }
                    }
                    out_logs.push_back("=================================================================");
                    break;
                }
            }

            if (triggered) {
                it = deployed_mines.erase(it);
            } else {
                ++it;
            }
        }
    }

    // 3. 焚桥者小队战术协同：快本远程火力掩护 (Quick Ben Covering Fire)
    static bool trigger_covering_fire(
        Entity kalam,
        Entity target,
        Registry& reg,
        WorldState& state,
        std::vector<std::string>& out_logs
    ) {
        if (!reg.has<ActorComponent>(target) || !reg.get<ActorComponent>(target).is_alive) {
            return false;
        }

        auto& target_act = reg.get<ActorComponent>(target);
        int32_t spell_dmg = 45;
        CombatSystem::apply_damage(kalam, target, spell_dmg, DamageType::WarrenFire, reg, &state, &out_logs, true, false);

        ScreenEffects::add_trauma(state.screen_fx, 0.35f);
        out_logs.push_back("=================================================");
        out_logs.push_back("【小队战术联动·快本火力压制!】");
        out_logs.push_back("屋顶阴影中的快本默念咒文，特拉斯（Telas）炽焰飞弹凌空轰击 ["
                           + target_act.name + "]！");
        out_logs.push_back("造成 45 点烈焰灼伤与护甲融毁！(目标 HP: " + std::to_string(target_act.hp) + ")");
        out_logs.push_back("=================================================");
        (void)kalam;
        return true;
    }

    static bool trigger_covering_fire(
        Entity source,
        Entity kalam,
        Vec2i target_coord,
        Registry& reg,
        WorldState& state,
        std::vector<std::string>& out_logs
    ) {
        if (source != NULL_ENTITY) {
            if (!reg.has<ActorComponent>(source) || !reg.get<ActorComponent>(source).is_alive) {
                out_logs.push_back("[小队协同失败] 支援法师已倒下，无法提供火力掩护！");
                return false;
            }
            if (reg.has<WarrenChannelerComponent>(source)) {
                std::vector<std::string> ota_logs;
                if (OtataralSystem::check_and_suppress_spell(source, target_coord, reg, ota_logs)) {
                    for (const auto& l : ota_logs) out_logs.push_back(l);
                    return false;
                }
                reg.get<WarrenChannelerComponent>(source).current_stress += 10.0f;
            }
        }

        Entity target_ent = NULL_ENTITY;
        for (auto [e, pos, actor] : reg.view<PositionComponent, ActorComponent>()) {
            if (actor.is_alive && pos.coord == target_coord) {
                target_ent = e;
                break;
            }
        }
        if (target_ent != NULL_ENTITY) {
            return trigger_covering_fire(kalam, target_ent, reg, state, out_logs);
        }

        ScreenEffects::add_trauma(state.screen_fx, 0.25f);
        out_logs.push_back("=================================================");
        out_logs.push_back("【小队战术联动·快本火力压制!】");
        out_logs.push_back("快本向目标区域 (" + std::to_string(target_coord.x) + ", "
                           + std::to_string(target_coord.y) + ") 轰出一道特拉斯炽焰弹！");
        out_logs.push_back("=================================================");
        return true;
    }

    // 4. 焚桥者小队紧急救援：米纳斯（Meanas）幻象脱离
    static bool trigger_meanas_veil(
        Entity kalam,
        Registry& reg,
        WorldState& state,
        std::vector<std::string>& out_logs
    ) {
        if (!reg.has<ActorComponent>(kalam)) return false;
        if (state.squad.covering_fire_cooldown > 0) {
            out_logs.push_back("[战术冷却] 米纳斯幻象脱离尚需冷却 " +
                               std::to_string(state.squad.covering_fire_cooldown) + " 回合，无法连续触发。");
            return false;
        }
        auto& kalam_act = reg.get<ActorComponent>(kalam);
        state.squad.covering_fire_cooldown = 4;

        kalam_act.hp = std::min(kalam_act.max_hp, kalam_act.hp + 40);
        if (reg.has<StealthComponent>(kalam)) {
            auto& stealth = reg.get<StealthComponent>(kalam);
            stealth.in_stealth = true;
            stealth.stealth_power = std::max(stealth.stealth_power, 85.0f);
            stealth.stealth_turns = 4;
        } else {
            reg.emplace<StealthComponent>(kalam, StealthComponent{
                .in_stealth = true,
                .stealth_power = 85.0f,
                .stealth_turns = 4
            });
        }
        ScreenEffects::trigger_distortion_wave(state.screen_fx, 0.6f);

        out_logs.push_back("=================================================");
        out_logs.push_back("【小队战术联动·米纳斯幻象帷幕!】");
        out_logs.push_back("快本撕开幻术沃伦，在卡拉姆周身投下重重镜面虚影！");
        out_logs.push_back("迷惑敌方视线，卡拉姆生命恢复 40 点并进入战术隐蔽状态！");
        out_logs.push_back("=================================================");
        return true;
    }

    static bool trigger_meanas_veil(
        Entity source,
        Entity kalam,
        Registry& reg,
        WorldState& state,
        std::vector<std::string>& out_logs
    ) {
        if (source != NULL_ENTITY) {
            if (!reg.has<ActorComponent>(source) || !reg.get<ActorComponent>(source).is_alive) {
                out_logs.push_back("[小队协同失败] 支援法师已倒下，无法展开幻象帷幕！");
                return false;
            }
            if (reg.has<WarrenChannelerComponent>(source)) {
                reg.get<WarrenChannelerComponent>(source).current_stress += 8.0f;
            }
        }
        return trigger_meanas_veil(kalam, reg, state, out_logs);
    }

    // 5. 城市多阵营混战生态演化 (Cross-Faction Skirmishes)
    static void update_cross_faction_skirmishes(
        Registry& reg,
        DarujhistanMap& map,
        std::vector<std::string>& out_logs
    ) {
        (void)map;
        for (auto [e1, p1, a1] : reg.view<PositionComponent, ActorComponent>()) {
            if (!a1.is_alive) continue;
            for (auto [e2, p2, a2] : reg.view<PositionComponent, ActorComponent>()) {
                if (e1 >= e2) continue;
                if (!a2.is_alive) continue;
                if (p1.sector != p2.sector || p1.elevation != p2.elevation) continue;
                if (a1.faction == a2.faction) continue;
                // 玩家阵营由玩家主动交战，不自动触发街市路人混战
                if (a1.faction == Faction::Bridgeburners || a2.faction == Faction::Bridgeburners) continue;

                bool is_hostile = FactionSystem::are_factions_hostile(a1.faction, a2.faction);

                if (is_hostile && p1.coord.manhattan_dist(p2.coord) <= 1) {
                    int32_t dmg1 = 28;
                    int32_t dmg2 = 32;
                    CombatSystem::apply_damage(e1, e2, dmg1, DamageType::PhysicalSlash, reg, nullptr, &out_logs, false);
                    CombatSystem::apply_damage(e2, e1, dmg2, DamageType::PhysicalSlash, reg, nullptr, &out_logs, false);

                    out_logs.push_back(">>> 【街市阵营混战!】[" + a1.name + "] 与 ["
                                       + a2.name + "] 拔刃血战相撞！");
                    if (!a1.is_alive) out_logs.push_back("    * [" + a1.name + "] 喋血阵亡！");
                    if (!a2.is_alive) out_logs.push_back("    * [" + a2.name + "] 喋血阵亡！");
                }
            }
        }
    }

    [[nodiscard]] static const std::vector<SapperMine>& get_deployed_mines(const WorldState& state) {
        return state.squad.deployed_mines;
    }

    static void clear(WorldState& state) {
        state.squad.deployed_mines.clear();
    }

    // ========================================================================
    // Phase 11: 焚桥者三人小队切换与合击战术系统 (卡拉姆 / 快本 / 费德勒)
    // ========================================================================
    static std::string slot_to_name(SquadMemberSlot slot) {
        switch (slot) {
            case SquadMemberSlot::Kalam:    return "卡拉姆·梅哈尔 (潜行刺客)";
            case SquadMemberSlot::QuickBen: return "快本 (七沃伦高阶法师)";
            case SquadMemberSlot::Fiddler:  return "费德勒 (焚桥者工兵)";
            default:                        return "未知成员";
        }
    }

    static Entity get_member(const WorldState& state, SquadMemberSlot slot) {
        switch (slot) {
            case SquadMemberSlot::Kalam:    return state.squad.kalam_entity;
            case SquadMemberSlot::QuickBen: return state.squad.quick_ben_entity;
            case SquadMemberSlot::Fiddler:  return state.squad.fiddler_entity;
            default:                        return state.squad.kalam_entity;
        }
    }

    static Entity get_active_member(const WorldState& state, Registry& reg) {
        Entity cur = get_member(state, state.squad.active_slot);
        if (cur != NULL_ENTITY && reg.has<ActorComponent>(cur) && reg.get<ActorComponent>(cur).is_alive) {
            return cur;
        }
        for (SquadMemberSlot s : {SquadMemberSlot::Kalam, SquadMemberSlot::QuickBen, SquadMemberSlot::Fiddler}) {
            Entity cand = get_member(state, s);
            if (cand != NULL_ENTITY && reg.has<ActorComponent>(cand) && reg.get<ActorComponent>(cand).is_alive) {
                return cand;
            }
        }
        return state.squad.kalam_entity;
    }

    // 初始化并确保焚桥者三人小队（卡拉姆 / 快本 / 费德勒）全部在场
    static Entity ensure_bridgeburners_squad(
        Registry& reg,
        WorldState& state,
        Entity kalam,
        Entity quick_ben,
        std::vector<std::string>* out_logs = nullptr
    ) {
        if (kalam != NULL_ENTITY) state.squad.kalam_entity = kalam;
        if (quick_ben != NULL_ENTITY) state.squad.quick_ben_entity = quick_ben;

        // 若 Registry 中已存在费德勒则直接绑定
        if (state.squad.fiddler_entity == NULL_ENTITY || !reg.has<ActorComponent>(state.squad.fiddler_entity)) {
            state.squad.fiddler_entity = NULL_ENTITY;
            for (auto [ent, act] : reg.view<ActorComponent>()) {
                if (act.faction == Faction::Bridgeburners && act.actor_id == "fiddler") {
                    state.squad.fiddler_entity = ent;
                    break;
                }
            }
        }

        // 若尚未生成费德勒，在卡拉姆身旁部署工兵费德勒及莫兰斯爆破整备
        if (state.squad.fiddler_entity == NULL_ENTITY) {
            Vec2i spawn_coord{6, 6};
            ElevationLevel spawn_elev = ElevationLevel::Street;
            SectorId spawn_sec = SectorId::PhoenixInnQuarter;
            if (state.squad.kalam_entity != NULL_ENTITY && reg.has<PositionComponent>(state.squad.kalam_entity)) {
                const auto& kp = reg.get<PositionComponent>(state.squad.kalam_entity);
                spawn_coord = {std::min(18, kp.coord.x + 1), kp.coord.y};
                spawn_elev = kp.elevation;
                spawn_sec = kp.sector;
            }

            Entity fid = DataLoader::spawn_actor_from_json(
                reg, "assets/data/actors.json", "fiddler", spawn_coord, spawn_elev
            );
            if (fid == NULL_ENTITY) {
                fid = reg.create_entity();
                reg.emplace<PositionComponent>(fid, PositionComponent{
                    .coord = spawn_coord, .elevation = spawn_elev, .can_climb_roofs = true, .sector = spawn_sec
                });
                reg.emplace<ActorComponent>(fid, ActorComponent{
                    .name = "焚桥者工兵·费德勒 (Fiddler)", .faction = Faction::Bridgeburners,
                    .hp = 135, .max_hp = 135, .is_alive = true, .actor_id = "fiddler"
                });
                reg.emplace<TurnEnergyComponent>(fid, TurnEnergyComponent{1000, 1150});
                reg.emplace<ReactionComponent>(fid, ReactionComponent{.reactions = 58});
                reg.emplace<MoraleComponent>(fid, MoraleComponent{.morale = 100, .bravery = 82});
            } else {
                reg.get<PositionComponent>(fid).sector = spawn_sec;
                reg.get<TurnEnergyComponent>(fid).energy = 1000;
            }

            InventoryComponent finv;
            finv.equip(ItemFactory::create_bridgeburner_blade());
            finv.equip(ItemFactory::create_moranth_carapace_vest());
            finv.add_item(ItemFactory::create_moranth_burner());
            finv.add_item(ItemFactory::create_moranth_directional_mine(2));
            finv.add_item(ItemFactory::create_moranth_cusser());
            reg.emplace<InventoryComponent>(fid, std::move(finv));

            state.squad.fiddler_entity = fid;
            if (out_logs) {
                out_logs->push_back("【焚桥者集结】工兵费德勒背负莫兰斯军械箱加入实时小队！(卡拉姆 / 快本 / 费德勒 三人协同就绪)");
            }
        }

        return state.squad.fiddler_entity;
    }

    // 切换当前主控小队成员
    static bool switch_active_member(
        SquadMemberSlot target_slot,
        Registry& reg,
        WorldState& state,
        std::vector<std::string>& out_logs
    ) {
        Entity target = get_member(state, target_slot);
        if (target == NULL_ENTITY || !reg.has<ActorComponent>(target) || !reg.get<ActorComponent>(target).is_alive) {
            out_logs.push_back("[小队切换失败] " + slot_to_name(target_slot) + " 当前不在场或已重伤倒下。");
            return false;
        }
        state.squad.active_slot = target_slot;
        state.audio.emit_sfx(SfxEvent::UiClick);
        out_logs.push_back("【小队主控切换】当前操控 -> " + slot_to_name(target_slot) +
                           " | 协同能量: " + std::to_string(state.squad.combo_gauge) + "/100");
        return true;
    }

    static SquadMemberSlot cycle_active_member(
        Registry& reg,
        WorldState& state,
        std::vector<std::string>& out_logs
    ) {
        for (int step = 1; step <= 3; ++step) {
            auto next = static_cast<SquadMemberSlot>((static_cast<int>(state.squad.active_slot) + step) % 3);
            if (switch_active_member(next, reg, state, out_logs)) {
                return next;
            }
        }
        return state.squad.active_slot;
    }

    static std::string formation_to_name(SquadFormation f) {
        switch (f) {
            case SquadFormation::WedgeAssault:     return "楔形突击阵(+15%攻)";
            case SquadFormation::PhalanxShield:    return "盾墙防御阵(-20%伤)";
            case SquadFormation::RooftopOverwatch: return "高空狙击阵(+2警戒/+15%高地)";
        }
        return "楔形突击阵";
    }

    static SquadFormation cycle_formation(
        Registry& reg,
        const DarujhistanMap& map,
        WorldState& state,
        std::vector<std::string>& out_logs
    ) {
        state.squad.formation = static_cast<SquadFormation>((static_cast<uint8_t>(state.squad.formation) + 1) % 3);
        sync_squad_formation(reg, map, state, true);
        state.audio.emit_sfx(SfxEvent::UiClick);
        out_logs.push_back("【战术阵型切换】焚桥者变阵 -> " + formation_to_name(state.squad.formation));
        return state.squad.formation;
    }

    // 编队同步：主控移动/跨区或主动变阵时，其余两名存活队员自动部署至对应阵型战术阵位
    static void sync_squad_formation(
        Registry& reg,
        const DarujhistanMap& map,
        WorldState& state,
        bool force_reposition = false
    ) {
        if (!state.squad.follow_leader) return;
        Entity leader = get_active_member(state, reg);
        if (leader == NULL_ENTITY || !reg.has<PositionComponent>(leader)) return;
        const auto& lpos = reg.get<PositionComponent>(leader);

        Vec2i offsets[2] = {{-1, 0}, {1, 0}};
        if (state.squad.formation == SquadFormation::PhalanxShield) {
            offsets[0] = {0, 1};
            offsets[1] = {0, -1};
        } else if (state.squad.formation == SquadFormation::RooftopOverwatch) {
            offsets[0] = {-2, 0};
            offsets[1] = {2, 0};
        }
        int offset_idx = 0;

        for (SquadMemberSlot s : {SquadMemberSlot::Kalam, SquadMemberSlot::QuickBen, SquadMemberSlot::Fiddler}) {
            Entity m = get_member(state, s);
            if (m == NULL_ENTITY || m == leader) continue;
            if (!reg.has<ActorComponent>(m) || !reg.get<ActorComponent>(m).is_alive) continue;
            if (!reg.has<PositionComponent>(m)) continue;

            auto& mpos = reg.get<PositionComponent>(m);
            bool need_warp = force_reposition ||
                             (mpos.sector != lpos.sector) ||
                             (mpos.elevation != lpos.elevation) ||
                             (mpos.coord.manhattan_dist(lpos.coord) > 3);
            if (need_warp) {
                Vec2i off = offsets[offset_idx % 2];
                Vec2i dest{
                    std::clamp(lpos.coord.x + off.x, 1, map.width() - 2),
                    std::clamp(lpos.coord.y + off.y, 1, map.height() - 2)
                };
                if (map.in_bounds(dest) && map.get_cell(dest, lpos.elevation).blocks_movement) {
                    Vec2i fallback{std::clamp(lpos.coord.x + (off.x > 0 ? 1 : (off.x < 0 ? -1 : 0)), 1, map.width() - 2),
                                   std::clamp(lpos.coord.y + (off.y > 0 ? 1 : (off.y < 0 ? -1 : 0)), 1, map.height() - 2)};
                    if (!map.get_cell(fallback, lpos.elevation).blocks_movement) dest = fallback;
                    else dest = lpos.coord;
                }
                mpos.sector = lpos.sector;
                mpos.elevation = lpos.elevation;
                mpos.coord = dest;
            }
            offset_idx++;
        }
    }

    static void gain_combo_gauge(WorldState& state, int32_t amount) {
        state.squad.combo_gauge = std::clamp(state.squad.combo_gauge + amount, 0, 100);
    }

    static void tick_squad_cooldowns(WorldState& state) {
        if (state.squad.combo_cooldown > 0) {
            state.squad.combo_cooldown--;
        }
        if (state.squad.covering_fire_cooldown > 0) {
            state.squad.covering_fire_cooldown--;
        }
        gain_combo_gauge(state, 10);
    }

    // 执行焚桥者实时合击战术（三人协同技）
    static bool execute_squad_combo(
        SquadComboId combo,
        Entity target,
        Registry& reg,
        DarujhistanMap& map,
        WorldState& state,
        std::vector<std::string>& out_logs
    ) {
        if (state.squad.combo_cooldown > 0) {
            out_logs.push_back("[合击冷却中] 小队协同技还需 " + std::to_string(state.squad.combo_cooldown) + " 回合就绪。");
            return false;
        }
        if (target == NULL_ENTITY || !reg.has<ActorComponent>(target) || !reg.has<PositionComponent>(target) ||
            !reg.get<ActorComponent>(target).is_alive) {
            out_logs.push_back("[合击失败] 未锁定有效存活敌方目标。");
            return false;
        }

        auto is_ready = [&](Entity e) -> bool {
            return e != NULL_ENTITY && reg.has<ActorComponent>(e) && reg.get<ActorComponent>(e).is_alive &&
                   reg.has<PositionComponent>(e);
        };

        Entity kalam = state.squad.kalam_entity;
        Entity qben = state.squad.quick_ben_entity;
        Entity fiddler = state.squad.fiddler_entity;
        const auto& tpos = reg.get<PositionComponent>(target);
        auto& tact = reg.get<ActorComponent>(target);

        Entity leader = get_active_member(state, reg);
        if (leader == NULL_ENTITY) leader = kalam;
        if (leader != NULL_ENTITY && reg.has<PositionComponent>(leader)) {
            const auto& lpos = reg.get<PositionComponent>(leader);
            int32_t dist = lpos.coord.manhattan_dist(tpos.coord);
            if (lpos.sector != tpos.sector || dist > 6) {
                out_logs.push_back("[射程不足] 焚桥者小队合击最大接战距离为 6 格（当前目标距离 " +
                                   std::to_string(dist) + " 格）！");
                return false;
            }
        }

        if (combo == SquadComboId::ShadowVeilAssassination) {
            constexpr int32_t cost = 40;
            if (!is_ready(kalam) || !is_ready(qben)) {
                out_logs.push_back("[合击失败] 【暗影帷幕·双绝背刺】需要卡拉姆与快本同时存活在场。");
                return false;
            }
            if (state.squad.combo_gauge < cost) {
                out_logs.push_back("[协同能量不足] 需要 40 点协同能量 (当前 " + std::to_string(state.squad.combo_gauge) + ")。");
                return false;
            }

            state.squad.combo_gauge -= cost;
            state.squad.combo_cooldown = 2;
            state.squad.total_combos_executed++;

            auto& kact = reg.get<ActorComponent>(kalam);
            kact.hp = std::min(kact.max_hp, kact.hp + 20);
            int32_t bonus_atk = reg.has<InventoryComponent>(kalam)
                ? reg.get<InventoryComponent>(kalam).get_total_weapon_damage() : 30;
            int32_t dmg = 68 + bonus_atk;

            reg.get<PositionComponent>(kalam).coord = tpos.coord;
            reg.get<PositionComponent>(kalam).sector = tpos.sector;
            CombatSystem::apply_damage(kalam, target, dmg, DamageType::PhysicalSlash, reg, &state, &out_logs, false, true);

            ScreenEffects::trigger_distortion_wave(state.screen_fx, 0.5f);
            VfxSystem::spawn_combo_burst(state, tpos.sector, tpos.coord, tpos.elevation, SquadComboId::ShadowVeilAssassination);
            VfxSystem::spawn_floating_text(state, tpos.sector, tpos.coord, tpos.elevation,
                                           "-" + std::to_string(dmg) + " 双绝背刺!", 225, 110, 255, 1.6f);
            state.audio.emit_sfx(SfxEvent::SwordSlash);
            out_logs.push_back("========================================================================");
            out_logs.push_back("【焚桥者合击·暗影帷幕双绝背刺】(卡拉姆 × 快本)");
            out_logs.push_back("快本展开米纳斯幻影掩护并治愈卡拉姆 +20 HP，卡拉姆瞬步切入死角重创 [" +
                               tact.name + "]，造成 " + std::to_string(dmg) + " 点奥塔拉尔背刺伤害！");
            out_logs.push_back("========================================================================");
            return true;
        }

        if (combo == SquadComboId::WarrenGasDetonation) {
            constexpr int32_t cost = 50;
            if (!is_ready(qben) || !is_ready(fiddler)) {
                out_logs.push_back("[合击失败] 【特拉斯引燃·莫兰斯连环爆】需要快本与费德勒同时存活在场。");
                return false;
            }
            if (state.squad.combo_gauge < cost) {
                out_logs.push_back("[协同能量不足] 需要 50 点协同能量 (当前 " + std::to_string(state.squad.combo_gauge) + ")。");
                return false;
            }

            state.squad.combo_gauge -= cost;
            state.squad.combo_cooldown = 3;
            state.squad.total_combos_executed++;

            int32_t hit_count = 0;
            std::vector<Entity> targets_in_blast;
            for (auto [ent, pos, act] : reg.view<PositionComponent, ActorComponent>()) {
                if (!act.is_alive || pos.sector != tpos.sector) continue;
                if (act.faction == Faction::Bridgeburners || act.faction == Faction::PhoenixInnCircle) continue;
                if (pos.coord.manhattan_dist(tpos.coord) <= 2) {
                    targets_in_blast.push_back(ent);
                }
            }

            for (Entity te : targets_in_blast) {
                CombatSystem::apply_damage(fiddler, te, 82, DamageType::MoranthExplosive, reg, &state, &out_logs, false, false);
                hit_count++;
            }

            HazardSystem::check_and_detonate_gas(tpos.coord, tpos.elevation, reg, map, state, out_logs, tpos.sector);
            if (tpos.elevation == ElevationLevel::Rooftop) {
                map.collapse_rooftop(tpos.coord);
            }
            ScreenEffects::add_trauma(state.screen_fx, 0.7f);
            VfxSystem::spawn_combo_burst(state, tpos.sector, tpos.coord, tpos.elevation, SquadComboId::WarrenGasDetonation);
            VfxSystem::spawn_blue_fire_explosion(state, tpos.sector, tpos.coord, tpos.elevation, 20);
            VfxSystem::spawn_floating_text(state, tpos.sector, tpos.coord, tpos.elevation,
                                           "-82 蓝火连环爆!", 40, 235, 255, 1.6f);
            state.audio.emit_sfx(SfxEvent::Explosion);
            out_logs.push_back("========================================================================");
            out_logs.push_back("【焚桥者合击·特拉斯引燃莫兰斯连环爆】(快本 × 费德勒)");
            out_logs.push_back("费德勒精准抛射莫兰斯燃烧弹，快本同步注入特拉斯烈焰沃伦！波及 " +
                               std::to_string(hit_count) + " 名敌军，各造成 82 点范围爆燃伤害！");
            out_logs.push_back("========================================================================");
            return true;
        }

        // BridgeburnersConvergence: 三人全员合击终结技
        constexpr int32_t cost = 80;
        if (!is_ready(kalam) || !is_ready(qben) || !is_ready(fiddler)) {
            out_logs.push_back("[合击失败] 【焚桥者三人绝杀·汇聚终章】需要卡拉姆、快本、费德勒全员存活！");
            return false;
        }
        if (state.squad.combo_gauge < cost) {
            out_logs.push_back("[协同能量不足] 需要 80 点协同能量 (当前 " + std::to_string(state.squad.combo_gauge) + ")。");
            return false;
        }

        state.squad.combo_gauge -= cost;
        state.squad.combo_cooldown = 4;
        state.squad.total_combos_executed++;

        int32_t bonus_atk = reg.has<InventoryComponent>(kalam)
            ? reg.get<InventoryComponent>(kalam).get_total_weapon_damage() / 2 : 20;
        int32_t total_burst = 55 + 60 + 65 + bonus_atk; // 费德勒爆破 + 快本双沃伦 + 卡拉姆绝杀
        CombatSystem::apply_damage(kalam, target, total_burst, DamageType::MoranthExplosive, reg, &state, &out_logs, false, true);

        // 溅射周边 2 格其他敌军
        for (auto [ent, pos, act] : reg.view<PositionComponent, ActorComponent>()) {
            if (ent == target || !act.is_alive || pos.sector != tpos.sector) continue;
            if (act.faction == Faction::Bridgeburners || act.faction == Faction::PhoenixInnCircle) continue;
            if (pos.coord.manhattan_dist(tpos.coord) <= 2) {
                CombatSystem::apply_damage(qben, ent, 40, DamageType::WarrenFire, reg, &state, &out_logs, false, false);
            }
        }

        ScreenEffects::add_trauma(state.screen_fx, 0.9f);
        VfxSystem::spawn_combo_burst(state, tpos.sector, tpos.coord, tpos.elevation, SquadComboId::BridgeburnersConvergence);
        VfxSystem::spawn_floating_text(state, tpos.sector, tpos.coord, tpos.elevation,
                                       "-" + std::to_string(total_burst) + " 焚桥者三人绝杀!", 255, 215, 60, 1.8f);
        state.audio.emit_sfx(SfxEvent::Explosion);
        state.audio.emit_sfx(SfxEvent::SwordSlash);
        out_logs.push_back("========================================================================");
        out_logs.push_back("【焚桥者三人绝杀·汇聚终章】「先入战阵，最后撤离！」(卡拉姆 × 快本 × 费德勒)");
        out_logs.push_back("费德勒定向爆破掀翻掩体，快本双沃伦烈焰封锁退路，卡拉姆奥塔拉尔刃直贯要害！");
        out_logs.push_back("对 [" + tact.name + "] 造成 " + std::to_string(total_burst) + " 点毁灭合击伤害并溅射周边敌军！");
        out_logs.push_back("========================================================================");
        return true;
    }

    static std::string get_squad_hud_summary(const WorldState& state) {
        return "主控: " + slot_to_name(state.squad.active_slot) +
               " | 协同: " + std::to_string(state.squad.combo_gauge) + "/100" +
               (state.squad.combo_cooldown > 0
                    ? (" (CD " + std::to_string(state.squad.combo_cooldown) + ")")
                    : " (就绪)");
    }
};

} // namespace Malazan
