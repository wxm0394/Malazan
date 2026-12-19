#pragma once
#include <SDL3/SDL.h>
#include "Core/ECS.hpp"
#include "Core/Types.hpp"
#include "Core/WorldState.hpp"
#include "Core/AssetPaths.hpp"
#include "Core/SaveLoadSystem.hpp"
#include "Core/GameCommands.hpp"
#include "Components/Components.hpp"
#include "Components/InventoryComponent.hpp"
#include "World/DarujhistanMap.hpp"
#include "Systems/FactionSystem.hpp"
#include "Systems/InteractionSystem.hpp"
#include "Systems/MoranthCraftingSystem.hpp"
#include "Systems/PathfindingSystem.hpp"
#include "Systems/TacticalCombatSystem.hpp"
#include "Story/DialogueSystem.hpp"
#include "Story/NarrativeSystem.hpp"
#include "Render/ViewportState.hpp"
#include "Render/IsoPicking.hpp"
#include "Render/ScreenEffects.hpp"
#include "Render/SpriteAtlas.hpp"

#include <filesystem>
#include <string>
#include <vector>

namespace Malazan {

// 图形界面薄适配层：仅负责 SDL 按键/鼠标到 GameAction 的转换与 UI 弹窗开关，
// 所有玩法逻辑与回合推进均统一委托给无 SDL 依赖的 GameCommands（与无头端到端测试共用单一路径）
class ViewportInputHandler {
public:
    static GameAction map_key_to_action(SDL_Keycode key) {
        switch (key) {
            case SDLK_W: case SDLK_UP:    return GameAction::MoveNorth;
            case SDLK_S: case SDLK_DOWN:  return GameAction::MoveSouth;
            case SDLK_A: case SDLK_LEFT:  return GameAction::MoveWest;
            case SDLK_D: case SDLK_RIGHT: return GameAction::MoveEast;
            case SDLK_SPACE:              return GameAction::Wait;
            // SDLK_1 打开沃伦法术栏弹窗（弹窗内按 1-4 对应 spells.json 全部法术）
            case SDLK_2:                  return GameAction::ThrowMoranth;
            case SDLK_3:                  return GameAction::PlungingAmbush;
            case SDLK_4:                  return GameAction::DrawTarot;
            case SDLK_5:                  return GameAction::AzathSeal;
            case SDLK_6:                  return GameAction::DrinkPotion;
            case SDLK_7:                  return GameAction::ThrowCusser;
            case SDLK_Y:                  return GameAction::CycleSquad;
            case SDLK_K:                  return GameAction::SquadCombo;
            case SDLK_H:                  return GameAction::Overwatch;
            case SDLK_T:                  return GameAction::CycleFormation;
            case SDLK_L:                  return GameAction::HighGroundSnipe;
            case SDLK_U:                  return GameAction::PickupLoot;
            case SDLK_B:                  return GameAction::TriggerSkirmish;
            case SDLK_P:                  return GameAction::PortalTravel;
            case SDLK_G:                  return GameAction::ClimbGrate;
            case SDLK_M:                  return GameAction::DeployMine;
            case SDLK_R:                  return GameAction::CoveringFire;
            case SDLK_F5:                 return GameAction::QuickSave;
            case SDLK_F9:                 return GameAction::QuickLoad;
            case SDLK_TAB:                return GameAction::ToggleElevation;
            default:                      return GameAction::None;
        }
    }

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
        // -2. [F1] 帮助弹窗（可在标题界面或游戏中打开）
        if (vp.show_help_modal) {
            if (key == SDLK_ESCAPE || key == SDLK_F1) {
                vp.show_help_modal = false;
                state.audio.emit_sfx(SfxEvent::UiClick);
            }
            return;
        }

