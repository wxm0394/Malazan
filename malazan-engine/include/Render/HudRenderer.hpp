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
#include <string>

namespace Malazan {

class HudRenderer {
public:
    static void render_hud(
        SDL_Renderer* renderer,
        ViewportState& vp,
        Registry& reg,
        const WorldState& state,
        Entity kalam,
        Entity quick_ben,
        Entity claw
    ) {
        float hud_x = 880.0f;
        float y = 30.0f;

        FontRenderer::draw_text(renderer, "DARUJHISTAN: CITY OF BLUE FIRE", hud_x, y, 2.2f, {230, 200, 120, 255});
        y += 34.0f;

        // 主线战役任务追踪指示
        SDL_FRect quest_bg{hud_x, y, 520.0f, 44.0f};
        SDL_SetRenderDrawColor(renderer, 20, 28, 42, 255);
        SDL_RenderFillRect(renderer, &quest_bg);
        SDL_SetRenderDrawColor(renderer, 0, 180, 255, 255);
        SDL_RenderRect(renderer, &quest_bg);

        std::string act_title = "[MAIN QUEST] " + StorylineSystem::get_act_title(state);
        FontRenderer::draw_text(renderer, act_title, hud_x + 8.0f, y + 6.0f, 1.45f, {0, 229, 255, 255});
        std::string obj_text = "OBJ: " + StorylineSystem::get_current_objective(state);
        FontRenderer::draw_text(renderer, obj_text, hud_x + 8.0f, y + 24.0f, 1.2f, {220, 220, 220, 255});
        y += 48.0f;

        // 当前群像视角与原著编年史状态 (Phase 8)
        std::string pov_str = "[O] 视角: " + NarrativeSystem::pov_name(state.narrative.active_pov)
                            + " | [J] 编年史: " + std::to_string(state.narrative.chronicle.size());
        FontRenderer::draw_text(renderer, pov_str, hud_x, y, 1.25f, {255, 195, 235, 255});
        y += 17.0f;

        // 跨区块支线追踪与音频 BGM 状态
        FontRenderer::draw_text(renderer, SideQuestSystem::get_active_quest_summary(state), hud_x, y, 1.3f, {255, 225, 130, 255});
        y += 17.0f;
        std::string bgm_str = std::string("[V] BGM: ") + AudioSystem::bgm_track_name(state.audio.current_bgm)
                            + (state.audio.muted ? " (MUTED)" : " (ON)");
        FontRenderer::draw_text(renderer, bgm_str, hud_x, y, 1.25f, state.audio.muted ? SDL_Color{150, 150, 150, 255} : SDL_Color{130, 220, 255, 255});
        y += 18.0f;

        // 阵营声望矩阵显示
        if (kalam != NULL_ENTITY && reg.has<FactionReputationComponent>(kalam)) {
            auto& rep = reg.get<FactionReputationComponent>(kalam);
            std::string rep_str = "[REP] PHOENIX: " + std::to_string(rep.get(Faction::PhoenixInnCircle))
                                + " | GUILD: " + std::to_string(rep.get(Faction::CityAssassinsGuild))
                                + " | CLAW: " + std::to_string(rep.get(Faction::ImperialClaw));
            FontRenderer::draw_text(renderer, rep_str, hud_x, y, 1.4f, {200, 230, 180, 255});
            y += 20.0f;
        }

        // 附近 NPC 交互提示
        if (kalam != NULL_ENTITY) {
            Entity nearby = InteractionSystem::find_nearby_interactable(kalam, reg, 2, &state);
            if (nearby != NULL_ENTITY && reg.has<ActorComponent>(nearby)) {
                std::string talk_prompt = ">>> [E] TALK TO: " + reg.get<ActorComponent>(nearby).name;
                FontRenderer::draw_text(renderer, talk_prompt, hud_x, y, 1.45f, {255, 220, 0, 255});
                y += 20.0f;
            }
        }

        // 当前大世界区块与附近传送门提示
        if (vp.world) {
            std::string sec_str = "[区块] " + vp.world->active_sector().name();
            FontRenderer::draw_text(renderer, sec_str, hud_x, y, 1.4f, {255, 210, 120, 255});
            y += 18.0f;
            if (kalam != NULL_ENTITY && reg.has<PositionComponent>(kalam)) {
                const auto& kp = reg.get<PositionComponent>(kalam);
                if (const auto* portal = vp.world->find_nearby_portal(kp.coord, kp.elevation, 1)) {
                    std::string p_str = ">>> [P] 传送门: " + portal->portal_name;
                    FontRenderer::draw_text(renderer, p_str, hud_x, y, 1.4f, {0, 255, 220, 255});
                    y += 18.0f;
                }
            }
        }

        // 当前高程与迷雾模式指示
        std::string layer_str;
        if (vp.view_elevation == ElevationLevel::Rooftop) {
            layer_str = "[TAB] VIEW: ROOFTOP (SLATE & ALLEYS)";
        } else if (vp.view_elevation == ElevationLevel::Underground) {
            layer_str = "[TAB] VIEW: UNDERGROUND (CATACOMBS & GAS MAINS)";
        } else {
            layer_str = "[TAB] VIEW: STREET (COBBLESTONES & LAMPS)";
        }
        FontRenderer::draw_text(renderer, layer_str, hud_x, y, 1.5f, {0, 229, 255, 255});
        y += 18.0f;

        std::string fow_str = vp.fog_enabled ? "[F] FOG OF WAR: ENABLED" : "[F] FOG OF WAR: OMNISCIENT";
        FontRenderer::draw_text(renderer, fow_str, hud_x, y, 1.4f, vp.fog_enabled ? SDL_Color{120, 255, 150, 255} : SDL_Color{255, 180, 50, 255});
        y += 20.0f;

        // 易爆高压瓦斯云警报指示
        if (!state.hazards.active_gas_clouds.empty()) {
            std::string gas_str = "WARNING: " + std::to_string(state.hazards.active_gas_clouds.size()) + " GAS CLOUDS (HIGH EXPLOSIVE!)";
            FontRenderer::draw_text(renderer, gas_str, hud_x, y, 1.35f, {255, 70, 70, 255});
            y += 18.0f;
        }

        // 全局阿扎斯之屋威胁槽
        FontRenderer::draw_text(renderer, "AZATH HOUSE AWAKENING GAUGE:", hud_x, y, 1.5f, {200, 80, 80, 255});
        y += 18.0f;

        SDL_FRect bar_bg{hud_x, y, 520.0f, 12.0f};
        SDL_SetRenderDrawColor(renderer, 40, 40, 40, 255);
        SDL_RenderFillRect(renderer, &bar_bg);

        float alert_pct = std::clamp(state.warren.azath_house_alertness / 100.0f, 0.0f, 1.0f);
        SDL_FRect bar_fg{hud_x, y, 520.0f * alert_pct, 12.0f};
        SDL_SetRenderDrawColor(renderer, 220, 30, 30, 255);
        SDL_RenderFillRect(renderer, &bar_fg);
        y += 22.0f;

        // 龙之塔罗命理卡片
        const auto& card = state.deck.active_card;
        SDL_FRect tarot_bg{hud_x, y, 520.0f, 38.0f};
        SDL_SetRenderDrawColor(renderer, 32, 28, 20, 255);
        SDL_RenderFillRect(renderer, &tarot_bg);
        SDL_SetRenderDrawColor(renderer, 218, 165, 32, 255);
        SDL_RenderRect(renderer, &tarot_bg);

        std::string card_hdr = "[FATE CARD] " + card.title + " (" + card.patron_name + ")";
        FontRenderer::draw_text(renderer, card_hdr, hud_x + 8.0f, y + 4.0f, 1.35f, {255, 215, 0, 255});
        std::string card_fx = "FX: SPELL x" + std::to_string(card.warren_power_mult).substr(0, 3)
                              + " | STEALTH x" + std::to_string(card.stealth_mult).substr(0, 3)
                              + " | BACKFIRE x" + std::to_string(card.backfire_mult).substr(0, 3);
        FontRenderer::draw_text(renderer, card_fx, hud_x + 8.0f, y + 20.0f, 1.15f, {200, 200, 180, 255});
        y += 44.0f;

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
            if (reg.has<StatusEffectComponent>(e) && !reg.get<StatusEffectComponent>(e).effects.empty()) {
                status += " {" + reg.get<StatusEffectComponent>(e).summary_string() + "}";
            }
            FontRenderer::draw_text(renderer, status, hud_x, y, 1.45f, color);
            y += 18.0f;
        };

