#pragma once
#include <SDL3/SDL.h>
#include "Core/ECS.hpp"
#include "Core/Types.hpp"
#include "Components/Components.hpp"
#include "Components/InventoryComponent.hpp"
#include "Components/DragnipurComponent.hpp"
#include "Systems/MoranthCraftingSystem.hpp"
#include "Systems/WarrenSystem.hpp"
#include "Story/NarrativeSystem.hpp"
#include "Render/Font8x8.hpp"
#include "Core/AssetPaths.hpp"
#include "Core/SaveLoadSystem.hpp"
#include "Render/ViewportState.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <string>

namespace Malazan {

class ModalRenderer {
public:
    static void render_inventory_modal(SDL_Renderer* renderer, ViewportState& vp, Registry& reg, Entity kalam) {
        SDL_FRect overlay{120.0f, 80.0f, 680.0f, 640.0f};
        SDL_SetRenderDrawColor(renderer, 15, 20, 28, 240);
        SDL_RenderFillRect(renderer, &overlay);
        SDL_SetRenderDrawColor(renderer, 218, 165, 32, 255);
        SDL_RenderRect(renderer, &overlay);

        float px = 145.0f;
        float py = 110.0f;

        FontRenderer::draw_text(renderer, "=== BRIDGEBURNERS TACTICAL INVENTORY ===", px, py, 1.8f, {255, 215, 0, 255});
        py += 35.0f;

        if (kalam == NULL_ENTITY || !reg.has<InventoryComponent>(kalam)) {
            FontRenderer::draw_text(renderer, "No inventory component found.", px, py, 1.5f, {200, 200, 200, 255});
            return;
        }

        auto& inv = reg.get<InventoryComponent>(kalam);

        FontRenderer::draw_text(renderer, "[EQUIPPED WEAPONS & ARMOR]", px, py, 1.6f, {0, 229, 255, 255});
        py += 24.0f;

        std::string main_h = "MAIN HAND: " + (inv.equipped_main_hand.has_value()
                             ? inv.equipped_main_hand->name + " (ATK: " + std::to_string(inv.equipped_main_hand->damage) + " | OTATARAL)"
                             : "None");
        FontRenderer::draw_text(renderer, main_h, px + 10.0f, py, 1.45f, {255, 120, 60, 255});
        py += 22.0f;

        std::string off_h = "OFF HAND : " + (inv.equipped_off_hand.has_value()
                            ? inv.equipped_off_hand->name + " (ATK: " + std::to_string(inv.equipped_off_hand->damage) + ")"
                            : "None");
        FontRenderer::draw_text(renderer, off_h, px + 10.0f, py, 1.45f, {180, 220, 180, 255});
        py += 20.0f;

        std::string arm_h = "ARMOR    : " + (inv.equipped_armor.has_value()
                            ? inv.equipped_armor->name + " (DEF: +" + std::to_string(inv.equipped_armor->armor_bonus) + ")"
                            : "None");
        FontRenderer::draw_text(renderer, arm_h, px + 10.0f, py, 1.35f, {140, 200, 255, 255});
        py += 20.0f;

        std::string rel_h = "RELIC    : " + (inv.equipped_relic.has_value()
                            ? inv.equipped_relic->name + " (" + item_affix_to_string(inv.equipped_relic->affix) + ")"
                            : "None");
        FontRenderer::draw_text(renderer, rel_h, px + 10.0f, py, 1.35f, {220, 170, 255, 255});
        py += 20.0f;

        std::string tot_s = "TOTAL STATS: ATK " + std::to_string(inv.get_total_weapon_damage()) +
                            " | DEF " + std::to_string(inv.get_total_armor_bonus()) +
                            " | CRIT " + std::to_string(inv.get_total_crit_chance_pct()) +
                            "% | STEALTH +" + std::to_string(inv.get_total_stealth_bonus());
        FontRenderer::draw_text(renderer, tot_s, px + 10.0f, py, 1.3f, {255, 230, 120, 255});
        py += 26.0f;

        FontRenderer::draw_text(renderer, "[ANTI-MAGIC FIELD STATUS]", px, py, 1.6f, {255, 100, 50, 255});
        py += 22.0f;
        std::string ota_status = "OTATARAL AURA: RADIUS " + std::to_string(inv.get_max_otataral_radius()).substr(0, 3) + " TILES | DEADENING ACTIVE";
        FontRenderer::draw_text(renderer, ota_status, px + 10.0f, py, 1.4f, {255, 160, 100, 255});
        py += 35.0f;

        FontRenderer::draw_text(renderer, "[BACKPACK MUNITIONS & SUPPLIES] (" + std::to_string(inv.backpack.size()) + "/" + std::to_string(inv.max_capacity) + ")", px, py, 1.6f, {230, 200, 120, 255});
        py += 26.0f;

        for (size_t i = 0; i < inv.backpack.size(); ++i) {
            const auto& item = inv.backpack[i];
            std::string item_str = "[" + std::to_string(i + 1) + "] " + item.name + " (x" + std::to_string(item.charges) + ")";
            FontRenderer::draw_text(renderer, item_str, px + 10.0f, py, 1.4f, {220, 220, 220, 255});
            py += 18.0f;
            FontRenderer::draw_text(renderer, "    " + utf8_truncate(item.description, 50) + "...", px + 10.0f, py, 1.15f, {150, 150, 150, 255});
            py += 24.0f;
        }

        py += 20.0f;
        FontRenderer::draw_text(renderer, "CLICK OR PRESS: [6] DRINK DENUL | [7] THROW CUSSER | [ESC] CLOSE", px, py, 1.35f, {255, 215, 0, 255});
        vp.ui_buttons.push_back(UiHitBox{px, py - 2.0f, 180.0f, 24.0f, static_cast<uint32_t>(SDLK_6), 0});
        vp.ui_buttons.push_back(UiHitBox{px + 190.0f, py - 2.0f, 190.0f, 24.0f, static_cast<uint32_t>(SDLK_7), 0});
        vp.ui_buttons.push_back(UiHitBox{px + 390.0f, py - 2.0f, 150.0f, 24.0f, static_cast<uint32_t>(SDLK_ESCAPE), 0});
    }