        // -1. 启动标题界面
        if (vp.show_title_screen) {
            if (key == SDLK_RETURN || key == SDLK_KP_ENTER || key == SDLK_1 || key == SDLK_KP_1 || key == SDLK_SPACE) {
                vp.show_title_screen = false;
                vp.title_notice.clear();
                state.audio.emit_sfx(SfxEvent::UiClick);
                vp.add_log("=== 潜入开始！按 [F1] 可随时查看操作指南，左上角提供 4 步新手引导 ===");
            } else if (key == SDLK_2 || key == SDLK_KP_2) {
                bool has_quick = std::filesystem::exists(resolve_writable_path("assets/saves/quick_save.json"));
                bool has_auto = std::filesystem::exists(resolve_writable_path("assets/saves/autosave.json"));
                if (has_quick || has_auto) {
                    run_command(has_quick ? GameAction::QuickLoad : GameAction::ReloadAutosave,
                                vp, reg, map, state, kalam, quick_ben, claw);
                    vp.show_title_screen = false;
                    vp.show_tutorial = false;
                    vp.title_notice.clear();
                } else {
                    vp.title_notice = "未检测到已有存档，请先按 [Enter] 开始新战役并在游戏中按 [F5] 存档。";
                }
                state.audio.emit_sfx(SfxEvent::UiClick);
            } else if (key == SDLK_3 || key == SDLK_KP_3 || key == SDLK_F1) {
                vp.show_help_modal = true;
                state.audio.emit_sfx(SfxEvent::UiClick);
            } else if (key == SDLK_4 || key == SDLK_KP_4 || key == SDLK_ESCAPE) {
                vp.request_quit = true;
                SDL_Event quit_ev{};
                quit_ev.type = SDL_EVENT_QUIT;
                SDL_PushEvent(&quit_ev);
            }
            return;
        }

        // 0. 阵亡弹窗：统一经 GameCommands 执行 QuickLoad / ReloadAutosave，不允许 ESC 绕过
        if (vp.show_game_over_modal) {
            if (key == SDLK_F9 || key == SDLK_R) {
                GameAction act = (key == SDLK_F9) ? GameAction::QuickLoad : GameAction::ReloadAutosave;
                run_command(act, vp, reg, map, state, kalam, quick_ben, claw);
            }
            return;
        }

        // 0b. 终章结局弹窗 / 编年史弹窗
        if (vp.show_epilogue_modal) {
            if (key == SDLK_ESCAPE || key == SDLK_SPACE || key == SDLK_J) {
                vp.show_epilogue_modal = false;
                if (key == SDLK_J) vp.show_chronicle_modal = true;
            }
            return;
        }
        if (vp.show_chronicle_modal) {
            if (key == SDLK_ESCAPE || key == SDLK_J) {
                vp.show_chronicle_modal = false;
            } else if (key == SDLK_O) {
                std::vector<std::string> pov_logs;
                NarrativeSystem::cycle_pov(state, pov_logs);
                for (const auto& l : pov_logs) vp.add_log(l);
            } else if (key == SDLK_1 || key == SDLK_KP_1 ||
                       key == SDLK_2 || key == SDLK_KP_2 ||
                       key == SDLK_3 || key == SDLK_KP_3 ||
                       key == SDLK_4 || key == SDLK_KP_4) {
                NarrativePov target_pov = NarrativePov::Kalam_Bridgeburners;
                if (key == SDLK_2 || key == SDLK_KP_2) target_pov = NarrativePov::Paran_AdjunctTrail;
                else if (key == SDLK_3 || key == SDLK_KP_3) target_pov = NarrativePov::Crokus_PhoenixInn;
                else if (key == SDLK_4 || key == SDLK_KP_4) target_pov = NarrativePov::Rake_MoonsSpawn;
                state.narrative.active_pov = target_pov;
                vp.add_log("【群像视角】已切换至：" + NarrativeSystem::pov_name(target_pov));
            }
            return;
        }

        // 1. 活跃 NPC 对话框（经 GameCommands::choose_dialogue 统一执行并推进回合）
        if (vp.active_dialogue_npc != NULL_ENTITY) {
            if (key == SDLK_ESCAPE) {
                vp.active_dialogue_npc = NULL_ENTITY;
                vp.add_log("结束了与 [" + vp.current_dialogue.speaker_name + "] 的交谈。");
            } else if (key == SDLK_1 || key == SDLK_KP_1 ||
                       key == SDLK_2 || key == SDLK_KP_2 ||
                       key == SDLK_3 || key == SDLK_KP_3) {
                int choice_idx = (key == SDLK_1 || key == SDLK_KP_1) ? 0
                               : ((key == SDLK_2 || key == SDLK_KP_2) ? 1 : 2);
                GameContext ctx = make_ctx(vp, reg, map, state, kalam, quick_ben, claw);
                GameCommands::choose_dialogue(vp.active_dialogue_npc, choice_idx, ctx);
                sync_from_ctx(vp, ctx);
                vp.active_dialogue_npc = NULL_ENTITY;
                vp.advance_tutorial(3);
            }
            return;
        }

