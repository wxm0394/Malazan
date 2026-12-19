#pragma once
#include <SDL3/SDL.h>
#include "Core/ECS.hpp"
#include "Core/Types.hpp"
#include "Core/WorldState.hpp"
#include "Components/Components.hpp"
#include "Components/AIComponent.hpp"
#include "Components/BossComponent.hpp"
#include "Components/InventoryComponent.hpp"
#include "Components/StatusEffectComponent.hpp"
#include "Components/FactionReputationComponent.hpp"
#include "World/DarujhistanMap.hpp"
#include "World/HazardSystem.hpp"
#include "Systems/FactionSystem.hpp"
#include "Systems/InteractionSystem.hpp"
#include "Systems/SquadTacticsSystem.hpp"
#include "Story/StorylineSystem.hpp"
#include "Story/SideQuestSystem.hpp"
#include "Story/NarrativeSystem.hpp"
#include "Render/AudioSystem.hpp"
#include "Render/Font8x8.hpp"
#include "Render/ViewportState.hpp"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace Malazan {

class HudRenderer {
public:
    // 按显示列宽安全截断 UTF-8 文本（ASCII 计 1 列，中文等多字节字符计 2 列），防止右侧溢框
    static std::string fit_text_width(const std::string& s, float max_px, float scale) {
        if (max_px <= 16.0f || scale <= 0.1f) return "";
        float col_px = 6.6f * scale;
        size_t max_cols = static_cast<size_t>(std::max(4.0f, std::floor(max_px / col_px)));

        size_t cols = 0;
        size_t i = 0;
        size_t last_safe = 0;
        bool exceeded = false;
        while (i < s.size()) {
            unsigned char c = static_cast<unsigned char>(s[i]);
            size_t step = 1;
            size_t char_cols = 1;
            if ((c & 0x80u) == 0u) {
                step = 1;
                char_cols = 1;
            } else if ((c & 0xE0u) == 0xC0u) {
                step = 2;
                char_cols = 2;
            } else if ((c & 0xF0u) == 0xE0u) {
                step = 3;
                char_cols = 2;
            } else if ((c & 0xF8u) == 0xF0u) {
                step = 4;
                char_cols = 2;
            }
            if (i + step > s.size()) step = s.size() - i;

            if (cols + char_cols > max_cols) {
                exceeded = true;
                break;
            }
            if (cols + char_cols + 3 <= max_cols) {
                last_safe = i + step;
            }
            cols += char_cols;
            i += step;
        }
        if (!exceeded) return s;
        if (last_safe == 0) return s.substr(0, std::min<size_t>(s.size(), 3));
        return s.substr(0, last_safe) + "...";
    }

    static const char* elevation_cn(ElevationLevel elev) {
        if (elev == ElevationLevel::Rooftop) return "屋顶";
        if (elev == ElevationLevel::Underground) return "地下";
        return "街面";
    }

    static const char* terrain_cn(TileTerrain t) {
        switch (t) {
            case TileTerrain::OpenPaved:        return "青石街面";
            case TileTerrain::NarrowAlley:      return "幽暗窄巷";
            case TileTerrain::BuildingWall:     return "建筑墙体";
            case TileTerrain::SlateRooftop:     return "青石屋顶";
            case TileTerrain::FlatTerrace:      return "高台露台";
            case TileTerrain::EmptyAir:         return "屋檐虚空";
            case TileTerrain::SewerGrateStairs: return "下水道铁格栅";
            case TileTerrain::CatacombTunnel:   return "地下古墓通道";
            case TileTerrain::CatacombWall:     return "地下岩壁";
            case TileTerrain::UndergroundPipe:  return "蓝火主管道";
            case TileTerrain::AzathRootNode:    return "阿扎斯根须节点";
            case TileTerrain::DestroyedRubble:  return "爆破瓦砾残垣";
            default:                            return "未知地形";
        }
    }

    static const char* ai_state_cn(AIBehaviorState st) {
        switch (st) {
            case AIBehaviorState::Patrol:     return "巡逻";
            case AIBehaviorState::Suspicious: return "警觉调查";
            case AIBehaviorState::Combat:     return "全速接战";
            case AIBehaviorState::Flee:       return "重伤撤退";
            case AIBehaviorState::Panicked:   return "士气恐慌";
            default:                          return "待命";
        }
    }

    static SDL_Color log_color(const std::string& msg) {
        if (msg.find("阵亡") != std::string::npos || msg.find("爆燃") != std::string::npos ||
            msg.find("塌方") != std::string::npos || msg.find("警报") != std::string::npos ||
            msg.find("眩晕") != std::string::npos || msg.find("重创") != std::string::npos ||
            msg.find("反噬") != std::string::npos || msg.find("灼烧") != std::string::npos ||
            msg.find("恐慌") != std::string::npos || msg.find("士气崩溃") != std::string::npos) {
            return {255, 118, 108, 255};
        }
        if (msg.find("沃伦") != std::string::npos || msg.find("法术") != std::string::npos ||
            msg.find("蓝火") != std::string::npos || msg.find("阿扎斯") != std::string::npos ||
            msg.find("塔罗") != std::string::npos || msg.find("传送门") != std::string::npos) {
            return {142, 218, 255, 255};
        }
        if (msg.find("愈合") != std::string::npos || msg.find("恢复") != std::string::npos ||
            msg.find("隐匿") != std::string::npos || msg.find("存档") != std::string::npos ||
            msg.find("拾取") != std::string::npos || msg.find("同盟") != std::string::npos) {
            return {140, 236, 162, 255};
        }
        if (msg.find("编年史") != std::string::npos || msg.find("对话") != std::string::npos ||
            msg.find("交谈") != std::string::npos || msg.find("遭遇战") != std::string::npos) {
            return {255, 222, 130, 255};
        }
        return {206, 215, 228, 255};
    }