        std::string k_lbl = (state.squad.active_slot == SquadMemberSlot::Kalam) ? "[*K] KALAM MEKHAR" : "[K] KALAM MEKHAR";
        std::string q_lbl = (state.squad.active_slot == SquadMemberSlot::QuickBen) ? "[*Q] QUICK BEN" : "[Q] QUICK BEN";
        std::string f_lbl = (state.squad.active_slot == SquadMemberSlot::Fiddler) ? "[*F] FIDDLER (SAPPER)" : "[F] FIDDLER (SAPPER)";
        draw_actor_stat(kalam, k_lbl, {80, 220, 100, 255});
        draw_actor_stat(quick_ben, q_lbl, {180, 120, 255, 255});
        if (state.squad.fiddler_entity != NULL_ENTITY) {
            draw_actor_stat(state.squad.fiddler_entity, f_lbl, {255, 185, 80, 255});
        }
        std::string syn_str = "[Y] 切人 | [K] 合击:" + std::to_string(state.squad.combo_gauge) + " | [H] 警戒:" + std::to_string(state.tactics.active_overwatches.size()) + " | [T] " + SquadTacticsSystem::formation_to_name(state.squad.formation) + " | [L] 狙击";
        FontRenderer::draw_text(renderer, syn_str, hud_x, y, 1.35f, {255, 220, 100, 255});
        y += 18.0f;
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
            FontRenderer::draw_text(renderer, boss_str, hud_x, y, 1.45f, {0, 229, 255, 255});
            y += 18.0f;
        }