        // 1b. 沃伦法术栏弹窗（按 spells.json 顺序选 1-4 施法）
        if (vp.show_spell_modal) {
            if (key == SDLK_ESCAPE) {
                vp.show_spell_modal = false;
                vp.add_log("[沃伦法术栏] 已关闭。");
                return;
            }
            size_t spell_idx = static_cast<size_t>(-1);
            if (key == SDLK_1 || key == SDLK_KP_1) spell_idx = 0;
            else if (key == SDLK_2 || key == SDLK_KP_2) spell_idx = 1;
            else if (key == SDLK_3 || key == SDLK_KP_3) spell_idx = 2;
            else if (key == SDLK_4 || key == SDLK_KP_4) spell_idx = 3;
            if (spell_idx != static_cast<size_t>(-1)) {
                GameContext ctx = make_ctx(vp, reg, map, state, kalam, quick_ben, claw);
                GameCommands::cast_spell_index(spell_idx, ctx);
                sync_from_ctx(vp, ctx);
                vp.show_spell_modal = false;
                vp.advance_tutorial(2);
            }
            return;
        }

        // 2. 莫兰斯炼金锻造台（经 GameCommands::craft_recipe_index 按 get_all_recipes() 顺序合成）
        if (vp.show_crafting_modal) {
            if (key == SDLK_ESCAPE || key == SDLK_C) {
                vp.show_crafting_modal = false;
                vp.add_log("[炼金工坊] 关闭了莫兰斯锻造台。");
                return;
            }
            size_t recipe_idx = static_cast<size_t>(-1);
            if (key == SDLK_1 || key == SDLK_KP_1) recipe_idx = 0;
            else if (key == SDLK_2 || key == SDLK_KP_2) recipe_idx = 1;
            else if (key == SDLK_3 || key == SDLK_KP_3) recipe_idx = 2;
            else if (key == SDLK_4 || key == SDLK_KP_4) recipe_idx = 3;
            if (recipe_idx != static_cast<size_t>(-1)) {
                GameContext ctx = make_ctx(vp, reg, map, state, kalam, quick_ben, claw);
                GameCommands::craft_recipe_index(recipe_idx, ctx);
                sync_from_ctx(vp, ctx);
            }
            return;
        }

        // 3. 所有核心玩法按键统一委托给 GameCommands::execute
        GameAction mapped = map_key_to_action(key);
        if (mapped != GameAction::None) {
            run_command(mapped, vp, reg, map, state, kalam, quick_ben, claw);
            if (mapped == GameAction::MoveNorth || mapped == GameAction::MoveSouth ||
                mapped == GameAction::MoveWest || mapped == GameAction::MoveEast ||
                mapped == GameAction::ToggleElevation) {
                vp.advance_tutorial(1);
            } else if (mapped == GameAction::PlungingAmbush || mapped == GameAction::ThrowMoranth ||
                       mapped == GameAction::SquadCombo || mapped == GameAction::HighGroundSnipe) {
                vp.advance_tutorial(2);
            } else if (mapped == GameAction::PortalTravel) {
                vp.advance_tutorial(4);
            }
            return;
        }