    // 4 步交互式新手引导悬浮横幅（左上角地图区，不遮挡右侧 HUD 与左下小地图）
    static void render_tutorial_banner(SDL_Renderer* renderer, ViewportState& vp) {
        if (vp.show_title_screen || !vp.show_tutorial || vp.tutorial_step >= 4) return;

        float map_w = vp.map_panel_width();
        float bw = std::clamp(map_w - 32.0f, 280.0f, 430.0f);
        float bh = 76.0f;
        float bx = 16.0f;
        float by = 14.0f;

        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        SDL_FRect bg{bx, by, bw, bh};
        SDL_SetRenderDrawColor(renderer, 14, 22, 36, 232);
        SDL_RenderFillRect(renderer, &bg);
        SDL_SetRenderDrawColor(renderer, 0, 210, 255, 235);
        SDL_RenderRect(renderer, &bg);

        std::string hdr;
        std::string body1;
        std::string body2;
        if (vp.tutorial_step == 0) {
            hdr = "新手引导 1/4 · 屋脊潜行与移动";
            body1 = "用 [W/A/S/D] 或左键点击地图格移动卡拉姆，";
            body2 = "按 [TAB] 可切换屋顶 / 街面 / 地下层视角。";
        } else if (vp.tutorial_step == 1) {
            hdr = "新手引导 2/4 · 隐匿伏击与沃伦法术";
            body1 = "按 [3] 屋顶飞扑伏击帝国爪牙，或点击底部";
            body2 = "技能栏 [1] 沃伦法术，左键点敌亦可近战突袭。";
        } else if (vp.tutorial_step == 2) {
            hdr = "新手引导 3/4 · 同盟对话与情报";
            body1 = "靠近克罗库斯或克鲁普（2 格内）按 [E] 对话，";
            body2 = "或直接左键点击附近友方 NPC 推进剧情。";
        } else {
            hdr = "新手引导 4/4 · 跨区传送与随时查阅";
            body1 = "前往金色光柱按 [P] 穿梭五大区块；";
            body2 = "随时按 [F1] 查看完整操作与机制说明。";
        }

        FontRenderer::draw_text(renderer, fit_text_width(hdr, bw - 92.0f, 1.25f), bx + 10.0f, by + 8.0f, 1.25f, {255, 220, 95, 255});
        FontRenderer::draw_text(renderer, fit_text_width(body1, bw - 20.0f, 1.12f), bx + 10.0f, by + 29.0f, 1.12f, {225, 235, 245, 255});
        FontRenderer::draw_text(renderer, fit_text_width(body2, bw - 20.0f, 1.12f), bx + 10.0f, by + 49.0f, 1.12f, {175, 215, 240, 255});

        SDL_FRect skip_r{bx + bw - 82.0f, by + 6.0f, 74.0f, 20.0f};
        bool hov = vp.is_hovered(skip_r);
        SDL_SetRenderDrawColor(renderer, hov ? 46 : 28, hov ? 64 : 40, hov ? 92 : 60, 240);
        SDL_RenderFillRect(renderer, &skip_r);
        SDL_SetRenderDrawColor(renderer, hov ? 160 : 110, hov ? 220 : 145, hov ? 255 : 185, 240);
        SDL_RenderRect(renderer, &skip_r);
        FontRenderer::draw_text(renderer, "[F2] 跳过", skip_r.x + 6.0f, skip_r.y + 3.0f, 1.05f, {215, 230, 248, 255});
        vp.ui_buttons.push_back(UiHitBox{skip_r.x, skip_r.y, skip_r.w, skip_r.h, static_cast<uint32_t>(SDLK_F2), 0});
    }