    static void render_dialogue_modal(SDL_Renderer* renderer, ViewportState& vp) {
        SDL_FRect box{160.0f, 160.0f, 720.0f, 420.0f};
        SDL_SetRenderDrawColor(renderer, 18, 22, 32, 250);
        SDL_RenderFillRect(renderer, &box);
        SDL_SetRenderDrawColor(renderer, 255, 215, 0, 255);
        SDL_RenderRect(renderer, &box);

        float dx = 190.0f;
        float dy = 190.0f;

        std::string title = "[CONVERSATION] " + vp.current_dialogue.speaker_name;
        FontRenderer::draw_text(renderer, title, dx, dy, 1.8f, {255, 215, 0, 255});
        dy += 24.0f;
        FontRenderer::draw_text(renderer, vp.current_dialogue.speaker_title, dx, dy, 1.3f, {0, 229, 255, 255});
        dy += 34.0f;

        const std::string& txt = vp.current_dialogue.dialogue_text;
        size_t start = 0;
        while (start < txt.size()) {
            size_t end = txt.find('\n', start);
            if (end == std::string::npos) end = txt.size();
            std::string line = txt.substr(start, end - start);
            FontRenderer::draw_text(renderer, line, dx, dy, 1.35f, {230, 230, 230, 255});
            dy += 20.0f;
            start = end + 1;
        }

        dy += 20.0f;
        FontRenderer::draw_text(renderer, "--- CHOOSE RESPONSE ---", dx, dy, 1.4f, {180, 180, 180, 255});
        dy += 24.0f;

        for (size_t oi = 0; oi < vp.current_dialogue.options.size(); ++oi) {
            SDL_FRect opt_bg{dx - 6.0f, dy - 2.0f, 660.0f, 22.0f};
            SDL_SetRenderDrawColor(renderer, 30, 38, 56, 220);
            SDL_RenderFillRect(renderer, &opt_bg);
            SDL_SetRenderDrawColor(renderer, 110, 130, 170, 255);
            SDL_RenderRect(renderer, &opt_bg);
            FontRenderer::draw_text(renderer, vp.current_dialogue.options[oi], dx, dy, 1.35f, {255, 230, 120, 255});
            SDL_Keycode opt_key = (oi == 0) ? SDLK_1 : ((oi == 1) ? SDLK_2 : SDLK_3);
            vp.ui_buttons.push_back(UiHitBox{opt_bg.x, opt_bg.y, opt_bg.w, opt_bg.h, static_cast<uint32_t>(opt_key), static_cast<int32_t>(oi)});
            dy += 26.0f;
        }

        dy += 16.0f;
        FontRenderer::draw_text(renderer, "PRESS [1, 2, 3] TO SELECT | [E/ESC] EXIT", dx, dy, 1.3f, {150, 150, 150, 255});
    }