        // 4. 仅剩纯 UI 开关与德拉格尼普尔视图切换
        switch (key) {
            case SDLK_ESCAPE: {
                if (vp.show_inventory) {
                    vp.show_inventory = false;
                } else if (vp.show_dragnipur_wagon) {
                    vp.show_dragnipur_wagon = false;
                } else {
                    SDL_Event quit_ev;
                    quit_ev.type = SDL_EVENT_QUIT;
                    SDL_PushEvent(&quit_ev);
                }
                break;
            }

            case SDLK_1:
            case SDLK_KP_1: {
                vp.show_spell_modal = !vp.show_spell_modal;
                if (vp.show_spell_modal) {
                    vp.show_crafting_modal = false;
                    vp.show_inventory = false;
                    vp.show_dragnipur_wagon = false;
                    vp.add_log("[沃伦法术栏] 按 [1]-[4] 选择快本的沃伦术式，按 [ESC] 关闭。");
                }
                break;
            }

            case SDLK_E: {
                Entity ctrl = active_controlled_actor(state, reg, kalam);
                Entity nearby = InteractionSystem::find_nearby_interactable(ctrl, reg, 2, &state);
                if (nearby != NULL_ENTITY) {
                    vp.active_dialogue_npc = nearby;
                    vp.current_dialogue = DialogueSystem::get_dialogue_for(nearby, ctrl, reg);
                    vp.add_log(">>> 与 [" + vp.current_dialogue.speaker_name + "] 开启对话互动...");
                    vp.advance_tutorial(3);
                } else {
                    vp.add_log("周边 2 格内没有可交互的同盟或市民 NPC。");
                }
                break;
            }

            case SDLK_8: case SDLK_X: {
                bool was_victory = (state.storyline.current_act == StoryAct::Victory);
                run_command(GameAction::DragnipurExecution, vp, reg, map, state, kalam, quick_ben, claw);
                if (was_victory || state.storyline.current_act != StoryAct::Victory) {
                    vp.show_dragnipur_wagon = !vp.show_dragnipur_wagon;
                    vp.add_log(vp.show_dragnipur_wagon
                        ? "[太古神剑] 凝视德拉格尼普尔 (Dragnipur) 内部的纯暗大车与亡魂锁链"
                        : "[太古神剑] 收敛心神，目光返回达鲁基斯坦街市");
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
                    ? "[战术系统] 战争迷雾已开启 (Fog of War: ON)"
                    : "[战术系统] 战术透视全开 (Fog of War: OFF)");
                break;

            case SDLK_C:
                vp.show_crafting_modal = !vp.show_crafting_modal;
                vp.add_log(vp.show_crafting_modal
                    ? "[炼金工坊] 已打开莫兰斯炼金锻造台 [按 1~4 合成军火]"
                    : "[炼金工坊] 已关闭锻造台");
                break;

            case SDLK_I:
                vp.show_inventory = !vp.show_inventory;
                vp.add_log(vp.show_inventory
                    ? "[装备行囊] 已打开焚桥者行囊与装备插槽"
                    : "[装备行囊] 已关闭装备界面");
                break;

            case SDLK_J:
                vp.show_chronicle_modal = !vp.show_chronicle_modal;
                vp.show_inventory = false;
                vp.show_crafting_modal = false;
                vp.show_dragnipur_wagon = false;
                state.audio.emit_sfx(SfxEvent::UiClick);
                break;

            case SDLK_O: {
                std::vector<std::string> pov_logs;
                NarrativeSystem::cycle_pov(state, pov_logs);
                for (const auto& pl : pov_logs) vp.add_log(pl);
                state.audio.emit_sfx(SfxEvent::UiClick);
                break;
            }

            case SDLK_N:
                vp.show_minimap = !vp.show_minimap;
                vp.minimap_sector_override.reset();
                state.audio.emit_sfx(SfxEvent::UiClick);
                vp.add_log(vp.show_minimap ? "【小地图】跨区块战术小地图已开启。" : "【小地图】跨区块战术小地图已隐藏。");
                break;

            case SDLK_F1:
                vp.show_help_modal = !vp.show_help_modal;
                vp.advance_tutorial(4);
                state.audio.emit_sfx(SfxEvent::UiClick);
                break;

            case SDLK_F2:
                vp.show_tutorial = !vp.show_tutorial;
                if (vp.show_tutorial && vp.tutorial_step >= 4) {
                    vp.tutorial_step = 0;
                }
                state.audio.emit_sfx(SfxEvent::UiClick);
                vp.add_log(vp.show_tutorial ? "[新手引导] 已开启左上角 4 步交互式引导。" : "[新手引导] 已关闭新手引导横幅（按 [F2] 可随时重开）。");
                break;

            case SDLK_F3:
                vp.use_sprite_atlas = !vp.use_sprite_atlas;
                state.audio.emit_sfx(SfxEvent::UiClick);
                if (!SpriteAtlas::is_ready()) {
                    vp.add_log("[渲染模式] 像素精灵图集未加载，当前保持 2.5D 矢量渲染模式。");
                } else {
                    vp.add_log(vp.use_sprite_atlas
                        ? "[渲染模式] 已切换为 像素精灵图集模式 (Tiled + Sprite Atlas)"
                        : "[渲染模式] 已切换为 2.5D 程序化矢量模式 (Vector Fallback)");
                }
                break;

            case SDLK_F4:
                vp.show_enemy_intel = !vp.show_enemy_intel;
                state.audio.emit_sfx(SfxEvent::UiClick);
                vp.add_log(vp.show_enemy_intel
                    ? "[战术情报] 已开启敌人视野扇区与巡逻/追击意图预览 ([F4] 切换)"
                    : "[战术情报] 已隐藏敌人视野扇区与巡逻意图预览 ([F4] 切换)");
                break;

            default:
                break;
        }
    }