    // ③ 底部战术技能栏（7 槽核心战斗动作，显示实时弹药/压力/可用态与鼠标悬停高亮）
    static void render_bottom_hotbar(
        SDL_Renderer* renderer,
        ViewportState& vp,
        Registry& reg,
        const WorldState& state,
        Entity kalam,
        Entity quick_ben
    ) {
        if (vp.show_title_screen) return;

        SDL_FRect bar = vp.hotbar_rect();
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(renderer, 11, 16, 25, 236);
        SDL_RenderFillRect(renderer, &bar);
        SDL_SetRenderDrawColor(renderer, 66, 102, 142, 235);
        SDL_RenderRect(renderer, &bar);

        Entity ctrl = SquadTacticsSystem::get_active_member(state, reg);
        if (ctrl == NULL_ENTITY || !reg.has<ActorComponent>(ctrl) || !reg.get<ActorComponent>(ctrl).is_alive) {
            ctrl = kalam;
        }

        // 读取实时资源与条件
        int32_t burner_ammo = 0;
        int32_t sharper_ammo = 0;
        if (ctrl != NULL_ENTITY && reg.has<MoranthMunitionComponent>(ctrl)) {
            const auto& mc = reg.get<MoranthMunitionComponent>(ctrl);
            auto it_b = mc.ammo.find(MoranthMunitionType::Burner);
            if (it_b != mc.ammo.end()) burner_ammo = static_cast<int32_t>(it_b->second);
            auto it_s = mc.ammo.find(MoranthMunitionType::Sharper);
            if (it_s != mc.ammo.end()) sharper_ammo = static_cast<int32_t>(it_s->second);
        }
        int32_t potion_count = 0;
        if (kalam != NULL_ENTITY && reg.has<InventoryComponent>(kalam)) {
            const auto& inv = reg.get<InventoryComponent>(kalam);
            for (const auto& item : inv.backpack) {
                if (item.id == "denul_draught") potion_count += item.charges;
            }
        }
        int32_t stress_pct = 0;
        if (quick_ben != NULL_ENTITY && reg.has<WarrenChannelerComponent>(quick_ben)) {
            const auto& wc = reg.get<WarrenChannelerComponent>(quick_ben);
            if (wc.max_safe_stress > 1.0f) {
                stress_pct = static_cast<int32_t>(std::lround((wc.current_stress / wc.max_safe_stress) * 100.0f));
            }
        }
        bool on_roof = (ctrl != NULL_ENTITY && reg.has<PositionComponent>(ctrl) &&
                        reg.get<PositionComponent>(ctrl).elevation == ElevationLevel::Rooftop);
        bool kalam_ctrl = (ctrl == kalam);
        int32_t combo = state.squad.combo_gauge;
        size_t ow_count = state.tactics.active_overwatches.size();

        struct SlotInfo {
            const char* key_tag;
            const char* title;
            std::string sub;
            SDL_Keycode key;
            SDL_Color accent;
            bool enabled;
        };

        const SlotInfo slots[7] = {
            {"1", "沃伦法术", "压 " + std::to_string(stress_pct) + "%", SDLK_1, {195, 138, 255, 255}, true},
            {"2", "炙焰爆弹", "余 x" + std::to_string(burner_ammo), SDLK_2, {255, 150, 72, 255}, burner_ammo > 0},
            {"3", "屋顶飞扑", on_roof ? "可发动" : "需屋顶", SDLK_3, {0, 225, 255, 255}, on_roof},
            {"6", "德努尔药", kalam_ctrl ? ("余 x" + std::to_string(potion_count)) : "需卡拉姆", SDLK_6, {110, 238, 148, 255}, kalam_ctrl && potion_count > 0},
            {"7", "卡瑟巨弹", "余 x" + std::to_string(sharper_ammo), SDLK_7, {255, 108, 92, 255}, sharper_ammo > 0},
            {"H", "警戒伏击", ow_count > 0 ? ("警戒 " + std::to_string(ow_count)) : "待机", SDLK_H, {255, 212, 90, 255}, true},
            {"K", "三人合击", std::to_string(combo) + "/100", SDLK_K, {255, 192, 68, 255}, combo >= 100}
        };

        constexpr float pad = 6.0f;
        constexpr float gap = 5.0f;
        float slot_w = (bar.w - pad * 2.0f - gap * 6.0f) / 7.0f;
        float slot_h = bar.h - pad * 2.0f;
        float sy = bar.y + pad;

        for (int i = 0; i < 7; ++i) {
            float sx = bar.x + pad + static_cast<float>(i) * (slot_w + gap);
            SDL_FRect sr{sx, sy, slot_w, slot_h};
            bool hov = !vp.has_blocking_modal() && vp.is_hovered(sr);

            if (!slots[i].enabled) {
                SDL_SetRenderDrawColor(renderer, hov ? 26 : 18, hov ? 30 : 22, hov ? 38 : 30, 235);
            } else if (hov) {
                SDL_SetRenderDrawColor(renderer, 34, 52, 78, 248);
            } else {
                SDL_SetRenderDrawColor(renderer, 20, 30, 46, 238);
            }
            SDL_RenderFillRect(renderer, &sr);

            SDL_Color bc = slots[i].enabled ? slots[i].accent : SDL_Color{80, 92, 108, 190};
            if (hov) {
                SDL_SetRenderDrawColor(renderer, 255, 235, 140, 255);
            } else {
                SDL_SetRenderDrawColor(renderer, bc.r, bc.g, bc.b, slots[i].enabled ? 220 : 140);
            }
            SDL_RenderRect(renderer, &sr);

            SDL_Color key_col = slots[i].enabled ? SDL_Color{255, 224, 118, 255} : SDL_Color{120, 130, 145, 255};
            SDL_Color name_col = slots[i].enabled ? SDL_Color{235, 242, 250, 255} : SDL_Color{125, 134, 148, 255};
            SDL_Color sub_col = slots[i].enabled ? slots[i].accent : SDL_Color{110, 118, 132, 255};

            FontRenderer::draw_text(renderer, std::string("[") + slots[i].key_tag + "]", sx + 4.0f, sy + 2.0f, 0.95f, key_col);
            FontRenderer::draw_text(renderer, fit_text_width(slots[i].title, slot_w - 8.0f, 1.05f), sx + 4.0f, sy + 16.0f, 1.05f, name_col);
            FontRenderer::draw_text(renderer, fit_text_width(slots[i].sub, slot_w - 8.0f, 0.95f), sx + 4.0f, sy + 32.0f, 0.95f, sub_col);

            vp.ui_buttons.push_back(UiHitBox{sr.x, sr.y, sr.w, sr.h, static_cast<uint32_t>(slots[i].key), i});
        }
    }