    static void render_dragnipur_modal(SDL_Renderer* renderer, ViewportState& vp, Registry& reg) {
        SDL_FRect box{140.0f, 100.0f, 760.0f, 580.0f};
        SDL_SetRenderDrawColor(renderer, 10, 8, 16, 250);
        SDL_RenderFillRect(renderer, &box);
        SDL_SetRenderDrawColor(renderer, 180, 160, 220, 255);
        SDL_RenderRect(renderer, &box);

        float dx = 170.0f;
        float dy = 130.0f;

        FontRenderer::draw_text(renderer, "=== DRAGNIPUR: THE WAGON OF DARKNESS ===", dx, dy, 1.8f, {210, 180, 255, 255});
        dy += 28.0f;
        FontRenderer::draw_text(renderer, "Elder Sword forged by Draconus | Gate of Kurald Galain", dx, dy, 1.35f, {140, 120, 180, 255});
        dy += 34.0f;

        bool found = false;
        for (auto [ent, drag, actor] : reg.view<DragnipurComponent, ActorComponent>()) {
            (void)ent;
            found = true;
            std::string bearer = "SWORD BEARER: " + actor.name;
            FontRenderer::draw_text(renderer, bearer, dx, dy, 1.5f, {255, 215, 0, 255});
            dy += 26.0f;

            FontRenderer::draw_text(renderer, "DISTANCE FROM CHAOS (SAFETY MARGIN):", dx, dy, 1.45f, {255, 100, 100, 255});
            dy += 18.0f;

            SDL_FRect c_bg{dx, dy, 680.0f, 14.0f};
            SDL_SetRenderDrawColor(renderer, 40, 30, 45, 255);
            SDL_RenderFillRect(renderer, &c_bg);

            float c_pct = std::clamp(drag.chaos_pursuit_distance / 100.0f, 0.0f, 1.0f);
            SDL_FRect c_fg{dx, dy, 680.0f * c_pct, 14.0f};
            SDL_SetRenderDrawColor(renderer, 160, 60, 240, 255);
            SDL_RenderFillRect(renderer, &c_fg);
            dy += 24.0f;

            std::string p_info = "TOTAL WAGON PULL POWER: " + std::to_string(drag.get_total_pull_power()).substr(0, 5)
                                 + " | WAGON WEIGHT: " + std::to_string(drag.wagon_weight).substr(0, 5);
            FontRenderer::draw_text(renderer, p_info, dx, dy, 1.4f, {200, 200, 240, 255});
            dy += 32.0f;

            FontRenderer::draw_text(renderer, "[ENCHAINED SOULS PULLING THE WAGON]:", dx, dy, 1.55f, {0, 229, 255, 255});
            dy += 24.0f;

            for (size_t i = 0; i < drag.trapped_souls.size(); ++i) {
                const auto& s = drag.trapped_souls[i];
                std::string s_line = "[" + std::to_string(i + 1) + "] " + s.name
                                     + " (POWER: " + std::to_string(s.combat_power)
                                     + " | PULL STR: " + std::to_string(s.pull_effort).substr(0, 4) + ")";
                FontRenderer::draw_text(renderer, s_line, dx + 10.0f, dy, 1.35f, {220, 220, 220, 255});
                dy += 20.0f;
            }
            break;
        }

        if (!found) {
            FontRenderer::draw_text(renderer, "Dragnipur is currently sleeping in the shadows.", dx, dy, 1.4f, {160, 160, 160, 255});
        }

        dy += 30.0f;
        FontRenderer::draw_text(renderer, "CLICK OR PRESS [8/X/ESC] TO CLOSE WAGON VIEW", dx, dy, 1.4f, {255, 215, 0, 255});
        vp.ui_buttons.push_back(UiHitBox{dx - 4.0f, dy - 2.0f, 380.0f, 24.0f, static_cast<uint32_t>(SDLK_ESCAPE), 0});
    }

    static void render_spell_modal(SDL_Renderer* renderer, ViewportState& vp, Registry& reg, const WorldState& state, Entity quick_ben) {
        SDL_FRect box{150.0f, 110.0f, 700.0f, 470.0f};
        SDL_SetRenderDrawColor(renderer, 16, 14, 28, 248);
        SDL_RenderFillRect(renderer, &box);
        SDL_SetRenderDrawColor(renderer, 175, 110, 255, 255);
        SDL_RenderRect(renderer, &box);

        float cx = 180.0f;
        float cy = 140.0f;
        FontRenderer::draw_text(renderer, "=== QUICK BEN'S WARREN SPELLBOOK (spells.json) ===", cx, cy, 1.75f, {200, 145, 255, 255});
        cy += 28.0f;
        if (quick_ben != NULL_ENTITY && reg.has<WarrenChannelerComponent>(quick_ben)) {
            const auto& wc = reg.get<WarrenChannelerComponent>(quick_ben);
            std::string st = "Stress: " + std::to_string(static_cast<int32_t>(wc.current_stress)) + "/" +
                             std::to_string(static_cast<int32_t>(wc.max_safe_stress)) +
                             " | Azath Alert: " + std::to_string(static_cast<int32_t>(state.warren.azath_house_alertness)) + "%";
            FontRenderer::draw_text(renderer, st, cx, cy, 1.35f, {150, 220, 255, 255});
        }
        cy += 34.0f;

        const auto& spells = WarrenSystem::ordered_spells();
        for (size_t i = 0; i < spells.size() && i < 4; ++i) {
            const auto& sp = spells[i];
            int32_t cd = 0;
            auto cd_it = state.warren.spell_cooldowns.find(sp.id);
            if (cd_it != state.warren.spell_cooldowns.end()) cd = cd_it->second;
            bool ready = (cd <= 0);
            std::string tgt = (sp.target == SpellTargetType::Self) ? "Self"
                            : ((sp.target == SpellTargetType::Ally) ? "Ally" : "Enemy");
            std::string title = "[" + std::to_string(i + 1) + "] " + sp.name +
                                " | Tgt:" + tgt + " Rng:" + std::to_string(sp.range) +
                                (ready ? " [READY]" : (" [CD:" + std::to_string(cd) + "]"));
            SDL_FRect row_r{cx, cy - 2.0f, 640.0f, 62.0f};
            SDL_SetRenderDrawColor(renderer, ready ? 32 : 22, ready ? 26 : 20, ready ? 52 : 30, 225);
            SDL_RenderFillRect(renderer, &row_r);
            SDL_SetRenderDrawColor(renderer, ready ? 185 : 80, ready ? 120 : 80, ready ? 255 : 95, 225);
            SDL_RenderRect(renderer, &row_r);
            SDL_Keycode rkey = (i == 0) ? SDLK_1 : ((i == 1) ? SDLK_2 : ((i == 2) ? SDLK_3 : SDLK_4));
            vp.ui_buttons.push_back(UiHitBox{row_r.x, row_r.y, row_r.w, row_r.h, static_cast<uint32_t>(rkey), static_cast<int32_t>(i)});
            FontRenderer::draw_text(renderer, title, cx + 10.0f, cy + 6.0f, 1.4f,
                                    ready ? SDL_Color{255, 245, 255, 255} : SDL_Color{140, 140, 150, 255});
            FontRenderer::draw_text(renderer, sp.description, cx + 10.0f, cy + 32.0f, 1.15f, {185, 195, 220, 255});
            cy += 72.0f;
        }
        FontRenderer::draw_text(renderer, "Press [1]-[4] or Click to Cast | [ESC] Close", cx, cy + 8.0f, 1.3f, {160, 170, 195, 255});
    }

