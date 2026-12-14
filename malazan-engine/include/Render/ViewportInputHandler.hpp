#pragma once
#include <SDL3/SDL.h>
#include "Core/ECS.hpp"
#include "Core/Types.hpp"
#include "Core/WorldState.hpp"
#include "Core/SaveLoadSystem.hpp"
#include "Components/Components.hpp"
#include "Components/InventoryComponent.hpp"
#include "World/DarujhistanMap.hpp"
#include "World/HazardSystem.hpp"
#include "Systems/TurnSystem.hpp"
#include "Systems/WarrenSystem.hpp"
#include "Systems/RooftopTacticsSystem.hpp"
#include "Systems/BlueFireGasSystem.hpp"
#include "Systems/DeckOfDragonsSystem.hpp"
#include "Systems/AISystem.hpp"
#include "Systems/FactionSystem.hpp"
#include "Systems/InteractionSystem.hpp"
#include "Systems/WarrenRiftSystem.hpp"
#include "Systems/MoranthCraftingSystem.hpp"
#include "Systems/SquadTacticsSystem.hpp"
#include "Story/StorylineSystem.hpp"
#include "Story/SideQuestSystem.hpp"
#include "Story/DialogueSystem.hpp"
#include "Render/ViewportState.hpp"

#include <algorithm>
#include <string>
#include <vector>