        y += 6.0f;

        // 锁定目标状态栏 (Phase 7 鼠标选目标)
        if (vp.selected_target != NULL_ENTITY && reg.has<ActorComponent>(vp.selected_target)) {
            const auto& ta = reg.get<ActorComponent>(vp.selected_target);
            if (ta.is_alive) {
                std::string t_str = "[TARGET] " + ta.name + " | HP: " + std::to_string(ta.hp) + "/" + std::to_string(ta.max_hp);
                FontRenderer::draw_text(renderer, t_str, hud_x, y, 1.35f, {255, 110, 110, 255});
                y += 18.0f;
            }
        }

        // 达鲁吉斯坦阵营遭遇战实时波次横幅 (Phase 12)
        {
            SectorId cur_sec = vp.world ? vp.world->active_sector_id() : SectorId::PhoenixInnQuarter;
            for (const auto& sk : state.skirmishes.skirmishes) {
                if (sk.sector == cur_sec && sk.started) {
                    SDL_FRect banner{360.0f, 14.0f, 460.0f, 52.0f};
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
                    FontRenderer::draw_text(renderer, line1, banner.x + 12.0f, banner.y + 8.0f, 1.25f, {255, 220, 90, 255});
                    FontRenderer::draw_text(renderer, line2, banner.x + 12.0f, banner.y + 28.0f, 1.15f, {220, 235, 245, 255});
                    break;
                }
            }
        }

                // 可点击快捷战术按钮栏 (Phase 7 鼠标/键盘双模操作)
        FontRenderer::draw_text(renderer, "TACTICAL ACTIONS (CLICK OR HOTKEY):", hud_x, y, 1.4f, {255, 255, 255, 255});
        y += 18.0f;
        struct QuickBtn { const char* label; SDL_Keycode key; SDL_Color col; };
        const QuickBtn btns[] = {
            {"[TAB] 层级", SDLK_TAB,   {120, 225, 255, 255}},
            {"[P] 传送门", SDLK_P,     {255, 215, 80, 255}},
            {"[I] 行囊",   SDLK_I,     {220, 220, 180, 255}},
            {"[C] 炼金",   SDLK_C,     {255, 165, 60, 255}},
            {"[M] 布雷",   SDLK_M,     {255, 120, 90, 255}},
            {"[R] 协同",   SDLK_R,     {190, 140, 255, 255}},
            {"[E] 对话",   SDLK_E,     {255, 230, 100, 255}},
            {"[N] 小地图", SDLK_N,     {110, 240, 180, 255}},
            {"[V] 静音",   SDLK_V,     {140, 210, 255, 255}},
            {"[F5] 存档",  SDLK_F5,    {150, 235, 150, 255}},
            {"[J] 编年史", SDLK_J,     {255, 200, 235, 255}},
            {"[O] 切视角", SDLK_O,     {255, 215, 140, 255}},
        };
        constexpr float btn_w = 126.0f;
        constexpr float btn_h = 22.0f;
        constexpr float btn_gap = 4.0f;
        for (size_t i = 0; i < std::size(btns); ++i) {
            float bx = hud_x + static_cast<float>(i % 4) * (btn_w + btn_gap);
            float by = y + static_cast<float>(i / 4) * (btn_h + btn_gap);
            SDL_FRect br{bx, by, btn_w, btn_h};
            SDL_SetRenderDrawColor(renderer, 22, 30, 44, 240);
            SDL_RenderFillRect(renderer, &br);
            SDL_SetRenderDrawColor(renderer, 75, 105, 140, 255);
            SDL_RenderRect(renderer, &br);
            FontRenderer::draw_text(renderer, btns[i].label, bx + 6.0f, by + 4.0f, 1.15f, btns[i].col);
            vp.ui_buttons.push_back(UiHitBox{bx, by, btn_w, btn_h, static_cast<uint32_t>(btns[i].key), 0});
        }
        y += 3.0f * (btn_h + btn_gap) + 6.0f;
        FontRenderer::draw_text(renderer, "LMB: PATH/ATTACK/UI | RMB: CLEAR | [1~8] SKILLS | [F] FOG", hud_x, y, 1.15f, {165, 180, 200, 255});
        y += 18.0f;

        // 战术战斗实时滚动日志
        FontRenderer::draw_text(renderer, "--- TACTICAL COMBAT LOG ---", hud_x, y, 1.5f, {140, 140, 140, 255});
        y += 18.0f;

        for (const auto& log : vp.logs) {
            FontRenderer::draw_text(renderer, "> " + log, hud_x, y, 1.3f, {220, 220, 220, 255});
            y += 14.0f;
        }
    }
};

} // namespace Malazan