    static void render_crafting_modal(SDL_Renderer* renderer, ViewportState& vp, Registry& reg, Entity kalam) {
        SDL_FRect box{130.0f, 90.0f, 720.0f, 620.0f};
        SDL_SetRenderDrawColor(renderer, 15, 18, 25, 248);
        SDL_RenderFillRect(renderer, &box);
        SDL_SetRenderDrawColor(renderer, 255, 140, 0, 255);
        SDL_RenderRect(renderer, &box);

        float cx = 160.0f;
        float cy = 120.0f;

        FontRenderer::draw_text(renderer, "=== MORANTH MUNITIONS ALCHEMY WORKSHOP ===", cx, cy, 1.8f, {255, 140, 0, 255});
        cy += 28.0f;
        FontRenderer::draw_text(renderer, "Forging High-Explosive Munitions with Moranth Blue Fire Alchemy", cx, cy, 1.3f, {0, 229, 255, 255});
        cy += 34.0f;

        FontRenderer::draw_text(renderer, "[ALCHEMICAL RAW MATERIALS IN BACKPACK]:", cx, cy, 1.55f, {255, 215, 0, 255});
        cy += 24.0f;

        if (kalam != NULL_ENTITY && reg.has<InventoryComponent>(kalam)) {
            const auto& inv = reg.get<InventoryComponent>(kalam);
            int chitin = inv.count_item("mat_moranth_chitin");
            int sulfur = inv.count_item("mat_sulfur_crystal");
            int blue_fire = inv.count_item("mat_blue_fire_residue");
            int fuse = inv.count_item("mat_quick_fuse");

            std::string mat_str1 = "- Moranth Chitin Casing (甲壳): " + std::to_string(chitin)
                                 + " | Sulfur Crystals (硫磺): " + std::to_string(sulfur);
            FontRenderer::draw_text(renderer, mat_str1, cx + 10.0f, cy, 1.4f, {200, 220, 200, 255});
            cy += 20.0f;

            std::string mat_str2 = "- Blue Fire Residue (蓝火残渣): " + std::to_string(blue_fire)
                                 + " | Quick Alchemical Fuse (引信): " + std::to_string(fuse);
            FontRenderer::draw_text(renderer, mat_str2, cx + 10.0f, cy, 1.4f, {200, 220, 200, 255});
            cy += 32.0f;
        }

        FontRenderer::draw_text(renderer, "[AVAILABLE ALCHEMY RECIPES]:", cx, cy, 1.55f, {0, 229, 255, 255});
        cy += 24.0f;

        auto recipes = MoranthCraftingSystem::get_all_recipes();
        for (size_t i = 0; i < recipes.size(); ++i) {
            const auto& r = recipes[i];
            bool can = (kalam != NULL_ENTITY) && MoranthCraftingSystem::can_craft(kalam, r.type, reg);
            SDL_Color item_col = can ? SDL_Color{255, 255, 255, 255} : SDL_Color{130, 130, 130, 255};
            std::string key_str = "[" + std::to_string(i + 1) + "] " + r.name + (can ? " [READY]" : " [LACK MATERIALS]");
            SDL_FRect row_r{cx + 4.0f, cy - 2.0f, 640.0f, 54.0f};
            SDL_SetRenderDrawColor(renderer, can ? 28 : 20, can ? 36 : 24, can ? 48 : 30, 220);
            SDL_RenderFillRect(renderer, &row_r);
            SDL_SetRenderDrawColor(renderer, can ? 255 : 80, can ? 160 : 80, can ? 50 : 90, 220);
            SDL_RenderRect(renderer, &row_r);
            SDL_Keycode rkey = (i == 0) ? SDLK_1 : ((i == 1) ? SDLK_2 : ((i == 2) ? SDLK_3 : SDLK_4));
            vp.ui_buttons.push_back(UiHitBox{row_r.x, row_r.y, row_r.w, row_r.h, static_cast<uint32_t>(rkey), static_cast<int32_t>(i)});
            FontRenderer::draw_text(renderer, key_str, cx + 10.0f, cy, 1.45f, item_col);
            cy += 18.0f;

            std::string req_str = "    Requires: ";
            for (size_t k = 0; k < r.required_materials.size(); ++k) {
                req_str += r.required_materials[k].material_id + " x" + std::to_string(r.required_materials[k].quantity);
                if (k + 1 < r.required_materials.size()) req_str += ", ";
            }
            FontRenderer::draw_text(renderer, req_str, cx + 10.0f, cy, 1.2f, {170, 170, 170, 255});
            cy += 16.0f;
            FontRenderer::draw_text(renderer, "    Effect: " + r.description, cx + 10.0f, cy, 1.15f, {140, 180, 220, 255});
            cy += 24.0f;
        }

        cy += 16.0f;
        FontRenderer::draw_text(renderer, "PRESS [1~4] TO CRAFT MUNITION | [C/ESC] CLOSE WORKSHOP", cx, cy, 1.4f, {255, 215, 0, 255});
    }