    // ③ 鼠标悬停战术提示卡（自动翻折防越界：地形特性、密闭爆燃/蓝火警告、单位状态与左键动作预测）
    static void render_hover_tooltip(
        SDL_Renderer* renderer,
        const ViewportState& vp,
        Registry& reg,
        const DarujhistanMap& map,
        const WorldState& state,
        Entity kalam
    ) {
        if (vp.has_blocking_modal() || !vp.hovered_tile.has_value()) return;
        Vec2i tile = *vp.hovered_tile;
        if (!map.in_bounds(tile)) return;

        SectorId cur_sec = vp.world ? vp.world->active_sector_id() : SectorId::PhoenixInnQuarter;
        const auto& cell = map.get_cell(tile, vp.view_elevation);
        const auto& street_cell = map.get_cell(tile, ElevationLevel::Street);

        struct TipLine {
            std::string text;
            SDL_Color col;
        };
        std::vector<TipLine> lines;
        lines.reserve(8);

        std::string hdr = "(" + std::to_string(tile.x) + "," + std::to_string(tile.y) + ") " +
                          terrain_cn(cell.terrain) + " [" + elevation_cn(vp.view_elevation) + "]";
        lines.push_back({hdr, {255, 224, 122, 255}});

        // 地形战术特性
        if (cell.terrain == TileTerrain::SewerGrateStairs || street_cell.terrain == TileTerrain::SewerGrateStairs) {
            lines.push_back({"下水道格栅：按 [G] 上下穿行，可导通瓦斯", {80, 235, 215, 255}});
        } else if (cell.terrain == TileTerrain::SlateRooftop || cell.terrain == TileTerrain::FlatTerrace) {
            lines.push_back({"高处优势：打街面 +35% 伤害，可 [3] 飞扑", {125, 215, 255, 255}});
        } else if (cell.terrain == TileTerrain::NarrowAlley) {
            lines.push_back({"狭窄地形：瓦斯在此处极易触发剧烈爆燃", {255, 185, 110, 255}});
        }

        // 传送门检测
        if (vp.world) {
            for (const auto& pt : vp.world->active_sector().get_portals()) {
                if (pt.trigger_pos == tile) {
                    lines.push_back({"金色传送门：" + pt.portal_name + " ([P] 穿梭)", {255, 220, 70, 255}});
                    break;
                }
            }
        }

        // 瓦斯云与燃烧蓝火检测
        for (const auto& gc : state.hazards.active_gas_clouds) {
            if (gc.sector == cur_sec && gc.pos == tile && gc.elev == vp.view_elevation && gc.concentration > 5.0f) {
                bool confined = HazardSystem::is_confined_gas_cell(tile, vp.view_elevation, gc.concentration, map, state, cur_sec);
                if (!gc.is_combustible) {
                    lines.push_back({"浓烟幕墙（不可燃）：累积遮蔽度阻断视野", {180, 195, 212, 255}});
                } else if (confined) {
                    lines.push_back({"高压瓦斯(密闭)：遇火剧烈爆燃 + 屋顶塌方!", {255, 92, 86, 255}});
                } else {
                    lines.push_back({"蓝火瓦斯(开阔)：遇火转为持续蔓延蓝火墙", {255, 168, 78, 255}});
                }
                break;
            }
        }
        if (cell.is_scorched) {
            lines.push_back({"焦痕地格（已燃尽，不再蔓延）", {150, 142, 138, 255}});
        }
        for (const auto& f : state.hazards.active_fires) {
            if (f.sector == cur_sec && f.pos == tile && f.elev == vp.view_elevation && f.turns_remaining > 0) {
                lines.push_back({"蓝火火墙：每回合 " + std::to_string(f.burn_damage) +
                                 " 灼烧（余 " + std::to_string(f.turns_remaining) + " 回合）", {110, 215, 255, 255}});
                break;
            }
        }

        // 战争迷雾可见性检查（仅在可见或透视时显示单位详情）
        bool tile_visible = !vp.fog_enabled;
        if (!tile_visible && !vp.fog_grid.empty()) {
            size_t idx = static_cast<size_t>(tile.y * map.width() + tile.x);
            if (idx < vp.fog_grid.size() && vp.fog_grid[idx] == VisibilityState::Visible) {
                tile_visible = true;
            }
        }

        Entity ctrl = SquadTacticsSystem::get_active_member(state, reg);
        if (ctrl == NULL_ENTITY || !reg.has<ActorComponent>(ctrl) || !reg.get<ActorComponent>(ctrl).is_alive) {
            ctrl = kalam;
        }
        Vec2i ctrl_pos{0, 0};
        Faction ctrl_faction = Faction::Bridgeburners;
        bool has_ctrl = (ctrl != NULL_ENTITY && reg.has<PositionComponent>(ctrl) && reg.has<ActorComponent>(ctrl));
        if (has_ctrl) {
            ctrl_pos = reg.get<PositionComponent>(ctrl).coord;
            ctrl_faction = reg.get<ActorComponent>(ctrl).faction;
        }

        Entity hovered_ent = NULL_ENTITY;
        if (tile_visible) {
            for (auto [ent, pos, act] : reg.view<PositionComponent, ActorComponent>()) {
                if (!act.is_alive || pos.sector != cur_sec) continue;
                if (pos.coord == tile) {
                    hovered_ent = ent;
                    break;
                }
            }
        }

        int32_t dist = has_ctrl ? ctrl_pos.manhattan_dist(tile) : 0;
        if (hovered_ent != NULL_ENTITY) {
            const auto& act = reg.get<ActorComponent>(hovered_ent);
            const auto& epos = reg.get<PositionComponent>(hovered_ent);
            bool hostile = FactionSystem::are_factions_hostile(ctrl_faction, act.faction);
            std::string unit_line = act.name + "  HP " + std::to_string(act.hp) + "/" + std::to_string(act.max_hp) +
                                    " [" + elevation_cn(epos.elevation) + "]";
            lines.push_back({unit_line, hostile ? SDL_Color{255, 112, 108, 255} : SDL_Color{130, 240, 165, 255}});

            if (hostile && reg.has<AIComponent>(hovered_ent)) {
                const auto& ai = reg.get<AIComponent>(hovered_ent);
                std::string ai_line = std::string("状态：") + ai_state_cn(ai.state) +
                                      " | 攻击 " + std::to_string(ai.attack_power) +
                                      " | 射程 " + std::to_string(ai.attack_range);
                if (reg.has<MoraleComponent>(hovered_ent)) {
                    ai_line += " | 士气 " + std::to_string(reg.get<MoraleComponent>(hovered_ent).morale);
                }
                lines.push_back({ai_line, {255, 195, 130, 255}});
            }
            if (reg.has<StatusEffectComponent>(hovered_ent) && !reg.get<StatusEffectComponent>(hovered_ent).effects.empty()) {
                lines.push_back({"效果：" + reg.get<StatusEffectComponent>(hovered_ent).summary_string(), {215, 175, 255, 255}});
            }

            if (hovered_ent != ctrl) {
                if (hostile) {
                    if (dist <= 2) {
                        lines.push_back({"左键：近战突袭（附带流血）", {255, 225, 110, 255}});
                    } else {
                        lines.push_back({"左键：锁定目标并 A* 逼近（距 " + std::to_string(dist) + " 格）", {210, 225, 240, 255}});
                    }
                } else if (dist <= 2) {
                    lines.push_back({"左键 / [E]：开启对话互动", {135, 245, 200, 255}});
                }
            }
        } else if (cell.blocks_movement) {
            lines.push_back({"不可通行地形", {150, 160, 175, 255}});
        } else if (has_ctrl && dist > 0) {
            lines.push_back({"左键：A* 寻路移动（距 " + std::to_string(dist) + " 格）", {175, 210, 238, 255}});
        }

        // 计算悬浮卡尺寸并在鼠标旁自动翻折定位（不越出地图区）
        constexpr float tip_w = 248.0f;
        constexpr float line_h = 16.0f;
        float tip_h = 14.0f + static_cast<float>(lines.size()) * line_h;
        float tx = vp.mouse_x + 16.0f;
        float ty = vp.mouse_y + 16.0f;
        float max_x = vp.map_panel_width() - tip_w - 8.0f;
        float max_y = static_cast<float>(vp.height) - tip_h - 8.0f;
        if (tx > max_x) tx = std::max(8.0f, vp.mouse_x - tip_w - 14.0f);
        if (ty > max_y) ty = std::max(8.0f, vp.mouse_y - tip_h - 14.0f);

        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        SDL_FRect tip_r{tx, ty, tip_w, tip_h};
        SDL_SetRenderDrawColor(renderer, 10, 15, 24, 238);
        SDL_RenderFillRect(renderer, &tip_r);
        SDL_SetRenderDrawColor(renderer, 90, 150, 205, 240);
        SDL_RenderRect(renderer, &tip_r);

        float cy = ty + 7.0f;
        for (size_t i = 0; i < lines.size(); ++i) {
            float sc = (i == 0) ? 1.12f : 1.02f;
            FontRenderer::draw_text(renderer, fit_text_width(lines[i].text, tip_w - 14.0f, sc),
                                    tx + 7.0f, cy, sc, lines[i].col);
            cy += line_h;
        }
    }