    static void handle_mouse_motion(float mx, float my, ViewportState& vp, const DarujhistanMap& map) {
        vp.mouse_x = mx;
        vp.mouse_y = my;
        SDL_FRect hb = vp.hotbar_rect();
        bool in_hotbar = (mx >= hb.x && mx <= hb.x + hb.w && my >= hb.y && my <= hb.y + hb.h);
        if (vp.has_blocking_modal() ||
            mx >= vp.map_panel_width() ||
            (vp.show_minimap && MinimapGeometry::in_panel(mx, my, vp.height)) ||
            in_hotbar) {
            vp.hovered_tile.reset();
            return;
        }
        float z = IsoPicking::elevation_to_z(vp.view_elevation);
        Vec2i tile = IsoPicking::screen_to_world(mx, my, z, vp.iso_origin_x(), vp.iso_origin_y());
        if (map.in_bounds(tile)) {
            vp.hovered_tile = tile;
        } else {
            vp.hovered_tile.reset();
        }
    }

    static void handle_mouse_click(
        float mx, float my, Uint8 button,
        ViewportState& vp,
        Registry& reg,
        DarujhistanMap& map,
        WorldState& state,
        Entity& kalam,
        Entity& quick_ben,
        Entity& claw
    ) {
        // 1. 优先命中 UI 按钮（逆序遍历，顶层弹窗优先）
        if (button == SDL_BUTTON_LEFT) {
            for (auto it = vp.ui_buttons.rbegin(); it != vp.ui_buttons.rend(); ++it) {
                if (it->contains(mx, my)) {
                    state.audio.emit_sfx(SfxEvent::UiClick);
                    if (it->action_key == static_cast<uint32_t>(SDLK_Y) && it->payload >= 1 && it->payload <= 3) {
                        SquadMemberSlot target_slot = SquadMemberSlot::Kalam;
                        Entity target_ent = kalam;
                        if (it->payload == 2) { target_slot = SquadMemberSlot::QuickBen; target_ent = quick_ben; }
                        else if (it->payload == 3) { target_slot = SquadMemberSlot::Fiddler; target_ent = state.squad.fiddler_entity; }
                        if (target_ent != NULL_ENTITY && reg.has<ActorComponent>(target_ent) && reg.get<ActorComponent>(target_ent).is_alive) {
                            state.squad.active_slot = target_slot;
                            if (reg.has<PositionComponent>(target_ent)) {
                                vp.view_elevation = reg.get<PositionComponent>(target_ent).elevation;
                                vp.update_fov(reg, map, target_ent, &state);
                            }
                            vp.add_log("【小队切人】当前主控切换为：" + reg.get<ActorComponent>(target_ent).name);
                            return;
                        }
                    }
                    handle_key(static_cast<SDL_Keycode>(it->action_key), vp, reg, map, state, kalam, quick_ben, claw);
                    return;
                }
            }
        }

        if (vp.show_title_screen || vp.show_help_modal ||
            vp.show_inventory || vp.show_dragnipur_wagon || vp.show_crafting_modal || vp.show_spell_modal ||
            vp.show_chronicle_modal || vp.show_epilogue_modal || vp.show_game_over_modal ||
            vp.active_dialogue_npc != NULL_ENTITY) {
            return;
        }

        // 2. 小地图交互
        if (vp.show_minimap && MinimapGeometry::in_panel(mx, my, vp.height)) {
            if (button != SDL_BUTTON_LEFT) return;
            int tab = MinimapGeometry::sector_tab_at(mx, my, vp.height);
            if (tab >= 0 && tab < 5) {
                const SectorId tabs[5] = {
                    SectorId::PhoenixInnQuarter,
                    SectorId::DarujhistanCatacombs,
                    SectorId::GadrobiHillsBarrow,
                    SectorId::MajestyHallEstate,
                    SectorId::LakeAzurShore
                };
                vp.minimap_sector_override = tabs[tab];
                state.audio.emit_sfx(SfxEvent::UiClick);
                if (vp.world && vp.world->has_sector(tabs[tab])) {
                    vp.add_log("【小地图】正在预览区块: " + vp.world->get_sector(tabs[tab]).name());
                }
                return;
            }
            SectorId active_sec = vp.world ? vp.world->active_sector_id() : SectorId::PhoenixInnQuarter;
            SectorId viewed_sec = vp.minimap_sector_override.value_or(active_sec);
            if (viewed_sec == active_sec) {
                auto grid_opt = MinimapGeometry::grid_coord_at(mx, my, vp.height, map.width(), map.height());
                if (grid_opt.has_value()) {
                    handle_world_tile_click(*grid_opt, vp, reg, map, state, kalam, quick_ben, claw);
                }
            } else {
                vp.add_log("【小地图】请先穿过金色传送门抵达该区块，再点击寻路。");
            }
            return;
        }

        // 3. 右键取消锁定与路径
        if (button == SDL_BUTTON_RIGHT) {
            vp.active_mouse_path.clear();
            vp.selected_target = NULL_ENTITY;
            state.audio.emit_sfx(SfxEvent::UiClick);
            vp.add_log("已取消当前目标锁定与寻路路径。");
            return;
        }

        // 4. 左键等距地图点击
        if (button == SDL_BUTTON_LEFT && mx < vp.map_panel_width()) {
            float z = IsoPicking::elevation_to_z(vp.view_elevation);
            Vec2i tile = IsoPicking::screen_to_world(mx, my, z, vp.iso_origin_x(), vp.iso_origin_y());
            if (map.in_bounds(tile)) {
                handle_world_tile_click(tile, vp, reg, map, state, kalam, quick_ben, claw);
            }
        }
    }