    static void render_chronicle_modal(SDL_Renderer* renderer, ViewportState& vp, const WorldState& state) {
        SDL_FRect box{100.0f, 70.0f, 760.0f, 680.0f};
        SDL_SetRenderDrawColor(renderer, 14, 18, 28, 250);
        SDL_RenderFillRect(renderer, &box);
        SDL_SetRenderDrawColor(renderer, 218, 165, 32, 255);
        SDL_RenderRect(renderer, &box);

        float cx = 128.0f;
        float cy = 96.0f;
        FontRenderer::draw_text(renderer, "=== 《月之花园》多视角群像编年史 (CHRONICLE) ===", cx, cy, 1.75f, {255, 215, 0, 255});
        cy += 30.0f;

        // 4 个可点击群像视角切换标签
        const NarrativePov povs[4] = {
            NarrativePov::Kalam_Bridgeburners,
            NarrativePov::Paran_AdjunctTrail,
            NarrativePov::Crokus_PhoenixInn,
            NarrativePov::Rake_MoonsSpawn
        };
        const SDL_Keycode pkeys[4] = {SDLK_1, SDLK_2, SDLK_3, SDLK_4};
        constexpr float tw = 168.0f;
        for (int i = 0; i < 4; ++i) {
            float tx = cx + static_cast<float>(i) * (tw + 8.0f);
            bool active = (state.narrative.active_pov == povs[i]);
            SDL_FRect tr{tx, cy, tw, 24.0f};
            SDL_SetRenderDrawColor(renderer, active ? 42 : 22, active ? 68 : 28, active ? 102 : 42, 245);
            SDL_RenderFillRect(renderer, &tr);
            SDL_SetRenderDrawColor(renderer, active ? 255 : 90, active ? 215 : 115, active ? 60 : 145, 255);
            SDL_RenderRect(renderer, &tr);
            std::string lbl = "[" + std::to_string(i + 1) + "] " + NarrativeSystem::pov_short_label(povs[i]);
            FontRenderer::draw_text(renderer, lbl, tx + 8.0f, cy + 4.0f, 1.25f, active ? SDL_Color{255, 230, 120, 255} : SDL_Color{185, 200, 215, 255});
            vp.ui_buttons.push_back(UiHitBox{tx, cy, tw, 24.0f, static_cast<uint32_t>(pkeys[i]), i});
        }
        cy += 32.0f;

        FontRenderer::draw_text(renderer, NarrativeSystem::pov_tactical_insight(state.narrative.active_pov), cx, cy, 1.25f, {130, 230, 255, 255});
        cy += 24.0f;

        // 原著五大关键事件链状态
        const auto& nv = state.narrative;
        std::string flags1 = std::string("[事件链] 洛恩精魄: ") + (nv.lorn_finnest_planted ? "已触发" : "未触发")
                           + " | 雷克立约: " + (nv.rake_pact_sealed ? "已立约" : "未立约")
                           + " | 克鲁普大梦: " + (nv.kruppe_dream_council ? "已揭露" : "未触发");
        std::string flags2 = std::string("        沃尔坎停火: ") + (nv.vorcan_guild_truce ? "已同盟" : "未同盟")
                           + " | 奥彭硬币: " + (nv.crokus_coin_flipped ? "已翻转" : "未翻转")
                           + " | 终局: " + NarrativeSystem::get_ending_title(nv.unlocked_ending);
        FontRenderer::draw_text(renderer, flags1, cx, cy, 1.15f, {220, 230, 190, 255});
        cy += 18.0f;
        FontRenderer::draw_text(renderer, flags2, cx, cy, 1.15f, {220, 210, 175, 255});
        cy += 26.0f;

        FontRenderer::draw_text(renderer, "--- 群像编年史记录 (最近 7 条) ---", cx, cy, 1.35f, {180, 195, 210, 255});
        cy += 22.0f;

        size_t total = nv.chronicle.size();
        size_t start_idx = (total > 7) ? (total - 7) : 0;
        for (size_t i = start_idx; i < total; ++i) {
            const auto& ce = nv.chronicle[i];
            std::string hdr = "[" + NarrativeSystem::pov_short_label(ce.pov) + "] 《" + ce.title + "》 (Tick " + std::to_string(ce.tick) + ")";
            FontRenderer::draw_text(renderer, hdr, cx + 6.0f, cy, 1.25f, {255, 225, 110, 255});
            cy += 18.0f;
            FontRenderer::draw_text(renderer, "  " + utf8_truncate(ce.text, 92), cx + 6.0f, cy, 1.1f, {215, 220, 228, 255});
            cy += 24.0f;
        }

        float foot_y = 708.0f;
        FontRenderer::draw_text(renderer, "CLICK OR PRESS [1~4] SWITCH POV | [J/ESC] CLOSE", cx, foot_y, 1.3f, {255, 215, 0, 255});
        vp.ui_buttons.push_back(UiHitBox{cx + 390.0f, foot_y - 2.0f, 160.0f, 24.0f, static_cast<uint32_t>(SDLK_ESCAPE), 0});
    }