namespace Malazan {

class ViewportInputHandler {
public:
    static void handle_key(
        SDL_Keycode key,
        ViewportState& vp,
        Registry& reg,
        DarujhistanMap& map,
        WorldState& state,
        Entity& kalam,
        Entity& quick_ben,
        Entity& claw
    ) {
        bool action_took_turn = false;

        // 1. 对话模态按键拦截
        if (vp.active_dialogue_npc != NULL_ENTITY) {
            if (key == SDLK_ESCAPE || key == SDLK_E) {
                vp.active_dialogue_npc = NULL_ENTITY;
                vp.add_log("[对话] 结束了与 NPC 的交谈。");
                return;
            } else if (key == SDLK_1 || key == SDLK_KP_1 ||
                       key == SDLK_2 || key == SDLK_KP_2 ||
                       key == SDLK_3 || key == SDLK_KP_3) {
                int choice = (key == SDLK_1 || key == SDLK_KP_1) ? 0
                           : (key == SDLK_2 || key == SDLK_KP_2) ? 1 : 2;
                std::vector<std::string> choice_logs;
                DialogueSystem::apply_dialogue_choice(vp.active_dialogue_npc, kalam, choice, reg, state, choice_logs);
                for (const auto& l : choice_logs) vp.add_log(l);
                vp.active_dialogue_npc = NULL_ENTITY;
                action_took_turn = true;
            }
            if (action_took_turn) {
                std::vector<std::string> ai_logs;
                AISystem::update_ai_turns(reg, map, state, kalam, ai_logs);
                for (const auto& l : ai_logs) vp.add_log(l);
            }
            return;
        }

        // 2. 莫兰斯炼金锻造模态按键拦截
        if (vp.show_crafting_modal) {
            if (key == SDLK_ESCAPE || key == SDLK_C) {
                vp.show_crafting_modal = false;
                vp.add_log("[炼金工坊] 关闭了锻造台。");
                return;
            }
            std::vector<std::string> c_logs;
            if (key == SDLK_1 || key == SDLK_KP_1) {
                MoranthCraftingSystem::craft(kalam, MoranthRecipeType::Sharper, reg, c_logs);
            } else if (key == SDLK_2 || key == SDLK_KP_2) {
                MoranthCraftingSystem::craft(kalam, MoranthRecipeType::Burner, reg, c_logs);
            } else if (key == SDLK_3 || key == SDLK_KP_3) {
                MoranthCraftingSystem::craft(kalam, MoranthRecipeType::Cusser, reg, c_logs);
            } else if (key == SDLK_4 || key == SDLK_KP_4) {
                MoranthCraftingSystem::craft(kalam, MoranthRecipeType::DirectionalMine, reg, c_logs);
            }
            for (const auto& l : c_logs) vp.add_log(l);
            return;
        }

        switch (key) {
            case SDLK_ESCAPE: {
                if (vp.show_inventory) {
                    vp.show_inventory = false;
                } else if (vp.show_crafting_modal) {
                    vp.show_crafting_modal = false;
                } else if (vp.show_dragnipur_wagon) {
                    vp.show_dragnipur_wagon = false;
                } else {
                    SDL_Event quit_ev;
                    quit_ev.type = SDL_EVENT_QUIT;
                    SDL_PushEvent(&quit_ev);
                }
                break;
            }

            case SDLK_E: {
                Entity nearby = InteractionSystem::find_nearby_interactable(kalam, reg, 2);
                if (nearby != NULL_ENTITY) {
                    vp.active_dialogue_npc = nearby;
                    vp.current_dialogue = DialogueSystem::get_dialogue_for(nearby, kalam, reg);
                    vp.add_log(">>> 与 [" + vp.current_dialogue.speaker_name + "] 开启对话互动...");
                } else {
                    vp.add_log("周边 2 格内没有可交互的同盟或市民 NPC。");
                }
                break;
            }

            case SDLK_8: case SDLK_X: {
                vp.show_dragnipur_wagon = !vp.show_dragnipur_wagon;
                vp.add_log(vp.show_dragnipur_wagon
                    ? "[太古神剑] 凝视德拉格尼普尔 (Dragnipur) 内部的纯暗大车与亡魂锁链"
                    : "[太古神剑] 收敛心神，目光返回达鲁基斯坦街市");
                break;
            }

            case SDLK_TAB:
                if (vp.view_elevation == ElevationLevel::Street) {
                    vp.view_elevation = ElevationLevel::Rooftop;
                    vp.add_log("[视口] 切换至【屋顶层 (Rooftop)】- 飞贼与刺客高空通道");
                } else if (vp.view_elevation == ElevationLevel::Rooftop) {
                    vp.view_elevation = ElevationLevel::Underground;
                    vp.add_log("[视口] 切换至【地下层 (Underground)】- 远古墓穴与高压瓦斯管网");
                } else {
                    vp.view_elevation = ElevationLevel::Street;
                    vp.add_log("[视口] 切换至【街面层 (Street)】- 鹅卵石路与巡逻");
                }
                vp.update_fov(reg, map, kalam);
                break;

            case SDLK_F5: {
                std::vector<std::string> s_logs;
                SaveLoadSystem::save_game("assets/saves/quick_save.json", reg, map, state, kalam, s_logs, vp.world);
                for (const auto& l : s_logs) vp.add_log(l);
                break;
            }

            case SDLK_F9: {
                std::vector<std::string> l_logs;
                if (SaveLoadSystem::load_game("assets/saves/quick_save.json", reg, map, state, kalam, l_logs, vp.world)) {
                    SaveLoadSystem::resolve_key_entities(reg, quick_ben, claw);
                    if (kalam != NULL_ENTITY && reg.has<PositionComponent>(kalam)) {
                        vp.view_elevation = reg.get<PositionComponent>(kalam).elevation;
                    }
                    DarujhistanMap& active_m = vp.world ? vp.world->active_map() : map;
                    vp.update_fov(reg, active_m, kalam);
                }
                for (const auto& l : l_logs) vp.add_log(l);
                break;
            }

            case SDLK_P: {
                if (vp.world) {
                    std::vector<std::string> p_logs;
                    if (vp.world->try_transition(kalam, reg, p_logs, {quick_ben}, &state.screen_fx)) {
                        vp.view_elevation = reg.get<PositionComponent>(kalam).elevation;
                        vp.update_fov(reg, vp.world->active_map(), kalam);
                        SideQuestSystem::on_sector_entered(vp.world->active_sector_id(), reg, state, kalam, p_logs);
                        action_took_turn = true;
                    }
                    for (const auto& l : p_logs) vp.add_log(l);
                } else {
                    vp.add_log("[区块传送] 当前运行于单区块模式。");
                }
                break;
            }

            case SDLK_G: {
                if (!reg.has<PositionComponent>(kalam)) break;
                auto& p_pos = reg.get<PositionComponent>(kalam);
                if (p_pos.elevation == ElevationLevel::Street) {
                    const auto& cell = map.get_cell(p_pos.coord, ElevationLevel::Street);
                    if (cell.terrain == TileTerrain::SewerGrateStairs) {
                        p_pos.elevation = ElevationLevel::Underground;
                        vp.view_elevation = ElevationLevel::Underground;
                        vp.add_log(">>> 卡拉姆掀开铁栅栏，顺着生锈铁梯滑入【地下深处阴暗墓穴】！");
                        vp.update_fov(reg, map, kalam);
                        action_took_turn = true;
                    } else {
                        vp.add_log("当前街面位置没有通往地下的下水道铁格栅 (Sewer Grate)。");
                    }
                } else if (p_pos.elevation == ElevationLevel::Underground) {
                    const auto& cell = map.get_cell(p_pos.coord, ElevationLevel::Underground);
                    if (cell.terrain == TileTerrain::SewerGrateStairs) {
                        p_pos.elevation = ElevationLevel::Street;
                        vp.view_elevation = ElevationLevel::Street;
                        vp.add_log(">>> 卡拉姆攀爬铁梯，推开街面铁栅栏返回【达鲁基斯坦街市】！");
                        vp.update_fov(reg, map, kalam);
                        action_took_turn = true;
                    } else {
                        vp.add_log("当前地下墓穴位置没有向上攀爬的排水铁梯。");
                    }
                } else {
                    vp.add_log("屋顶层无法直接使用下水道铁梯。");
                }
                break;
            }

            case SDLK_V:
                state.audio.muted = !state.audio.muted;
                vp.add_log(state.audio.muted ? "[音频] 已静音 (Audio: MUTED)" : "[音频] 音效与 BGM 已开启 (Audio: ON)");
                break;

            case SDLK_F:
                vp.fog_enabled = !vp.fog_enabled;
                vp.add_log(vp.fog_enabled
                    ? "[战术系统] 战争迷雾已启用 (Fog of War: ON)"
                    : "[战术系统] 战术透视全开 (Fog of War: OFF)");
                break;

            case SDLK_C:
                vp.show_crafting_modal = !vp.show_crafting_modal;
                vp.add_log(vp.show_crafting_modal
                    ? "[炼金工坊] 已打开莫兰斯炼金锻造台 [按 1~4 合成军火]"
                    : "[炼金工坊] 已关闭锻造台");
                break;

            case SDLK_M: {
                if (!reg.has<PositionComponent>(kalam)) break;
                auto& p_pos = reg.get<PositionComponent>(kalam);
                std::vector<std::string> m_logs;
                if (SquadTacticsSystem::deploy_mine(kalam, p_pos.coord, p_pos.elevation, reg, state, m_logs)) {
                    state.audio.emit_sfx(SfxEvent::MineArm);
                }
                for (const auto& l : m_logs) vp.add_log(l);
                action_took_turn = true;
                break;
            }

            case SDLK_R: {
                if (!reg.has<ActorComponent>(kalam)) break;
                std::vector<std::string> sq_logs;
                auto& kalam_act = reg.get<ActorComponent>(kalam);
                if (kalam_act.hp < kalam_act.max_hp * 0.5f) {
                    SquadTacticsSystem::trigger_meanas_veil(quick_ben, kalam, reg, state, sq_logs);
                } else {
                    Entity target_enemy = NULL_ENTITY;
                    for (auto [e, pos, a] : reg.view<PositionComponent, ActorComponent>()) {
                        (void)pos;
                        if (a.is_alive && (a.faction == Faction::ImperialClaw ||
                                           a.faction == Faction::ChaosVoidDemons ||
                                           a.faction == Faction::JaghutTyrantRaest)) {
                            target_enemy = e;
                            break;
                        }
                    }
                    if (target_enemy != NULL_ENTITY) {
                        auto enemy_coord = reg.get<PositionComponent>(target_enemy).coord;
                        SquadTacticsSystem::trigger_covering_fire(quick_ben, kalam, enemy_coord, reg, state, sq_logs);
                        std::vector<std::string> haz_logs;
                        HazardSystem::check_and_detonate_gas(enemy_coord, ElevationLevel::Street, reg, map, state, haz_logs);
                        for (const auto& hl : haz_logs) vp.add_log(hl);
                    } else {
                        SquadTacticsSystem::trigger_meanas_veil(quick_ben, kalam, reg, state, sq_logs);
                    }
                }
                for (const auto& l : sq_logs) vp.add_log(l);
                action_took_turn = true;
                break;
            }

            case SDLK_I:
                vp.show_inventory = !vp.show_inventory;
                vp.add_log(vp.show_inventory
                    ? "[装备行囊] 已打开破桥军行囊与装备插槽"
                    : "[装备行囊] 已关闭装备界面");
                break;

            case SDLK_W: case SDLK_UP:
                try_move_player(vp, kalam, reg, map, {0, -1});
                vp.update_fov(reg, map, kalam);
                action_took_turn = true;
                break;
            case SDLK_S: case SDLK_DOWN:
                try_move_player(vp, kalam, reg, map, {0, 1});
                vp.update_fov(reg, map, kalam);
                action_took_turn = true;
                break;
            case SDLK_A: case SDLK_LEFT:
                try_move_player(vp, kalam, reg, map, {-1, 0});
                vp.update_fov(reg, map, kalam);
                action_took_turn = true;
                break;
            case SDLK_D: case SDLK_RIGHT:
                try_move_player(vp, kalam, reg, map, {1, 0});
                vp.update_fov(reg, map, kalam);
                action_took_turn = true;
                break;

            case SDLK_1: {
                if (claw == NULL_ENTITY || !reg.has<PositionComponent>(claw)) break;
                std::vector<SpellWeaveNode> weave = {
                    {WarrenType::Telas, 35.0f},
                    {WarrenType::Rashan, 25.0f}
                };
                auto& claw_pos = reg.get<PositionComponent>(claw);
                std::vector<std::string> spell_logs;
                state.audio.emit_sfx(SfxEvent::WarrenCast);
                WarrenSystem::cast_multi_warren_spell(quick_ben, reg, state, "暗影灼热风暴", weave, claw_pos.coord, &spell_logs);
                for (const auto& l : spell_logs) vp.add_log(l);

                std::vector<std::string> haz_logs;
                HazardSystem::check_and_detonate_gas(claw_pos.coord, claw_pos.elevation, reg, map, state, haz_logs);
                for (const auto& hl : haz_logs) vp.add_log(hl);

                action_took_turn = true;
                break;
            }

            case SDLK_2: {
                std::vector<std::string> b_logs;
                state.audio.emit_sfx(SfxEvent::Explosion);
                BlueFireGasSystem::throw_moranth_munition(kalam, MoranthMunitionType::Burner, {10, 6}, reg, map, false, &b_logs);
                for (const auto& l : b_logs) vp.add_log(l);

                std::vector<std::string> haz_logs;
                HazardSystem::check_and_detonate_gas({10, 6}, ElevationLevel::Street, reg, map, state, haz_logs);
                HazardSystem::check_and_detonate_gas({10, 6}, ElevationLevel::Underground, reg, map, state, haz_logs);
                for (const auto& hl : haz_logs) vp.add_log(hl);

                action_took_turn = true;
                break;
            }

            case SDLK_3: {
                if (claw != NULL_ENTITY && reg.has<ActorComponent>(claw) && reg.get<ActorComponent>(claw).is_alive) {
                    std::vector<std::string> amb_logs;
                    state.audio.emit_sfx(SfxEvent::SwordSlash);
                    RooftopTacticsSystem::execute_plunging_ambush(kalam, claw, reg, map, &amb_logs);
                    for (const auto& l : amb_logs) vp.add_log(l);

                    if (!reg.get<ActorComponent>(claw).is_alive) {
                        std::vector<std::string> f_logs;
                        FactionSystem::on_kill(kalam, claw, reg, f_logs);
                        for (const auto& fl : f_logs) vp.add_log(fl);
                    }

                    vp.update_fov(reg, map, kalam);
                    action_took_turn = true;
                } else {
                    vp.add_log("目标已阵亡，无需再次刺杀。");
                }
                break;
            }

            case SDLK_4: {
                const auto& card = DeckOfDragonsSystem::draw_next_card(state);
                vp.add_log(">>> 翻开龙之塔罗牌: 【" + card.title + "】(" + card.patron_name + ")");
                vp.add_log("神谕: " + card.omen_description);
                action_took_turn = true;
                break;
            }

            case SDLK_5: {
                std::vector<std::string> story_logs;
                StorylineSystem::trigger_azath_sealing(reg, map, state, story_logs);
                for (const auto& l : story_logs) vp.add_log(l);
                action_took_turn = true;
                break;
            }

            case SDLK_6: {
                if (reg.has<ActorComponent>(kalam) && reg.has<InventoryComponent>(kalam)) {
                    auto& actor = reg.get<ActorComponent>(kalam);
                    auto& inv = reg.get<InventoryComponent>(kalam);
                    bool used = false;
                    for (size_t i = 0; i < inv.backpack.size(); ++i) {
                        if (inv.backpack[i].id == "denul_draught") {
                            actor.hp = std::min(actor.max_hp, actor.hp + inv.backpack[i].heal_amount);
                            inv.backpack[i].charges--;
                            if (inv.backpack[i].charges <= 0) {
                                inv.remove_item(i);
                            }
                            used = true;
                            break;
                        }
                    }
                    if (used) {
                        vp.add_log(">>> 卡拉姆饮下【德努尔愈合合剂】! 沃伦生机注入，生命恢复至 "
                                   + std::to_string(actor.hp) + "/" + std::to_string(actor.max_hp));
                        action_took_turn = true;
                    } else {
                        vp.add_log("行囊中已无德努尔合剂。");
                    }
                }
                break;
            }

            case SDLK_7: {
                Vec2i blast_target = {10, 6};
                Entity boss = state.storyline.boss_raest_entity;
                if (boss != NULL_ENTITY && reg.has<PositionComponent>(boss)) {
                    blast_target = reg.get<PositionComponent>(boss).coord;
                }
                std::vector<std::string> cusser_logs;
                BlueFireGasSystem::throw_moranth_munition(kalam, MoranthMunitionType::Sharper, blast_target, reg, map, true, &cusser_logs);
                for (const auto& l : cusser_logs) vp.add_log(l);

                std::vector<std::string> haz_logs;
                HazardSystem::check_and_detonate_gas(blast_target, ElevationLevel::Street, reg, map, state, haz_logs);
                HazardSystem::check_and_detonate_gas(blast_target, ElevationLevel::Underground, reg, map, state, haz_logs);
                for (const auto& hl : haz_logs) vp.add_log(hl);

                action_took_turn = true;
                break;
            }

            case SDLK_SPACE:
                state.turn.global_tick_count++;
                vp.add_log("时间片推移... (Tick +" + std::to_string(state.turn.global_tick_count) + ")");
                action_took_turn = true;
                break;

            default:
                break;
        }

        if (action_took_turn) {
            DarujhistanMap& active_m = vp.world ? vp.world->active_map() : map;

            std::vector<std::string> ai_logs;
            AISystem::update_ai_turns(reg, active_m, state, kalam, ai_logs);
            for (const auto& l : ai_logs) vp.add_log(l);

            std::vector<std::string> story_logs;
            StorylineSystem::check_progression(reg, active_m, state, story_logs);
            for (const auto& l : story_logs) vp.add_log(l);

            std::vector<std::string> quest_logs;
            SideQuestSystem::update_quests(reg, state, kalam, quest_logs);
            for (const auto& ql : quest_logs) vp.add_log(ql);

            std::vector<std::string> rift_logs;
            WarrenRiftSystem::update_rifts(reg, active_m, state, rift_logs);
            for (const auto& rl : rift_logs) vp.add_log(rl);

            std::vector<std::string> mine_trig_logs;
            SquadTacticsSystem::check_mine_triggers(reg, active_m, state, mine_trig_logs);
            for (const auto& mtl : mine_trig_logs) vp.add_log(mtl);

            std::vector<std::string> skirm_logs;
            SquadTacticsSystem::update_cross_faction_skirmishes(reg, active_m, skirm_logs);
            for (const auto& skl : skirm_logs) vp.add_log(skl);
        }
    }

private:
    static void try_move_player(ViewportState& vp, Entity ent, Registry& reg, DarujhistanMap& map, Vec2i delta) {
        if (!reg.has<PositionComponent>(ent)) return;
        auto& pos = reg.get<PositionComponent>(ent);
        Vec2i target = pos.coord + delta;
        if (!map.in_bounds(target)) return;

        if (pos.elevation == ElevationLevel::Rooftop) {
            std::vector<std::string> leap_logs;
            RooftopTacticsSystem::attempt_rooftop_leap(ent, reg, map, target, &leap_logs);
            for (const auto& l : leap_logs) vp.add_log(l);
        } else if (pos.elevation == ElevationLevel::Underground) {
            const auto& cell = map.get_cell(target, ElevationLevel::Underground);
            if (!cell.blocks_movement) {
                pos.coord = target;
            } else {
                vp.add_log("前方是地下墓穴古老石壁，无法通行。");
            }
        } else {
            const auto& cell = map.get_cell(target, ElevationLevel::Street);
            if (!cell.blocks_movement) {
                pos.coord = target;
            } else {
                vp.add_log("前方是坚实建筑外墙，无法穿透。");
            }
        }
    }
};

} // namespace Malazan