    static void handle_world_tile_click(
        Vec2i tile,
        ViewportState& vp,
        Registry& reg,
        DarujhistanMap& map,
        WorldState& state,
        Entity& kalam,
        Entity& quick_ben,
        Entity& claw
    ) {
        Entity controlled = active_controlled_actor(state, reg, kalam);
        if (controlled == NULL_ENTITY || !reg.has<PositionComponent>(controlled) || !reg.has<ActorComponent>(controlled)) {
            return;
        }
        auto& k_pos = reg.get<PositionComponent>(controlled);
        auto& k_act = reg.get<ActorComponent>(controlled);
        SectorId cur_sec = vp.world ? vp.world->active_sector_id() : k_pos.sector;

        Entity clicked_ent = NULL_ENTITY;
        for (auto [ent, pos, act] : reg.view<PositionComponent, ActorComponent>()) {
            if (!act.is_alive || ent == controlled || pos.sector != cur_sec) continue;
            if (pos.coord == tile) {
                clicked_ent = ent;
                break;
            }
        }

        if (clicked_ent != NULL_ENTITY) {
            vp.selected_target = clicked_ent;
            auto& target_act = reg.get<ActorComponent>(clicked_ent);
            auto& target_pos = reg.get<PositionComponent>(clicked_ent);
            int32_t dist = k_pos.coord.manhattan_dist(target_pos.coord);

            if (FactionSystem::are_factions_hostile(k_act.faction, target_act.faction)) {
                if (dist <= 2) {
                    std::vector<std::string> atk_logs;
                    TacticalCombatSystem::execute_tactical_attack(
                        controlled, clicked_ent, 38, DamageType::PhysicalSlash,
                        reg, map, state, atk_logs, StatusEffectType::Bleeding, 2, 8);
                    if (reg.has<StealthComponent>(controlled) && reg.get<StealthComponent>(controlled).in_stealth) {
                        reg.get<StealthComponent>(controlled).in_stealth = false;
                        reg.get<StealthComponent>(controlled).stealth_turns = 0;
                    }
                    ScreenEffects::add_trauma(state.screen_fx, 0.35f);
                    state.audio.emit_sfx(SfxEvent::SwordSlash);
                    for (const auto& al : atk_logs) vp.add_log(al);
                    vp.active_mouse_path.clear();
                    vp.advance_tutorial(2);
                    advance_via_commands(vp, reg, map, state, kalam, quick_ben, claw, 600);
                    return;
                }
                vp.add_log("【锁定目标】" + target_act.name + " (HP " + std::to_string(target_act.hp) +
                           "/" + std::to_string(target_act.max_hp) + ")，正在沿 A* 路径逼近...");
            } else if (dist <= 2) {
                handle_key(SDLK_E, vp, reg, map, state, kalam, quick_ben, claw);
                return;
            }
        }

        PathNode start{k_pos.coord, k_pos.elevation};
        PathNode goal{tile, vp.view_elevation};
        auto path = PathfindingSystem::find_path(start, goal, map, k_pos.can_climb_roofs);
        if (path.size() >= 2) {
            k_pos.coord = path[1].pos;
            k_pos.elevation = path[1].elev;
            vp.view_elevation = k_pos.elevation;
            vp.active_mouse_path.assign(path.begin() + 1, path.end());
            vp.update_fov(reg, map, controlled, &state);
            state.audio.emit_sfx(SfxEvent::Footstep);
            vp.add_log("【鼠标寻路】移动至 (" + std::to_string(k_pos.coord.x) + "," +
                       std::to_string(k_pos.coord.y) + ")，剩余 " +
                       std::to_string(vp.active_mouse_path.size() - 1) + " 步。");
            vp.advance_tutorial(1);
            advance_via_commands(vp, reg, map, state, kalam, quick_ben, claw, 250);
        } else {
            vp.active_mouse_path.clear();
            vp.add_log("【鼠标寻路】目标坐标 (" + std::to_string(tile.x) + "," +
                       std::to_string(tile.y) + ") 不可达或已在当前位置。");
        }
    }

private:
    static GameContext make_ctx(
        ViewportState& vp, Registry& reg, DarujhistanMap& map, WorldState& state,
        Entity& kalam, Entity& quick_ben, Entity& claw
    ) {
        return GameContext{
            .reg = reg,
            .world = vp.world,
            .fallback_map = &map,
            .state = state,
            .kalam = kalam,
            .quick_ben = quick_ben,
            .claw = claw,
            .selected_target = vp.selected_target,
            .view_elevation = vp.view_elevation,
            .show_game_over_modal = vp.show_game_over_modal,
            .show_epilogue_modal = vp.show_epilogue_modal,
            .logs = {}
        };
    }