    static void render_epilogue_modal(SDL_Renderer* renderer, ViewportState& vp, const WorldState& state) {
        SDL_FRect box{120.0f, 140.0f, 720.0f, 460.0f};
        SDL_SetRenderDrawColor(renderer, 12, 14, 24, 252);
        SDL_RenderFillRect(renderer, &box);
        SDL_SetRenderDrawColor(renderer, 0, 225, 255, 255);
        SDL_RenderRect(renderer, &box);

        float ex = 150.0f;
        float ey = 170.0f;
        FontRenderer::draw_text(renderer, "=== 达鲁基斯坦终章 · 分支结局 ===", ex, ey, 1.8f, {0, 229, 255, 255});
        ey += 34.0f;
        FontRenderer::draw_text(renderer, NarrativeSystem::get_ending_title(state.narrative.unlocked_ending), ex, ey, 1.55f, {255, 215, 0, 255});
        ey += 34.0f;

        auto lines = NarrativeSystem::get_ending_epilogue(state.narrative.unlocked_ending);
        for (const auto& line : lines) {
            FontRenderer::draw_text(renderer, line, ex, ey, 1.25f, {235, 238, 242, 255});
            ey += 32.0f;
        }

        ey = 550.0f;
        FontRenderer::draw_text(renderer, "CLICK OR PRESS [ESC] CLOSE EPILOGUE | [J] VIEW CHRONICLE", ex, ey, 1.3f, {255, 215, 0, 255});
        vp.ui_buttons.push_back(UiHitBox{ex, ey - 2.0f, 260.0f, 24.0f, static_cast<uint32_t>(SDLK_ESCAPE), 0});
        vp.ui_buttons.push_back(UiHitBox{ex + 280.0f, ey - 2.0f, 220.0f, 24.0f, static_cast<uint32_t>(SDLK_J), 0});
    }
    static void render_game_over_modal(SDL_Renderer* renderer, ViewportState& vp) {
        SDL_FRect box{220.0f, 210.0f, 520.0f, 240.0f};
        SDL_SetRenderDrawColor(renderer, 28, 10, 14, 252);
        SDL_RenderFillRect(renderer, &box);
        SDL_SetRenderDrawColor(renderer, 255, 65, 65, 255);
        SDL_RenderRect(renderer, &box);

        float gx = 250.0f;
        float gy = 240.0f;
        FontRenderer::draw_text(renderer, "=== 焚桥者阵亡 · 任务失败 (GAME OVER) ===", gx, gy, 1.6f, {255, 80, 80, 255});
        gy += 46.0f;
        FontRenderer::draw_text(renderer, "卡拉姆在达鲁基斯坦的夜色中倒下，蓝火之城陷入未知的命运。", gx, gy, 1.2f, {235, 235, 240, 255});
        gy += 68.0f;
        FontRenderer::draw_text(renderer, "[F9] 读取快速存档   |   [R] 回到自动存档重开", gx, gy, 1.3f, {255, 215, 0, 255});
        vp.ui_buttons.push_back(UiHitBox{gx, gy - 2.0f, 195.0f, 24.0f, static_cast<uint32_t>(SDLK_F9), 0});
        vp.ui_buttons.push_back(UiHitBox{gx + 220.0f, gy - 2.0f, 230.0f, 24.0f, static_cast<uint32_t>(SDLK_R), 0});
    }

