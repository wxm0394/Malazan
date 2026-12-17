#pragma once
#include <SDL3/SDL.h>
#include "Core/ECS.hpp"
#include "Core/Types.hpp"
#include "Core/WorldState.hpp"
#include "Components/Components.hpp"
#include "Components/BossComponent.hpp"
#include "Components/StatusEffectComponent.hpp"
#include "Components/FactionReputationComponent.hpp"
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

    // 4 步交互式新手引导悬浮横幅（左上角地图区，不遮挡右侧 HUD 与左下小地图）
    static void render_tutorial_banner(SDL_Renderer* renderer, ViewportState& vp) {
        if (vp.show_title_screen || !vp.show_tutorial || vp.tutorial_step >= 4) return;

        float map_w = vp.map_panel_width();
        float bw = std::clamp(map_w - 32.0f, 280.0f, 430.0f);
        float bh = 78.0f;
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
            hdr = "[新手引导 1/4] 屋脊潜行与移动";
            body1 = "用 [W/A/S/D] 或左键点击地图格移动卡拉姆，";
            body2 = "按 [TAB] 可切换屋顶 / 街面 / 地下层视角。";
        } else if (vp.tutorial_step == 1) {
            hdr = "[新手引导 2/4] 隐匿伏击与沃伦法术";
            body1 = "按 [3] 屋顶飞扑伏击帝国爪牙，或按 [1]";
            body2 = "打开快本沃伦法术栏，左键点敌亦可近战突袭。";
        } else if (vp.tutorial_step == 2) {
            hdr = "[新手引导 3/4] 同盟对话与情报";
            body1 = "靠近克罗库斯或克鲁普（2 格内）按 [E] 对话，";
            body2 = "或直接左键点击附近友方 NPC 推进剧情。";
        } else {
            hdr = "[新手引导 4/4] 跨区传送与随时查阅";
            body1 = "前往金色光柱按 [P] 穿梭五大区块；";
            body2 = "随时按 [F1] 查看完整操作与机制说明。";
        }

        FontRenderer::draw_text(renderer, fit_text_width(hdr, bw - 92.0f, 1.3f), bx + 10.0f, by + 8.0f, 1.3f, {255, 220, 95, 255});
        FontRenderer::draw_text(renderer, fit_text_width(body1, bw - 20.0f, 1.15f), bx + 10.0f, by + 30.0f, 1.15f, {225, 235, 245, 255});
        FontRenderer::draw_text(renderer, fit_text_width(body2, bw - 20.0f, 1.15f), bx + 10.0f, by + 50.0f, 1.15f, {175, 215, 240, 255});

        // 右上角可点击跳过按钮
        SDL_FRect skip_r{bx + bw - 82.0f, by + 6.0f, 74.0f, 20.0f};
        SDL_SetRenderDrawColor(renderer, 30, 42, 62, 235);
        SDL_RenderFillRect(renderer, &skip_r);
        SDL_SetRenderDrawColor(renderer, 120, 150, 190, 235);
        SDL_RenderRect(renderer, &skip_r);
        FontRenderer::draw_text(renderer, "[F2] 跳过", skip_r.x + 6.0f, skip_r.y + 3.0f, 1.05f, {200, 215, 235, 255});
        vp.ui_buttons.push_back(UiHitBox{skip_r.x, skip_r.y, skip_r.w, skip_r.h, static_cast<uint32_t>(SDLK_F2), 0});
    }

    static void render_hud(
        SDL_Renderer* renderer,
        ViewportState& vp,
        Registry& reg,
        const WorldState& state,
        Entity kalam,
        Entity quick_ben,
        Entity claw
    ) {
        // 先在左侧地图区绘制新手引导与遭遇战横幅（不受右侧 HUD 剪裁）
        render_tutorial_banner(renderer, vp);

        {
            SectorId cur_sec = vp.world ? vp.world->active_sector_id() : SectorId::PhoenixInnQuarter;
            for (const auto& sk : state.skirmishes.skirmishes) {
                if (sk.sector == cur_sec && sk.started) {
                    float map_w = vp.map_panel_width();
                    float bw = std::clamp(map_w - 32.0f, 260.0f, 430.0f);
                    float bx = 16.0f;
                    float by = (vp.show_tutorial && vp.tutorial_step < 4) ? 100.0f : 14.0f;
                    SDL_FRect banner{bx, by, bw, 52.0f};
                    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
                    SDL_SetRenderDrawColor(renderer, sk.resolved ? 18 : 42, sk.resolved ? 38 : 16, 22, 225);
                    SDL_RenderFillRect(renderer, &banner);
                    SDL_SetRenderDrawColor(renderer, sk.resolved ? 90 : 255, sk.resolved ? 220 : 95, 70, 255);
                    SDL_RenderRect(renderer, &banner);
                    std::string line1 = "[遭遇战] " + sk.title + " | 波次 " +
                                        std::to_string(sk.current_wave) + "/" + std::to_string(sk.max_waves);
                    std::string line2 = sk.resolved
                        ? ("已结算: " + sk.victor_summary)
                        : ("激战中 | 回合 " + std::to_string(sk.turns_elapsed) +
                           " | 地面战利品: " + std::to_string(state.loot.ground_drops.size()));
                    FontRenderer::draw_text(renderer, fit_text_width(line1, bw - 20.0f, 1.2f), banner.x + 10.0f, banner.y + 8.0f, 1.2f, {255, 220, 90, 255});
                    FontRenderer::draw_text(renderer, fit_text_width(line2, bw - 20.0f, 1.1f), banner.x + 10.0f, banner.y + 28.0f, 1.1f, {220, 235, 245, 255});
                    break;
                }
            }
        }

        // 右侧 HUD 独立面板背景与剪裁区，彻底消除文字越界与地图重叠
        float panel_left = vp.map_panel_width();
        float hud_x = vp.hud_x();
        float hud_w = vp.hud_width();
        int clip_x = static_cast<int>(panel_left);
        SDL_Rect hud_clip{clip_x, 0, std::max(1, vp.width - clip_x), std::max(1, vp.height)};
        SDL_SetRenderClipRect(renderer, &hud_clip);

        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        SDL_FRect panel_bg{panel_left, 0.0f, static_cast<float>(vp.width) - panel_left, static_cast<float>(vp.height)};
        SDL_SetRenderDrawColor(renderer, 11, 15, 22, 245);
        SDL_RenderFillRect(renderer, &panel_bg);
        SDL_SetRenderDrawColor(renderer, 46, 68, 96, 220);
        SDL_RenderLine(renderer, panel_left, 0.0f, panel_left, static_cast<float>(vp.height));

        float y = 18.0f;

        // 标题 + 右上角 [F1] 帮助按钮
        float help_w = 78.0f;
        FontRenderer::draw_text(renderer, fit_text_width("DARUJHISTAN: CITY OF BLUE FIRE", hud_w - help_w - 8.0f, 1.85f),
                                hud_x, y, 1.85f, {235, 205, 125, 255});
        SDL_FRect help_r{hud_x + hud_w - help_w, y - 2.0f, help_w, 22.0f};
        SDL_SetRenderDrawColor(renderer, 26, 38, 56, 240);
        SDL_RenderFillRect(renderer, &help_r);
        SDL_SetRenderDrawColor(renderer, 100, 170, 235, 255);
        SDL_RenderRect(renderer, &help_r);
        FontRenderer::draw_text(renderer, "[F1] 帮助", help_r.x + 8.0f, help_r.y + 4.0f, 1.1f, {160, 225, 255, 255});
        vp.ui_buttons.push_back(UiHitBox{help_r.x, help_r.y, help_r.w, help_r.h, static_cast<uint32_t>(SDLK_F1), 0});
        y += 30.0f;

        // 主线战役任务追踪指示
        SDL_FRect quest_bg{hud_x, y, hud_w, 42.0f};
        SDL_SetRenderDrawColor(renderer, 20, 28, 42, 255);
        SDL_RenderFillRect(renderer, &quest_bg);
        SDL_SetRenderDrawColor(renderer, 0, 180, 255, 255);
        SDL_RenderRect(renderer, &quest_bg);

        std::string act_title = "[MAIN QUEST] " + StorylineSystem::get_act_title(state);
        FontRenderer::draw_text(renderer, fit_text_width(act_title, hud_w - 16.0f, 1.35f), hud_x + 8.0f, y + 5.0f, 1.35f, {0, 229, 255, 255});
        std::string obj_text = "OBJ: " + StorylineSystem::get_current_objective(state);
        FontRenderer::draw_text(renderer, fit_text_width(obj_text, hud_w - 16.0f, 1.15f), hud_x + 8.0f, y + 23.0f, 1.15f, {220, 220, 220, 255});
        y += 47.0f;

        // 当前群像视角与原著编年史状态 (Phase 8)
        std::string pov_str = "[O] 视角: " + NarrativeSystem::pov_name(state.narrative.active_pov)
                            + " | [J] 编年史: " + std::to_string(state.narrative.chronicle.size());
        FontRenderer::draw_text(renderer, fit_text_width(pov_str, hud_w, 1.2f), hud_x, y, 1.2f, {255, 195, 235, 255});
        y += 16.0f;

        // 跨区块支线追踪与音频 BGM 状态
        FontRenderer::draw_text(renderer, fit_text_width(SideQuestSystem::get_active_quest_summary(state), hud_w, 1.2f),
                                hud_x, y, 1.2f, {255, 225, 130, 255});
        y += 16.0f;
        std::string bgm_str = std::string("[V] BGM: ") + AudioSystem::bgm_track_name(state.audio.current_bgm)
                            + (state.audio.muted ? " (MUTED)" : " (ON)");
        FontRenderer::draw_text(renderer, fit_text_width(bgm_str, hud_w, 1.2f), hud_x, y, 1.2f,
                                state.audio.muted ? SDL_Color{150, 150, 150, 255} : SDL_Color{130, 220, 255, 255});
        y += 17.0f;

        // 阵营声望矩阵显示
        if (kalam != NULL_ENTITY && reg.has<FactionReputationComponent>(kalam)) {
            auto& rep = reg.get<FactionReputationComponent>(kalam);
            std::string rep_str = "[REP] PHOENIX: " + std::to_string(rep.get(Faction::PhoenixInnCircle))
                                + " | GUILD: " + std::to_string(rep.get(Faction::CityAssassinsGuild))
                                + " | CLAW: " + std::to_string(rep.get(Faction::ImperialClaw));
            FontRenderer::draw_text(renderer, fit_text_width(rep_str, hud_w, 1.3f), hud_x, y, 1.3f, {200, 230, 180, 255});
            y += 18.0f;
        }

        // 附近 NPC 交互提示
        if (kalam != NULL_ENTITY) {
            Entity nearby = InteractionSystem::find_nearby_interactable(kalam, reg, 2, &state);
            if (nearby != NULL_ENTITY && reg.has<ActorComponent>(nearby)) {
                std::string talk_prompt = ">>> [E] TALK TO: " + reg.get<ActorComponent>(nearby).name;
                FontRenderer::draw_text(renderer, fit_text_width(talk_prompt, hud_w, 1.35f), hud_x, y, 1.35f, {255, 220, 0, 255});
                y += 18.0f;
            }
        }

        // 当前大世界区块与附近传送门提示
        if (vp.world) {
            std::string sec_str = "[区块] " + vp.world->active_sector().name();
            FontRenderer::draw_text(renderer, fit_text_width(sec_str, hud_w, 1.3f), hud_x, y, 1.3f, {255, 210, 120, 255});
            y += 17.0f;
            if (kalam != NULL_ENTITY && reg.has<PositionComponent>(kalam)) {
                const auto& kp = reg.get<PositionComponent>(kalam);
                if (const auto* portal = vp.world->find_nearby_portal(kp.coord, kp.elevation, 1)) {
                    std::string p_str = ">>> [P] 传送门: " + portal->portal_name;
                    FontRenderer::draw_text(renderer, fit_text_width(p_str, hud_w, 1.3f), hud_x, y, 1.3f, {0, 255, 220, 255});
                    y += 17.0f;
                }
            }
        }

        // 当前高程与迷雾模式指示
        std::string layer_str;
        if (vp.view_elevation == ElevationLevel::Rooftop) {
            layer_str = "[TAB] VIEW: ROOFTOP (SLATE & ALLEYS)";
        } else if (vp.view_elevation == ElevationLevel::Underground) {
            layer_str = "[TAB] VIEW: UNDERGROUND (CATACOMBS)";
        } else {
            layer_str = "[TAB] VIEW: STREET (COBBLESTONES)";
        }
        FontRenderer::draw_text(renderer, fit_text_width(layer_str, hud_w, 1.35f), hud_x, y, 1.35f, {0, 229, 255, 255});
        y += 17.0f;

        std::string fow_str = vp.fog_enabled ? "[F] FOG OF WAR: ENABLED" : "[F] FOG OF WAR: OMNISCIENT";
        FontRenderer::draw_text(renderer, fit_text_width(fow_str, hud_w, 1.3f), hud_x, y, 1.3f,
                                vp.fog_enabled ? SDL_Color{120, 255, 150, 255} : SDL_Color{255, 180, 50, 255});
        y += 18.0f;

        // 易爆高压瓦斯云警报指示
        if (!state.hazards.active_gas_clouds.empty()) {
            std::string gas_str = "WARNING: " + std::to_string(state.hazards.active_gas_clouds.size()) + " GAS CLOUDS (HIGH EXPLOSIVE!)";
            FontRenderer::draw_text(renderer, fit_text_width(gas_str, hud_w, 1.25f), hud_x, y, 1.25f, {255, 70, 70, 255});
            y += 17.0f;
        }

        // 全局阿扎斯之屋威胁槽
        FontRenderer::draw_text(renderer, fit_text_width("AZATH HOUSE AWAKENING GAUGE:", hud_w, 1.35f), hud_x, y, 1.35f, {200, 80, 80, 255});
        y += 16.0f;

        SDL_FRect bar_bg{hud_x, y, hud_w, 11.0f};
        SDL_SetRenderDrawColor(renderer, 40, 40, 40, 255);
        SDL_RenderFillRect(renderer, &bar_bg);

        float alert_pct = std::clamp(state.warren.azath_house_alertness / 100.0f, 0.0f, 1.0f);
        SDL_FRect bar_fg{hud_x, y, hud_w * alert_pct, 11.0f};
        SDL_SetRenderDrawColor(renderer, 220, 30, 30, 255);
        SDL_RenderFillRect(renderer, &bar_fg);
        y += 19.0f;

        // 龙之塔罗命理卡片
        const auto& card = state.deck.active_card;
        SDL_FRect tarot_bg{hud_x, y, hud_w, 36.0f};
        SDL_SetRenderDrawColor(renderer, 32, 28, 20, 255);
        SDL_RenderFillRect(renderer, &tarot_bg);
        SDL_SetRenderDrawColor(renderer, 218, 165, 32, 255);
        SDL_RenderRect(renderer, &tarot_bg);

        std::string card_hdr = "[FATE CARD] " + card.title + " (" + card.patron_name + ")";
        FontRenderer::draw_text(renderer, fit_text_width(card_hdr, hud_w - 16.0f, 1.25f), hud_x + 8.0f, y + 4.0f, 1.25f, {255, 215, 0, 255});
        std::string card_fx = "FX: SPELL x" + std::to_string(card.warren_power_mult).substr(0, 3)
                              + " | STEALTH x" + std::to_string(card.stealth_mult).substr(0, 3)
                              + " | BACKFIRE x" + std::to_string(card.backfire_mult).substr(0, 3);
        FontRenderer::draw_text(renderer, fit_text_width(card_fx, hud_w - 16.0f, 1.1f), hud_x + 8.0f, y + 19.0f, 1.1f, {200, 200, 180, 255});
        y += 42.0f;

        // 角色状态卡片
        auto draw_actor_stat = [&](Entity e, const std::string& title, SDL_Color color) {
            if (e == NULL_ENTITY || !reg.has<ActorComponent>(e) || !reg.has<PositionComponent>(e)) return;
            auto& a = reg.get<ActorComponent>(e);
            auto& p = reg.get<PositionComponent>(e);

            std::string elev_tag = "STREET";
            if (p.elevation == ElevationLevel::Rooftop) elev_tag = "ROOF";
            else if (p.elevation == ElevationLevel::Underground) elev_tag = "UNDER";

            std::string status = title + " - HP: " + std::to_string(a.hp) + "/" + std::to_string(a.max_hp)
                                 + " [" + elev_tag + "]";
            if (reg.has<StealthComponent>(e) && reg.get<StealthComponent>(e).in_stealth) {
                status += " [隐匿:" + std::to_string(reg.get<StealthComponent>(e).stealth_turns) + "T]";
            }
            if (reg.has<StatusEffectComponent>(e) && !reg.get<StatusEffectComponent>(e).effects.empty()) {
                status += " {" + reg.get<StatusEffectComponent>(e).summary_string() + "}";
            }
            FontRenderer::draw_text(renderer, fit_text_width(status, hud_w, 1.32f), hud_x, y, 1.32f, color);
            y += 17.0f;
        };

        std::string k_lbl = (state.squad.active_slot == SquadMemberSlot::Kalam) ? "[*K] KALAM MEKHAR" : "[K] KALAM MEKHAR";
        std::string q_lbl = (state.squad.active_slot == SquadMemberSlot::QuickBen) ? "[*Q] QUICK BEN" : "[Q] QUICK BEN";
        std::string f_lbl = (state.squad.active_slot == SquadMemberSlot::Fiddler) ? "[*F] FIDDLER (SAPPER)" : "[F] FIDDLER (SAPPER)";
        draw_actor_stat(kalam, k_lbl, {80, 220, 100, 255});
        draw_actor_stat(quick_ben, q_lbl, {180, 120, 255, 255});
        if (state.squad.fiddler_entity != NULL_ENTITY) {
            draw_actor_stat(state.squad.fiddler_entity, f_lbl, {255, 185, 80, 255});
        }
        std::string syn_str = "[Y] 切人 | [K] 合击:" + std::to_string(state.squad.combo_gauge) +
                              " | [H] 警戒:" + std::to_string(state.tactics.active_overwatches.size()) +
                              " | [T] " + SquadTacticsSystem::formation_to_name(state.squad.formation);
        FontRenderer::draw_text(renderer, fit_text_width(syn_str, hud_w, 1.25f), hud_x, y, 1.25f, {255, 220, 100, 255});
        y += 17.0f;
        draw_actor_stat(claw, "[C] IMPERIAL CLAW", {255, 100, 100, 255});

        for (auto [ent, actor, pos] : reg.view<ActorComponent, PositionComponent>()) {
            (void)pos;
            if (actor.faction == Faction::TlanImass) {
                draw_actor_stat(ent, "[T] T'LAN IMASS", {230, 220, 180, 255});
                break;
            }
        }

        Entity boss_ent = state.storyline.boss_raest_entity;
        if (boss_ent != NULL_ENTITY && reg.has<ActorComponent>(boss_ent) && reg.has<JaghutTyrantComponent>(boss_ent)) {
            auto& boss_a = reg.get<ActorComponent>(boss_ent);
            auto& boss_c = reg.get<JaghutTyrantComponent>(boss_ent);
            std::string boss_str = "[BOSS: RAEST P" + std::to_string(static_cast<int>(boss_c.phase)) + "] HP: "
                                   + std::to_string(boss_a.hp) + "/" + std::to_string(boss_a.max_hp)
                                   + " | FROST: " + std::to_string(boss_c.frost_armor);
            FontRenderer::draw_text(renderer, fit_text_width(boss_str, hud_w, 1.32f), hud_x, y, 1.32f, {0, 229, 255, 255});
            y += 17.0f;
        }

        y += 4.0f;

        // 锁定目标状态栏 (Phase 7 鼠标选目标)
        if (vp.selected_target != NULL_ENTITY && reg.has<ActorComponent>(vp.selected_target)) {
            const auto& ta = reg.get<ActorComponent>(vp.selected_target);
            if (ta.is_alive) {
                std::string t_str = "[TARGET] " + ta.name + " | HP: " + std::to_string(ta.hp) + "/" + std::to_string(ta.max_hp);
                FontRenderer::draw_text(renderer, fit_text_width(t_str, hud_w, 1.25f), hud_x, y, 1.25f, {255, 110, 110, 255});
                y += 17.0f;
            }
        }

        // 自适应 4 列可点击快捷战术按钮栏
        FontRenderer::draw_text(renderer, fit_text_width("TACTICAL ACTIONS (CLICK OR HOTKEY):", hud_w, 1.3f), hud_x, y, 1.3f, {255, 255, 255, 255});
        y += 17.0f;
        struct QuickBtn { const char* label; SDL_Keycode key; SDL_Color col; };
        const QuickBtn btns[] = {
            {"[TAB] 层级", SDLK_TAB, {120, 225, 255, 255}},
            {"[P] 传送门", SDLK_P,   {255, 215, 80, 255}},
            {"[I] 行囊",   SDLK_I,   {220, 220, 180, 255}},
            {"[C] 炼金",   SDLK_C,   {255, 165, 60, 255}},
            {"[M] 布雷",   SDLK_M,   {255, 120, 90, 255}},
            {"[R] 协同",   SDLK_R,   {190, 140, 255, 255}},
            {"[E] 对话",   SDLK_E,   {255, 230, 100, 255}},
            {"[N] 小地图", SDLK_N,   {110, 240, 180, 255}},
            {"[V] 静音",   SDLK_V,   {140, 210, 255, 255}},
            {"[F5] 存档",  SDLK_F5,  {150, 235, 150, 255}},
            {"[J] 编年史", SDLK_J,   {255, 200, 235, 255}},
            {"[O] 切视角", SDLK_O,   {255, 215, 140, 255}},
        };
        constexpr float btn_gap = 4.0f;
        constexpr float btn_h = 22.0f;
        float btn_w = std::max(54.0f, (hud_w - btn_gap * 3.0f) / 4.0f);
        for (size_t i = 0; i < std::size(btns); ++i) {
            float bx = hud_x + static_cast<float>(i % 4) * (btn_w + btn_gap);
            float by = y + static_cast<float>(i / 4) * (btn_h + btn_gap);
            SDL_FRect br{bx, by, btn_w, btn_h};
            SDL_SetRenderDrawColor(renderer, 22, 30, 44, 240);
            SDL_RenderFillRect(renderer, &br);
            SDL_SetRenderDrawColor(renderer, 75, 105, 140, 255);
            SDL_RenderRect(renderer, &br);
            FontRenderer::draw_text(renderer, fit_text_width(btns[i].label, btn_w - 8.0f, 1.1f), bx + 5.0f, by + 4.0f, 1.1f, btns[i].col);
            vp.ui_buttons.push_back(UiHitBox{bx, by, btn_w, btn_h, static_cast<uint32_t>(btns[i].key), 0});
        }
        y += 3.0f * (btn_h + btn_gap) + 6.0f;
        FontRenderer::draw_text(renderer, fit_text_width("LMB: PATH/ATK/UI | RMB: CLEAR | [1~8] SKILLS | [F1] HELP", hud_w, 1.1f),
                                hud_x, y, 1.1f, {165, 180, 200, 255});
        y += 17.0f;

        // 战术战斗实时滚动日志（根据剩余窗口高度自适应显示最新条目）
        FontRenderer::draw_text(renderer, "--- TACTICAL COMBAT LOG ---", hud_x, y, 1.35f, {140, 140, 140, 255});
        y += 17.0f;

        float avail_h = static_cast<float>(vp.height) - y - 10.0f;
        size_t max_lines = (avail_h > 14.0f) ? static_cast<size_t>(avail_h / 14.5f) : 0;
        size_t start_idx = (vp.logs.size() > max_lines) ? (vp.logs.size() - max_lines) : 0;
        for (size_t li = start_idx; li < vp.logs.size(); ++li) {
            std::string line = fit_text_width("> " + vp.logs[li], hud_w, 1.2f);
            FontRenderer::draw_text(renderer, line, hud_x, y, 1.2f, {220, 220, 220, 255});
            y += 14.5f;
        }

        // 释放 HUD 剪裁区
        SDL_SetRenderClipRect(renderer, nullptr);
    }
};

} // namespace Malazan