    static void render_hud(
        SDL_Renderer* renderer,
        ViewportState& vp,
        Registry& reg,
        const DarujhistanMap& map,
        const WorldState& state,
        Entity kalam,
        Entity quick_ben,
        Entity claw
    ) {
        (void)claw;
        // 1. 左侧地图区：新手引导、遭遇战横幅与底部 7 槽技能栏（不受右侧 HUD 剪裁）
        render_tutorial_banner(renderer, vp);

        {
            SectorId cur_sec = vp.world ? vp.world->active_sector_id() : SectorId::PhoenixInnQuarter;
            for (const auto& sk : state.skirmishes.skirmishes) {
                if (sk.sector == cur_sec && sk.started) {
                    float map_w = vp.map_panel_width();
                    float bw = std::clamp(map_w - 32.0f, 260.0f, 430.0f);
                    float bx = 16.0f;
                    float by = (vp.show_tutorial && vp.tutorial_step < 4) ? 98.0f : 14.0f;
                    SDL_FRect banner{bx, by, bw, 50.0f};
                    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
                    SDL_SetRenderDrawColor(renderer, sk.resolved ? 18 : 42, sk.resolved ? 38 : 16, 22, 225);
                    SDL_RenderFillRect(renderer, &banner);
                    SDL_SetRenderDrawColor(renderer, sk.resolved ? 90 : 255, sk.resolved ? 220 : 95, 70, 255);
                    SDL_RenderRect(renderer, &banner);
                    std::string line1 = "[遭遇战] " + sk.title + " | 波次 " +
                                        std::to_string(sk.current_wave) + "/" + std::to_string(sk.max_waves);
                    std::string line2 = sk.resolved
                        ? ("已结算：" + sk.victor_summary)
                        : ("激战中 | 回合 " + std::to_string(sk.turns_elapsed) +
                           " | 战利品 " + std::to_string(state.loot.ground_drops.size()));
                    FontRenderer::draw_text(renderer, fit_text_width(line1, bw - 20.0f, 1.18f), banner.x + 10.0f, banner.y + 7.0f, 1.18f, {255, 220, 90, 255});
                    FontRenderer::draw_text(renderer, fit_text_width(line2, bw - 20.0f, 1.08f), banner.x + 10.0f, banner.y + 27.0f, 1.08f, {220, 235, 245, 255});
                    break;
                }
            }
        }

        render_bottom_hotbar(renderer, vp, reg, state, kalam, quick_ben);

        // 2. 右侧瘦身全中文 HUD 面板（独立背景与剪裁区）
        float panel_left = vp.map_panel_width();
        float hud_x = vp.hud_x();
        float hud_w = vp.hud_width();
        int clip_x = static_cast<int>(panel_left);
        SDL_Rect hud_clip{clip_x, 0, std::max(1, vp.width - clip_x), std::max(1, vp.height)};
        SDL_SetRenderClipRect(renderer, &hud_clip);

        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        SDL_FRect panel_bg{panel_left, 0.0f, static_cast<float>(vp.width) - panel_left, static_cast<float>(vp.height)};
        SDL_SetRenderDrawColor(renderer, 11, 15, 22, 246);
        SDL_RenderFillRect(renderer, &panel_bg);
        SDL_SetRenderDrawColor(renderer, 46, 72, 102, 225);
        SDL_RenderLine(renderer, panel_left, 0.0f, panel_left, static_cast<float>(vp.height));

        auto draw_pill = [&](const SDL_FRect& r, const std::string& label, SDL_Keycode key,
                             SDL_Color accent, bool active_state, int32_t payload = 0) {
            bool hov = !vp.has_blocking_modal() && vp.is_hovered(r);
            if (hov) {
                SDL_SetRenderDrawColor(renderer, 36, 54, 80, 248);
            } else if (active_state) {
                SDL_SetRenderDrawColor(renderer, 20, 32, 48, 242);
            } else {
                SDL_SetRenderDrawColor(renderer, 16, 20, 28, 235);
            }
            SDL_RenderFillRect(renderer, &r);
            if (hov) {
                SDL_SetRenderDrawColor(renderer, 255, 230, 125, 255);
            } else {
                SDL_SetRenderDrawColor(renderer, accent.r, accent.g, accent.b, active_state ? 210 : 120);
            }
            SDL_RenderRect(renderer, &r);
            FontRenderer::draw_text(renderer, fit_text_width(label, r.w - 8.0f, 1.05f),
                                    r.x + 5.0f, r.y + 4.0f, 1.05f, active_state ? accent : SDL_Color{150, 160, 175, 255});
            vp.ui_buttons.push_back(UiHitBox{r.x, r.y, r.w, r.h, static_cast<uint32_t>(key), payload});
        };

        float y = 14.0f;

        // 顶部标题 + [F1] 帮助按钮
        float help_w = 78.0f;
        FontRenderer::draw_text(renderer, fit_text_width("达鲁基斯坦 · 蓝火之城", hud_w - help_w - 8.0f, 1.65f),
                                hud_x, y, 1.65f, {240, 210, 125, 255});
        draw_pill(SDL_FRect{hud_x + hud_w - help_w, y, help_w, 22.0f}, "[F1] 帮助", SDLK_F1, {155, 225, 255, 255}, true);
        y += 28.0f;

        // 主线任务卡片 + 当前区块徽标
        SDL_FRect quest_bg{hud_x, y, hud_w, 44.0f};
        SDL_SetRenderDrawColor(renderer, 18, 26, 40, 250);
        SDL_RenderFillRect(renderer, &quest_bg);
        SDL_SetRenderDrawColor(renderer, 0, 185, 255, 235);
        SDL_RenderRect(renderer, &quest_bg);

        std::string sec_short = vp.world ? vp.world->active_sector().name() : "凤凰客栈城区";
        std::string act_title = "主线 · " + StorylineSystem::get_act_title(state);
        FontRenderer::draw_text(renderer, fit_text_width(act_title, hud_w - 16.0f, 1.25f), hud_x + 8.0f, y + 5.0f, 1.25f, {0, 229, 255, 255});
        std::string obj_text = "目标：" + StorylineSystem::get_current_objective(state);
        FontRenderer::draw_text(renderer, fit_text_width(obj_text, hud_w - 16.0f, 1.1f), hud_x + 8.0f, y + 24.0f, 1.1f, {225, 232, 240, 255});
        y += 50.0f;

        // 区块 + 视角 + 支线单行摘要
        std::string world_line = "区块：" + sec_short + "  |  视角：" + NarrativeSystem::pov_short_label(state.narrative.active_pov);
        FontRenderer::draw_text(renderer, fit_text_width(world_line, hud_w, 1.12f), hud_x, y, 1.12f, {255, 212, 132, 255});
        y += 17.0f;

        // 紧凑状态胶囊行（1 行 4 枚可点击胶囊）
        constexpr float pill_gap = 4.0f;
        float pill_w = (hud_w - pill_gap * 3.0f) / 4.0f;
        draw_pill(SDL_FRect{hud_x, y, pill_w, 21.0f},
                  std::string("层:") + elevation_cn(vp.view_elevation), SDLK_TAB, {110, 230, 255, 255}, true);
        draw_pill(SDL_FRect{hud_x + (pill_w + pill_gap) * 1.0f, y, pill_w, 21.0f},
                  vp.fog_enabled ? "迷雾:开" : "迷雾:透视", SDLK_F,
                  vp.fog_enabled ? SDL_Color{120, 245, 160, 255} : SDL_Color{255, 195, 85, 255}, vp.fog_enabled);
        draw_pill(SDL_FRect{hud_x + (pill_w + pill_gap) * 2.0f, y, pill_w, 21.0f},
                  vp.show_enemy_intel ? "敌视野:开" : "敌视野:关", SDLK_F4, {255, 198, 95, 255}, vp.show_enemy_intel);
        draw_pill(SDL_FRect{hud_x + (pill_w + pill_gap) * 3.0f, y, pill_w, 21.0f},
                  state.audio.muted ? "音频:静音" : "音频:开", SDLK_V, {140, 215, 255, 255}, !state.audio.muted);
        y += 27.0f;

        // 声望 + 支线紧凑行
        if (kalam != NULL_ENTITY && reg.has<FactionReputationComponent>(kalam)) {
            const auto& rep = reg.get<FactionReputationComponent>(kalam);
            std::string rep_str = "声望 凤凰:" + std::to_string(rep.get(Faction::PhoenixInnCircle)) +
                                  " 行会:" + std::to_string(rep.get(Faction::CityAssassinsGuild)) +
                                  " 爪牙:" + std::to_string(rep.get(Faction::ImperialClaw));
            FontRenderer::draw_text(renderer, fit_text_width(rep_str, hud_w, 1.12f), hud_x, y, 1.12f, {195, 228, 178, 255});
            y += 16.0f;
        }
        FontRenderer::draw_text(renderer, fit_text_width(SideQuestSystem::get_active_quest_summary(state), hud_w, 1.08f),
                                hud_x, y, 1.08f, {245, 218, 130, 255});
        y += 17.0f;

        // 阿扎斯觉醒条 + 实时瓦斯/蓝火危险徽标
        int32_t alert_int = static_cast<int32_t>(std::clamp(state.warren.azath_house_alertness, 0.0f, 100.0f));
        std::string azath_lbl = "阿扎斯觉醒 " + std::to_string(alert_int) + "%";
        if (!state.hazards.active_gas_clouds.empty()) {
            azath_lbl += "  |  瓦斯:" + std::to_string(state.hazards.active_gas_clouds.size());
        }
        if (!state.hazards.active_fires.empty()) {
            azath_lbl += " 蓝火:" + std::to_string(state.hazards.active_fires.size());
        }
        bool has_hazard = !state.hazards.active_gas_clouds.empty() || !state.hazards.active_fires.empty();
        FontRenderer::draw_text(renderer, fit_text_width(azath_lbl, hud_w, 1.12f), hud_x, y, 1.12f,
                                has_hazard ? SDL_Color{255, 110, 95, 255} : SDL_Color{215, 115, 115, 255});
        y += 15.0f;

        SDL_FRect bar_bg{hud_x, y, hud_w, 8.0f};
        SDL_SetRenderDrawColor(renderer, 36, 38, 46, 255);
        SDL_RenderFillRect(renderer, &bar_bg);
        float alert_pct = std::clamp(state.warren.azath_house_alertness / 100.0f, 0.0f, 1.0f);
        SDL_FRect bar_fg{hud_x, y, hud_w * alert_pct, 8.0f};
        SDL_SetRenderDrawColor(renderer, 225, 48, 48, 255);
        SDL_RenderFillRect(renderer, &bar_fg);
        y += 14.0f;

        // 精简命理塔罗条（单行可点击抽牌）
        const auto& card = state.deck.active_card;
        SDL_FRect tarot_r{hud_x, y, hud_w, 24.0f};
        bool tarot_hov = !vp.has_blocking_modal() && vp.is_hovered(tarot_r);
        SDL_SetRenderDrawColor(renderer, tarot_hov ? 48 : 30, tarot_hov ? 40 : 26, tarot_hov ? 26 : 18, 245);
        SDL_RenderFillRect(renderer, &tarot_r);
        SDL_SetRenderDrawColor(renderer, tarot_hov ? 255 : 210, tarot_hov ? 225 : 162, tarot_hov ? 95 : 42, 245);
        SDL_RenderRect(renderer, &tarot_r);
        std::string tarot_line = "塔罗[4] " + card.title + " · 法x" + std::to_string(card.warren_power_mult).substr(0, 3) +
                                 " 潜x" + std::to_string(card.stealth_mult).substr(0, 3);
        FontRenderer::draw_text(renderer, fit_text_width(tarot_line, hud_w - 12.0f, 1.08f), hud_x + 6.0f, y + 5.0f, 1.08f, {255, 218, 92, 255});
        vp.ui_buttons.push_back(UiHitBox{tarot_r.x, tarot_r.y, tarot_r.w, tarot_r.h, static_cast<uint32_t>(SDLK_4), 0});
        y += 29.0f;

        // 上下文交互提示横条（仅当靠近 NPC 或传送门时出现，可点击触发）
        Entity ctrl = SquadTacticsSystem::get_active_member(state, reg);
        if (ctrl == NULL_ENTITY || !reg.has<ActorComponent>(ctrl) || !reg.get<ActorComponent>(ctrl).is_alive) {
            ctrl = kalam;
        }
        if (ctrl != NULL_ENTITY) {
            Entity nearby = InteractionSystem::find_nearby_interactable(ctrl, reg, 2, &state);
            if (nearby != NULL_ENTITY && reg.has<ActorComponent>(nearby)) {
                SDL_FRect talk_r{hud_x, y, hud_w, 22.0f};
                draw_pill(talk_r, ">>> [E] 与 " + reg.get<ActorComponent>(nearby).name + " 交谈", SDLK_E, {255, 224, 72, 255}, true);
                y += 26.0f;
            }
            if (vp.world && reg.has<PositionComponent>(ctrl)) {
                const auto& cp = reg.get<PositionComponent>(ctrl);
                if (const auto* portal = vp.world->find_nearby_portal(cp.coord, cp.elevation, 1)) {
                    SDL_FRect port_r{hud_x, y, hud_w, 22.0f};
                    draw_pill(port_r, ">>> [P] 传送门：" + portal->portal_name, SDLK_P, {65, 245, 220, 255}, true);
                    y += 26.0f;
                }
            }
        }

        // 中段：焚桥者小队血条卡片（点击卡片可直接切换主控成员）
        auto draw_squad_card = [&](Entity e, const char* name_cn, SquadMemberSlot slot, int32_t slot_payload, SDL_Color accent) {
            if (e == NULL_ENTITY || !reg.has<ActorComponent>(e) || !reg.has<PositionComponent>(e)) return;
            const auto& a = reg.get<ActorComponent>(e);
            const auto& p = reg.get<PositionComponent>(e);
            bool active = (state.squad.active_slot == slot);

            SDL_FRect cr{hud_x, y, hud_w, 25.0f};
            bool hov = !vp.has_blocking_modal() && vp.is_hovered(cr);
            SDL_SetRenderDrawColor(renderer,
                                   active ? 26 : (hov ? 24 : 16),
                                   active ? 38 : (hov ? 34 : 22),
                                   active ? 54 : (hov ? 48 : 32), 245);
            SDL_RenderFillRect(renderer, &cr);
            if (active) {
                SDL_SetRenderDrawColor(renderer, accent.r, accent.g, accent.b, 255);
            } else if (hov) {
                SDL_SetRenderDrawColor(renderer, 255, 225, 115, 235);
            } else {
                SDL_SetRenderDrawColor(renderer, 58, 76, 98, 200);
            }
            SDL_RenderRect(renderer, &cr);

            std::string line = std::string(active ? "★ " : "  ") + name_cn + " [" + elevation_cn(p.elevation) + "] HP " +
                               std::to_string(a.hp) + "/" + std::to_string(a.max_hp);
            if (reg.has<TurnEnergyComponent>(e)) {
                int32_t ap_pct = std::max(0, reg.get<TurnEnergyComponent>(e).energy / 10);
                line += " AP:" + std::to_string(ap_pct) + "%";
            }
            if (reg.has<MoraleComponent>(e)) {
                const auto& mc = reg.get<MoraleComponent>(e);
                if (mc.panicked_turns > 0) {
                    line += " [恐慌!]";
                } else if (mc.morale < 65) {
                    line += " 士气:" + std::to_string(mc.morale);
                }
            }
            if (reg.has<StealthComponent>(e) && reg.get<StealthComponent>(e).in_stealth) {
                line += " 隐匿" + std::to_string(reg.get<StealthComponent>(e).stealth_turns);
            }
            if (reg.has<StatusEffectComponent>(e) && !reg.get<StatusEffectComponent>(e).effects.empty()) {
                line += " {" + reg.get<StatusEffectComponent>(e).summary_string() + "}";
            }
            FontRenderer::draw_text(renderer, fit_text_width(line, hud_w - 12.0f, 1.12f),
                                    cr.x + 6.0f, cr.y + 4.0f, 1.12f, a.is_alive ? accent : SDL_Color{120, 120, 128, 255});

            // 底部 3px 血条
            float hp_pct = (a.max_hp > 0) ? std::clamp(static_cast<float>(a.hp) / static_cast<float>(a.max_hp), 0.0f, 1.0f) : 0.0f;
            SDL_FRect hp_bg{cr.x + 4.0f, cr.y + cr.h - 5.0f, cr.w - 8.0f, 3.0f};
            SDL_SetRenderDrawColor(renderer, 35, 40, 50, 255);
            SDL_RenderFillRect(renderer, &hp_bg);
            SDL_FRect hp_fg{hp_bg.x, hp_bg.y, hp_bg.w * hp_pct, 3.0f};
            SDL_SetRenderDrawColor(renderer, accent.r, accent.g, accent.b, 235);
            SDL_RenderFillRect(renderer, &hp_fg);

            vp.ui_buttons.push_back(UiHitBox{cr.x, cr.y, cr.w, cr.h, static_cast<uint32_t>(SDLK_Y), slot_payload});
            y += 28.0f;
        };

        draw_squad_card(kalam, "卡拉姆", SquadMemberSlot::Kalam, 1, {95, 232, 120, 255});
        draw_squad_card(quick_ben, "快本", SquadMemberSlot::QuickBen, 2, {188, 138, 255, 255});
        if (state.squad.fiddler_entity != NULL_ENTITY) {
            draw_squad_card(state.squad.fiddler_entity, "费德勒", SquadMemberSlot::Fiddler, 3, {255, 192, 92, 255});
        }

        // 阵型 + 协同快捷条
        {
            float half_w = (hud_w - 4.0f) * 0.5f;
            draw_pill(SDL_FRect{hud_x, y, half_w, 21.0f},
                      "[T] " + SquadTacticsSystem::formation_to_name(state.squad.formation),
                      SDLK_T, {255, 220, 110, 255}, true);
            draw_pill(SDL_FRect{hud_x + half_w + 4.0f, y, half_w, 21.0f},
                      "[R] 掩护  |  [M] 布雷", SDLK_R, {185, 150, 255, 255}, true);
            y += 26.0f;
        }

        // 焦点敌情：仅显示锁定目标 & Boss 雷斯特（不再堆积冗长敌人列表）
        if (vp.selected_target != NULL_ENTITY && reg.has<ActorComponent>(vp.selected_target)) {
            const auto& ta = reg.get<ActorComponent>(vp.selected_target);
            if (ta.is_alive) {
                SDL_FRect tr{hud_x, y, hud_w, 24.0f};
                SDL_SetRenderDrawColor(renderer, 40, 16, 20, 240);
                SDL_RenderFillRect(renderer, &tr);
                SDL_SetRenderDrawColor(renderer, 255, 92, 92, 245);
                SDL_RenderRect(renderer, &tr);
                std::string t_str = "锁定 · " + ta.name + "  HP " + std::to_string(ta.hp) + "/" + std::to_string(ta.max_hp);
                FontRenderer::draw_text(renderer, fit_text_width(t_str, hud_w - 12.0f, 1.12f), tr.x + 6.0f, tr.y + 4.0f, 1.12f, {255, 130, 125, 255});
                float hp_pct = (ta.max_hp > 0) ? std::clamp(static_cast<float>(ta.hp) / static_cast<float>(ta.max_hp), 0.0f, 1.0f) : 0.0f;
                SDL_FRect thp{tr.x + 4.0f, tr.y + tr.h - 4.0f, (tr.w - 8.0f) * hp_pct, 2.5f};
                SDL_SetRenderDrawColor(renderer, 255, 85, 85, 240);
                SDL_RenderFillRect(renderer, &thp);
                y += 27.0f;
            }
        }

        Entity boss_ent = state.storyline.boss_raest_entity;
        if (boss_ent != NULL_ENTITY && reg.has<ActorComponent>(boss_ent) && reg.has<JaghutTyrantComponent>(boss_ent)) {
            const auto& boss_a = reg.get<ActorComponent>(boss_ent);
            const auto& boss_c = reg.get<JaghutTyrantComponent>(boss_ent);
            if (boss_a.is_alive) {
                SDL_FRect br{hud_x, y, hud_w, 24.0f};
                SDL_SetRenderDrawColor(renderer, 14, 30, 44, 242);
                SDL_RenderFillRect(renderer, &br);
                SDL_SetRenderDrawColor(renderer, 0, 225, 255, 250);
                SDL_RenderRect(renderer, &br);
                std::string b_str = "首领 · 雷斯特 P" + std::to_string(static_cast<int>(boss_c.phase)) +
                                    "  HP " + std::to_string(boss_a.hp) + "/" + std::to_string(boss_a.max_hp) +
                                    " 冰甲" + std::to_string(boss_c.frost_armor);
                FontRenderer::draw_text(renderer, fit_text_width(b_str, hud_w - 12.0f, 1.1f), br.x + 6.0f, br.y + 4.0f, 1.1f, {110, 238, 255, 255});
                y += 27.0f;
            }
        }

        // 精简系统功能按钮区（2 行 × 4 列，带悬停高亮）
        struct QuickBtn { const char* label; SDL_Keycode key; SDL_Color col; };
        const QuickBtn btns[8] = {
            {"[I] 行囊",   SDLK_I,  {230, 224, 175, 255}},
            {"[C] 炼金",   SDLK_C,  {255, 170, 75, 255}},
            {"[J] 编年史", SDLK_J,  {255, 198, 232, 255}},
            {"[O] 视角",   SDLK_O,  {255, 215, 140, 255}},
            {"[N] 小地图", SDLK_N,  {115, 240, 185, 255}},
            {"[F3] 图集",  SDLK_F3, {135, 215, 255, 255}},
            {"[F5] 存档",  SDLK_F5, {148, 238, 152, 255}},
            {"[F9] 读档",  SDLK_F9, {225, 195, 130, 255}},
        };
        constexpr float btn_gap = 4.0f;
        constexpr float btn_h = 22.0f;
        float btn_w = std::max(54.0f, (hud_w - btn_gap * 3.0f) / 4.0f);
        for (size_t i = 0; i < std::size(btns); ++i) {
            float bx = hud_x + static_cast<float>(i % 4) * (btn_w + btn_gap);
            float by = y + static_cast<float>(i / 4) * (btn_h + btn_gap);
            draw_pill(SDL_FRect{bx, by, btn_w, btn_h}, btns[i].label, btns[i].key, btns[i].col, true);
        }
        y += 2.0f * (btn_h + btn_gap) + 6.0f;

        // 底段：分级着色战术日志
        FontRenderer::draw_text(renderer, "战术日志", hud_x, y, 1.2f, {155, 175, 198, 255});
        SDL_SetRenderDrawColor(renderer, 52, 74, 102, 180);
        SDL_RenderLine(renderer, hud_x + 62.0f, y + 7.0f, hud_x + hud_w, y + 7.0f);
        y += 18.0f;

        float avail_h = static_cast<float>(vp.height) - y - 10.0f;
        size_t max_lines = (avail_h > 14.0f) ? static_cast<size_t>(avail_h / 15.0f) : 0;
        size_t start_idx = (vp.logs.size() > max_lines) ? (vp.logs.size() - max_lines) : 0;
        for (size_t li = start_idx; li < vp.logs.size(); ++li) {
            std::string line = fit_text_width("· " + vp.logs[li], hud_w, 1.14f);
            FontRenderer::draw_text(renderer, line, hud_x, y, 1.14f, log_color(vp.logs[li]));
            y += 15.0f;
        }

        // 释放右侧 HUD 剪裁区，最后绘制地图区悬浮战术提示卡（确保置于最顶层）
        SDL_SetRenderClipRect(renderer, nullptr);
        render_hover_tooltip(renderer, vp, reg, map, state, kalam);
    }
};

} // namespace Malazan