    static void render_title_screen(SDL_Renderer* renderer, ViewportState& vp, float pulse) {
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        // 半透明深蓝夜幕遮罩（隐约透出底层动态蓝火达鲁基斯坦 2.5D 屋脊）
        SDL_FRect full_bg{0.0f, 0.0f, static_cast<float>(vp.width), static_cast<float>(vp.height)};
        SDL_SetRenderDrawColor(renderer, 6, 10, 18, 196);
        SDL_RenderFillRect(renderer, &full_bg);

        float box_w = std::clamp(static_cast<float>(vp.width) - 80.0f, 480.0f, 680.0f);
        float box_h = std::clamp(static_cast<float>(vp.height) - 80.0f, 430.0f, 520.0f);
        float bx = (static_cast<float>(vp.width) - box_w) * 0.5f;
        float by = (static_cast<float>(vp.height) - box_h) * 0.5f;

        SDL_FRect card{bx, by, box_w, box_h};
        SDL_SetRenderDrawColor(renderer, 12, 18, 30, 244);
        SDL_RenderFillRect(renderer, &card);

        // 双层蓝火与鎏金外框
        uint8_t glow_b = static_cast<uint8_t>(std::clamp(190.0f + 55.0f * std::sin(pulse * 2.4f), 0.0f, 255.0f));
        SDL_SetRenderDrawColor(renderer, 218, 172, 52, 255);
        SDL_RenderRect(renderer, &card);
        SDL_FRect inner{bx + 6.0f, by + 6.0f, box_w - 12.0f, box_h - 12.0f};
        SDL_SetRenderDrawColor(renderer, 0, glow_b, 255, 165);
        SDL_RenderRect(renderer, &inner);

        float cx = bx + 36.0f;
        float cy = by + 34.0f;
        FontRenderer::draw_text(renderer, "MALAZAN: GARDENS OF THE MOON", cx, cy, 2.15f, {245, 212, 118, 255});
        cy += 36.0f;
        FontRenderer::draw_text(renderer, "《玛拉赞陨落之书：月之花园》· 达鲁基斯坦战术核心", cx, cy, 1.45f, {0, 229, 255, 255});
        cy += 28.0f;
        FontRenderer::draw_text(renderer, "蓝火之夜，焚桥者第九小队潜入青石屋脊，暗影、爪牙与古神正在苏醒。", cx, cy, 1.2f, {195, 210, 228, 255});
        cy += 38.0f;

        bool has_quick = std::filesystem::exists(resolve_writable_path("assets/saves/quick_save.json"));
        bool has_auto = std::filesystem::exists(resolve_writable_path("assets/saves/autosave.json"));
        bool has_any_save = has_quick || has_auto;

        struct MenuBtn {
            std::string label;
            std::string sub;
            SDL_Keycode key;
            SDL_Color accent;
            bool enabled;
        };
        const MenuBtn items[4] = {
            {"[Enter / 1]  开始新战役 · 潜入达鲁基斯坦", "从第一幕《凤凰客栈的阴影》开始，附带 4 步交互式新手引导", SDLK_RETURN, {0, 229, 255, 255}, true},
            {has_any_save ? "[2]  继续上次存档  [已检测到存档]" : "[2]  继续上次存档  [暂无存档]",
             has_quick ? "读取 quick_save.json 恢复战局" : (has_auto ? "读取 autosave.json 恢复战局" : "尚未生成快速存档或自动存档"),
             SDLK_2, has_any_save ? SDL_Color{120, 240, 150, 255} : SDL_Color{130, 140, 155, 255}, has_any_save},
            {"[3 / F1]  操作指南与机制说明", "查看完整键位分组、屋脊立体层级、沃伦法术与小队战术", SDLK_F1, {255, 215, 90, 255}, true},
            {"[Esc / 4]  退出游戏", "返回桌面", SDLK_4, {235, 110, 110, 255}, true}
        };

        float btn_w = box_w - 72.0f;
        float btn_h = 56.0f;
        for (int i = 0; i < 4; ++i) {
            SDL_FRect br{cx, cy, btn_w, btn_h};
            SDL_SetRenderDrawColor(renderer, items[i].enabled ? 22 : 16, items[i].enabled ? 32 : 20, items[i].enabled ? 50 : 28, 238);
            SDL_RenderFillRect(renderer, &br);
            SDL_SetRenderDrawColor(renderer, items[i].accent.r, items[i].accent.g, items[i].accent.b, items[i].enabled ? 220 : 100);
            SDL_RenderRect(renderer, &br);

            FontRenderer::draw_text(renderer, items[i].label, cx + 16.0f, cy + 10.0f, 1.45f, items[i].accent);
            FontRenderer::draw_text(renderer, items[i].sub, cx + 16.0f, cy + 33.0f, 1.1f, {175, 190, 210, 255});
            vp.ui_buttons.push_back(UiHitBox{br.x, br.y, br.w, br.h, static_cast<uint32_t>(items[i].key), i});
            cy += btn_h + 12.0f;
        }

        if (!vp.title_notice.empty()) {
            FontRenderer::draw_text(renderer, vp.title_notice, cx, cy + 4.0f, 1.2f, {255, 145, 95, 255});
        }

        FontRenderer::draw_text(renderer, "鼠标左键点击或按对应快捷键选择  |  游戏中随时按 [F1] 打开操作帮助",
                                cx, by + box_h - 30.0f, 1.15f, {155, 175, 200, 255});
    }