    static void sync_from_ctx(ViewportState& vp, GameContext& ctx) {
        vp.selected_target = ctx.selected_target;
        vp.view_elevation = ctx.view_elevation;
        vp.show_game_over_modal = ctx.show_game_over_modal;
        vp.show_epilogue_modal = ctx.show_epilogue_modal;
        for (const auto& l : ctx.logs) vp.add_log(l);
        Entity ctrl = ctx.controlled();
        if (ctrl != NULL_ENTITY && ctx.reg.has<PositionComponent>(ctrl)) {
            vp.update_fov(ctx.reg, ctx.active_map(), ctrl, &ctx.state);
        }
    }

    static void run_command(
        GameAction action, ViewportState& vp, Registry& reg, DarujhistanMap& map,
        WorldState& state, Entity& kalam, Entity& quick_ben, Entity& claw
    ) {
        GameContext ctx = make_ctx(vp, reg, map, state, kalam, quick_ben, claw);
        GameCommands::execute(action, ctx);
        sync_from_ctx(vp, ctx);
    }

    static void advance_via_commands(
        ViewportState& vp, Registry& reg, DarujhistanMap& map,
        WorldState& state, Entity& kalam, Entity& quick_ben, Entity& claw,
        int32_t action_cost = 1000
    ) {
        GameContext ctx = make_ctx(vp, reg, map, state, kalam, quick_ben, claw);
        GameCommands::consume_action_energy_and_maybe_advance(ctx, action_cost);
        sync_from_ctx(vp, ctx);
    }

    static Entity active_controlled_actor(const WorldState& state, Registry& reg, Entity fallback_kalam) {
        Entity active = SquadTacticsSystem::get_active_member(state, reg);
        if (active != NULL_ENTITY && reg.has<ActorComponent>(active) && reg.get<ActorComponent>(active).is_alive &&
            reg.has<PositionComponent>(active)) {
            return active;
        }
        return fallback_kalam;
    }
};

} // namespace Malazan
