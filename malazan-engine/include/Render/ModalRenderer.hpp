#pragma once
#include <SDL3/SDL.h>
#include "Core/ECS.hpp"
#include "Core/Types.hpp"
#include "Components/Components.hpp"
#include "Components/InventoryComponent.hpp"
#include "Components/DragnipurComponent.hpp"
#include "Systems/MoranthCraftingSystem.hpp"
#include "Render/Font8x8.hpp"
#include "Render/ViewportState.hpp"

#include <algorithm>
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
        py += 32.0f;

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
};

} // namespace Malazan