    static void render_help_modal(SDL_Renderer* renderer, ViewportState& vp) {
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        SDL_FRect dim{0.0f, 0.0f, static_cast<float>(vp.width), static_cast<float>(vp.height)};
        SDL_SetRenderDrawColor(renderer, 5, 8, 14, 175);
        SDL_RenderFillRect(renderer, &dim);

        float box_w = std::clamp(static_cast<float>(vp.width) - 64.0f, 560.0f, 820.0f);
        float box_h = std::clamp(static_cast<float>(vp.height) - 64.0f, 460.0f, 590.0f);
        float bx = (static_cast<float>(vp.width) - box_w) * 0.5f;
        float by = (static_cast<float>(vp.height) - box_h) * 0.5f;

        SDL_FRect box{bx, by, box_w, box_h};
        SDL_SetRenderDrawColor(renderer, 14, 20, 32, 250);
        SDL_RenderFillRect(renderer, &box);
        SDL_SetRenderDrawColor(renderer, 0, 215, 255, 255);
        SDL_RenderRect(renderer, &box);

        float pad = 26.0f;
        float lx = bx + pad;
        float rx = bx + box_w * 0.50f + 8.0f;
        float y = by + 22.0f;

        FontRenderer::draw_text(renderer, "=== 达鲁基斯坦操作指南与核心机制 ([F1] / [ESC] 关闭) ===", lx, y, 1.6f, {255, 218, 95, 255});
        y += 34.0f;

        // 左栏：移动与视角 + 小队与战术
        float ly = y;
        FontRenderer::draw_text(renderer, "[移动、立体层级与探索]", lx, ly, 1.35f, {0, 229, 255, 255});
        ly += 22.0f;
        const char* move_lines[] = {
            "[W/A/S/D] 或 [方向键] : 移动 / 跨屋顶飞跃",
            "[左键点击] : A* 自动寻路 / 近战 / 点选目标或 NPC",
            "[右键点击] : 取消目标锁定与寻路路径",
            "[TAB] : 切换 屋顶 / 街面 / 地下墓穴 立体视角",
            "[G] : 沿下水道铁格栅梯上下穿行",
            "[P] : 站在金色光柱旁穿梭五大区块",
            "[F] : 战争迷雾开关   |   [N] : 跨区小地图开关",
            "[SPACE] : 原地警戒并推进一回合"
        };
        for (const char* line : move_lines) {
            FontRenderer::draw_text(renderer, line, lx + 4.0f, ly, 1.15f, {225, 232, 240, 255});
            ly += 19.0f;
        }

        ly += 14.0f;
        FontRenderer::draw_text(renderer, "[焚桥者小队协同战术]", lx, ly, 1.35f, {120, 240, 155, 255});
        ly += 22.0f;
        const char* squad_lines[] = {
            "[Y] : 在卡拉姆 / 快本 / 提琴手间切换主控",
            "[K] : 消耗 100 合击槽发动三人合击终结技",
            "[H] : 进入警戒伏击姿态（敌入射程自动截击）",
            "[T] : 切换阵型（楔形突击 / 交叉掩护 / 暗影潜行）",
            "[L] : 屋顶高空狙击（居高临下高爆击）",
            "[R] : 提琴手与快本协同压制掩护",
            "[U] : 拾取地面战利品  |  [B] : 触发当前区块遭遇战"
        };
        for (const char* line : squad_lines) {
            FontRenderer::draw_text(renderer, line, lx + 4.0f, ly, 1.15f, {225, 232, 240, 255});
            ly += 19.0f;
        }

        // 右栏：法术军火 + 叙事与系统
        float ry = y;
        FontRenderer::draw_text(renderer, "[沃伦法术、暗杀与莫兰斯军火]", rx, ry, 1.35f, {210, 155, 255, 255});
        ry += 22.0f;
        const char* combat_lines[] = {
            "[1] : 打开快本沃伦法术栏（按 1~4 选择术式）",
            "[2] : 投掷莫兰斯炙焰爆弹（可引爆地下瓦斯）",
            "[3] : 屋顶飞扑暗杀（对街面敌人造成高额暴击）",
            "[4] : 抽取龙之塔罗牌（改写全图战局修正）",
            "[5] : 阿扎斯之屋封印仪式（终结古神威胁）",
            "[6] : 饮用德努尔治疗药剂  |  [7] : 莫兰斯爆破筒",
            "[8 / X] : 德拉格尼普尔黑剑处决 / 观摩大车",
            "[I] : 装备行囊  |  [C] : 莫兰斯炼金  |  [M] : 布雷"
        };
        for (const char* line : combat_lines) {
            FontRenderer::draw_text(renderer, line, rx + 4.0f, ry, 1.15f, {225, 232, 240, 255});
            ry += 19.0f;
        }

        ry += 14.0f;
        FontRenderer::draw_text(renderer, "[叙事、存档与系统快捷键]", rx, ry, 1.35f, {255, 200, 145, 255});
        ry += 22.0f;
        const char* sys_lines[] = {
            "[E] : 与 2 格内同盟 / 市民 NPC 交谈",
            "[J] : 打开多视角群像编年史（1~4 切视角）",
            "[O] : 快速循环切换当前叙事视角",
            "[F5] : 全实体快速存档  |  [F9] : 读取快速存档",
            "[V] : 音效与动态 BGM 静音切换",
            "[F2] : 新手引导  |  [F3] : 图集/矢量  |  [F4] : 敌视野/巡逻",
            "[F1] : 打开或关闭本帮助面板"
        };
        for (const char* line : sys_lines) {
            FontRenderer::draw_text(renderer, line, rx + 4.0f, ry, 1.15f, {225, 232, 240, 255});
            ry += 19.0f;
        }

        // 底部关闭按钮
        float foot_y = by + box_h - 42.0f;
        SDL_FRect close_r{bx + box_w - 176.0f, foot_y, 150.0f, 28.0f};
        SDL_SetRenderDrawColor(renderer, 30, 46, 68, 240);
        SDL_RenderFillRect(renderer, &close_r);
        SDL_SetRenderDrawColor(renderer, 0, 215, 255, 255);
        SDL_RenderRect(renderer, &close_r);
        FontRenderer::draw_text(renderer, "[ESC] 关闭帮助", close_r.x + 18.0f, close_r.y + 6.0f, 1.2f, {255, 225, 110, 255});
        vp.ui_buttons.push_back(UiHitBox{close_r.x, close_r.y, close_r.w, close_r.h, static_cast<uint32_t>(SDLK_ESCAPE), 0});

        FontRenderer::draw_text(renderer, "提示：卡拉姆开局自带 3 回合隐匿，发动攻击或施法会现形；注意与帝国爪牙的距离。",
                                lx, foot_y + 6.0f, 1.15f, {165, 195, 225, 255});
    }
};

} // namespace Malazan
