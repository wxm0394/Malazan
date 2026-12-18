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
#include "Render/HudRenderer.hpp"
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
    // 响应式居中弹窗框架 + 半透明暗幕遮罩
    static SDL_FRect draw_modal_frame(
        SDL_Renderer* renderer,
        const ViewportState& vp,
        float desired_w,
        float desired_h,
        SDL_Color border_col,
        SDL_Color bg_col = {14, 19, 30, 248},
        Uint8 dim_alpha = 175
    ) {
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        SDL_FRect dim{0.0f, 0.0f, static_cast<float>(vp.width), static_cast<float>(vp.height)};
        SDL_SetRenderDrawColor(renderer, 5, 8, 14, dim_alpha);
        SDL_RenderFillRect(renderer, &dim);

        float max_w = std::max(320.0f, static_cast<float>(vp.width) - 56.0f);
        float max_h = std::max(220.0f, static_cast<float>(vp.height) - 56.0f);
        float bw = std::min(desired_w, max_w);
        float bh = std::min(desired_h, max_h);
        float bx = (static_cast<float>(vp.width) - bw) * 0.5f;
        float by = (static_cast<float>(vp.height) - bh) * 0.5f;

        SDL_FRect box{bx, by, bw, bh};
        SDL_SetRenderDrawColor(renderer, bg_col.r, bg_col.g, bg_col.b, bg_col.a);
        SDL_RenderFillRect(renderer, &box);
        SDL_SetRenderDrawColor(renderer, border_col.r, border_col.g, border_col.b, border_col.a);
        SDL_RenderRect(renderer, &box);
        return box;
    }

    // 带悬停高亮的交互按钮
    static void draw_button(
        SDL_Renderer* renderer,
        ViewportState& vp,
        const SDL_FRect& r,
        const std::string& label,
        SDL_Keycode key,
        SDL_Color accent,
        bool enabled = true,
        int32_t payload = 0,
        float scale = 1.18f
    ) {
        bool hov = enabled && vp.is_hovered(r);
        if (!enabled) {
            SDL_SetRenderDrawColor(renderer, 18, 22, 30, 235);
        } else if (hov) {
            SDL_SetRenderDrawColor(renderer, 42, 62, 92, 248);
        } else {
            SDL_SetRenderDrawColor(renderer, 24, 34, 52, 240);
        }
        SDL_RenderFillRect(renderer, &r);

        if (hov) {
            SDL_SetRenderDrawColor(renderer, 255, 232, 128, 255);
        } else {
            SDL_SetRenderDrawColor(renderer, accent.r, accent.g, accent.b, enabled ? 225 : 100);
        }
        SDL_RenderRect(renderer, &r);

        FontRenderer::draw_text(
            renderer,
            HudRenderer::fit_text_width(label, r.w - 14.0f, scale),
            r.x + 10.0f,
            r.y + std::max(3.0f, (r.h - 14.0f) * 0.5f),
            scale,
            enabled ? (hov ? SDL_Color{255, 246, 200, 255} : accent) : SDL_Color{125, 134, 148, 255}
        );
        vp.ui_buttons.push_back(UiHitBox{r.x, r.y, r.w, r.h, static_cast<uint32_t>(key), payload});
    }

    static void render_inventory_modal(SDL_Renderer* renderer, ViewportState& vp, Registry& reg, Entity kalam) {
        SDL_FRect box = draw_modal_frame(renderer, vp, 700.0f, 610.0f, {218, 165, 32, 255});
        float px = box.x + 26.0f;
        float py = box.y + 22.0f;
        float inner_w = box.w - 52.0f;

        FontRenderer::draw_text(renderer, "焚桥者战术行囊与装备槽", px, py, 1.65f, {255, 218, 95, 255});
        py += 32.0f;

        if (kalam == NULL_ENTITY || !reg.has<InventoryComponent>(kalam)) {
            FontRenderer::draw_text(renderer, "未检测到行囊组件。", px, py, 1.35f, {200, 200, 200, 255});
            return;
        }

        auto& inv = reg.get<InventoryComponent>(kalam);

        FontRenderer::draw_text(renderer, "已装备武器与护甲", px, py, 1.35f, {0, 229, 255, 255});
        py += 22.0f;

        std::string main_h = "主手：" + (inv.equipped_main_hand.has_value()
                             ? inv.equipped_main_hand->name + "（攻击 " + std::to_string(inv.equipped_main_hand->damage) + " · 抗魔奥塔拉尔）"
                             : "无");
        FontRenderer::draw_text(renderer, HudRenderer::fit_text_width(main_h, inner_w, 1.28f), px + 8.0f, py, 1.28f, {255, 138, 78, 255});
        py += 20.0f;

        std::string off_h = "副手：" + (inv.equipped_off_hand.has_value()
                            ? inv.equipped_off_hand->name + "（攻击 " + std::to_string(inv.equipped_off_hand->damage) + "）"
                            : "无");
        FontRenderer::draw_text(renderer, HudRenderer::fit_text_width(off_h, inner_w, 1.25f), px + 8.0f, py, 1.25f, {180, 226, 185, 255});
        py += 20.0f;

        std::string arm_h = "护甲：" + (inv.equipped_armor.has_value()
                            ? inv.equipped_armor->name + "（防御 +" + std::to_string(inv.equipped_armor->armor_bonus) + "）"
                            : "无");
        FontRenderer::draw_text(renderer, HudRenderer::fit_text_width(arm_h, inner_w, 1.22f), px + 8.0f, py, 1.22f, {145, 205, 255, 255});
        py += 20.0f;

        std::string rel_h = "圣物：" + (inv.equipped_relic.has_value()
                            ? inv.equipped_relic->name + "（" + item_affix_to_string(inv.equipped_relic->affix) + "）"
                            : "无");
        FontRenderer::draw_text(renderer, HudRenderer::fit_text_width(rel_h, inner_w, 1.22f), px + 8.0f, py, 1.22f, {220, 175, 255, 255});
        py += 20.0f;

        std::string tot_s = "综合面板：攻击 " + std::to_string(inv.get_total_weapon_damage()) +
                            " | 防御 " + std::to_string(inv.get_total_armor_bonus()) +
                            " | 暴击 " + std::to_string(inv.get_total_crit_chance_pct()) +
                            "% | 潜行 +" + std::to_string(inv.get_total_stealth_bonus());
        FontRenderer::draw_text(renderer, HudRenderer::fit_text_width(tot_s, inner_w, 1.2f), px + 8.0f, py, 1.2f, {255, 232, 128, 255});
        py += 26.0f;

        std::string ota_status = "奥塔拉尔抗魔力场：半径 " + std::to_string(inv.get_max_otataral_radius()).substr(0, 3) + " 格 · 压制沃伦施法";
        FontRenderer::draw_text(renderer, HudRenderer::fit_text_width(ota_status, inner_w, 1.22f), px, py, 1.22f, {255, 148, 92, 255});
        py += 28.0f;

        FontRenderer::draw_text(renderer, "行囊军火与补给（" + std::to_string(inv.backpack.size()) + "/" + std::to_string(inv.max_capacity) + "）",
                                px, py, 1.32f, {235, 206, 125, 255});
        py += 22.0f;

        float list_bottom = box.y + box.h - 56.0f;
        for (size_t i = 0; i < inv.backpack.size() && (py + 36.0f) <= list_bottom; ++i) {
            const auto& item = inv.backpack[i];
            std::string item_str = "[" + std::to_string(i + 1) + "] " + item.name + " (x" + std::to_string(item.charges) + ")";
            FontRenderer::draw_text(renderer, HudRenderer::fit_text_width(item_str, inner_w - 10.0f, 1.22f), px + 8.0f, py, 1.22f, {225, 230, 238, 255});
            py += 17.0f;
            FontRenderer::draw_text(renderer, HudRenderer::fit_text_width("    " + item.description, inner_w - 10.0f, 1.08f),
                                    px + 8.0f, py, 1.08f, {155, 165, 180, 255});
            py += 21.0f;
        }

        float foot_y = box.y + box.h - 42.0f;
        draw_button(renderer, vp, SDL_FRect{px, foot_y, 185.0f, 28.0f}, "[6] 饮用德努尔合剂", SDLK_6, {120, 240, 155, 255});
        draw_button(renderer, vp, SDL_FRect{px + 197.0f, foot_y, 185.0f, 28.0f}, "[7] 投掷卡瑟巨弹", SDLK_7, {255, 130, 105, 255});
        draw_button(renderer, vp, SDL_FRect{box.x + box.w - 156.0f, foot_y, 130.0f, 28.0f}, "[ESC] 关闭", SDLK_ESCAPE, {255, 220, 110, 255});
    }

    static void render_dialogue_modal(SDL_Renderer* renderer, ViewportState& vp) {
        SDL_FRect box = draw_modal_frame(renderer, vp, 720.0f, 430.0f, {255, 215, 0, 255}, {18, 22, 34, 250});
        float dx = box.x + 28.0f;
        float dy = box.y + 24.0f;
        float inner_w = box.w - 56.0f;

        std::string title = "交谈 · " + vp.current_dialogue.speaker_name;
        FontRenderer::draw_text(renderer, HudRenderer::fit_text_width(title, inner_w, 1.65f), dx, dy, 1.65f, {255, 218, 90, 255});
        dy += 24.0f;
        FontRenderer::draw_text(renderer, HudRenderer::fit_text_width(vp.current_dialogue.speaker_title, inner_w, 1.2f), dx, dy, 1.2f, {0, 229, 255, 255});
        dy += 30.0f;

        const std::string& txt = vp.current_dialogue.dialogue_text;
        size_t start = 0;
        while (start < txt.size()) {
            size_t end = txt.find('\n', start);
            if (end == std::string::npos) end = txt.size();
            std::string line = txt.substr(start, end - start);
            FontRenderer::draw_text(renderer, HudRenderer::fit_text_width(line, inner_w, 1.25f), dx, dy, 1.25f, {230, 234, 240, 255});
            dy += 20.0f;
            start = end + 1;
        }

        dy += 16.0f;
        FontRenderer::draw_text(renderer, "选择回应", dx, dy, 1.25f, {170, 185, 205, 255});
        dy += 22.0f;

        for (size_t oi = 0; oi < vp.current_dialogue.options.size(); ++oi) {
            SDL_FRect opt_bg{dx, dy, inner_w, 28.0f};
            SDL_Keycode opt_key = (oi == 0) ? SDLK_1 : ((oi == 1) ? SDLK_2 : SDLK_3);
            draw_button(renderer, vp, opt_bg, vp.current_dialogue.options[oi], opt_key, {255, 230, 120, 255}, true, static_cast<int32_t>(oi), 1.2f);
            dy += 34.0f;
        }

        float foot_y = box.y + box.h - 40.0f;
        FontRenderer::draw_text(renderer, "点击选项或按 [1~3] 回应", dx, foot_y + 6.0f, 1.15f, {155, 170, 190, 255});
        draw_button(renderer, vp, SDL_FRect{box.x + box.w - 156.0f, foot_y, 128.0f, 26.0f}, "[ESC] 结束交谈", SDLK_ESCAPE, {200, 215, 235, 255});
    }

    static void render_dragnipur_modal(SDL_Renderer* renderer, ViewportState& vp, Registry& reg) {
        SDL_FRect box = draw_modal_frame(renderer, vp, 760.0f, 560.0f, {185, 160, 230, 255}, {12, 10, 20, 250});
        float dx = box.x + 28.0f;
        float dy = box.y + 24.0f;
        float inner_w = box.w - 56.0f;

        FontRenderer::draw_text(renderer, "德拉格尼普尔 · 纯暗大车", dx, dy, 1.65f, {215, 185, 255, 255});
        dy += 26.0f;
        FontRenderer::draw_text(renderer, "德拉科努斯锻造的太古神剑 · 库拉尔德·加兰之门", dx, dy, 1.22f, {150, 132, 192, 255});
        dy += 32.0f;

        bool found = false;
        for (auto [ent, drag, actor] : reg.view<DragnipurComponent, ActorComponent>()) {
            (void)ent;
            found = true;
            FontRenderer::draw_text(renderer, "持剑者：" + actor.name, dx, dy, 1.38f, {255, 218, 85, 255});
            dy += 26.0f;

            FontRenderer::draw_text(renderer, "距混沌吞噬安全余量：", dx, dy, 1.28f, {255, 115, 115, 255});
            dy += 19.0f;

            SDL_FRect c_bg{dx, dy, inner_w, 14.0f};
            SDL_SetRenderDrawColor(renderer, 40, 30, 48, 255);
            SDL_RenderFillRect(renderer, &c_bg);

            float c_pct = std::clamp(drag.chaos_pursuit_distance / 100.0f, 0.0f, 1.0f);
            SDL_FRect c_fg{dx, dy, inner_w * c_pct, 14.0f};
            SDL_SetRenderDrawColor(renderer, 168, 72, 245, 255);
            SDL_RenderFillRect(renderer, &c_fg);
            dy += 24.0f;

            std::string p_info = "大车总牵引力：" + std::to_string(drag.get_total_pull_power()).substr(0, 5)
                                 + "  |  大车载重：" + std::to_string(drag.wagon_weight).substr(0, 5);
            FontRenderer::draw_text(renderer, p_info, dx, dy, 1.25f, {205, 205, 240, 255});
            dy += 28.0f;

            FontRenderer::draw_text(renderer, "锁链牵引中的亡魂：", dx, dy, 1.32f, {0, 229, 255, 255});
            dy += 22.0f;

            float list_bottom = box.y + box.h - 56.0f;
            for (size_t i = 0; i < drag.trapped_souls.size() && (dy + 20.0f) <= list_bottom; ++i) {
                const auto& s = drag.trapped_souls[i];
                std::string s_line = "[" + std::to_string(i + 1) + "] " + s.name
                                     + "（战力 " + std::to_string(s.combat_power)
                                     + " | 牵引 " + std::to_string(s.pull_effort).substr(0, 4) + "）";
                FontRenderer::draw_text(renderer, HudRenderer::fit_text_width(s_line, inner_w - 10.0f, 1.22f), dx + 8.0f, dy, 1.22f, {225, 225, 232, 255});
                dy += 20.0f;
            }
            break;
        }

        if (!found) {
            FontRenderer::draw_text(renderer, "德拉格尼普尔此刻沉眠于暗影之中。", dx, dy, 1.3f, {165, 165, 175, 255});
        }

        float foot_y = box.y + box.h - 42.0f;
        draw_button(renderer, vp, SDL_FRect{box.x + box.w - 208.0f, foot_y, 180.0f, 28.0f}, "[8/X/ESC] 关闭神剑视图", SDLK_ESCAPE, {255, 218, 95, 255});
    }

    static void render_spell_modal(SDL_Renderer* renderer, ViewportState& vp, Registry& reg, const WorldState& state, Entity quick_ben) {
        SDL_FRect box = draw_modal_frame(renderer, vp, 700.0f, 470.0f, {178, 118, 255, 255}, {16, 14, 28, 250});
        float cx = box.x + 28.0f;
        float cy = box.y + 24.0f;
        float inner_w = box.w - 56.0f;

        FontRenderer::draw_text(renderer, "快本 · 沃伦法术栏", cx, cy, 1.65f, {208, 152, 255, 255});
        cy += 28.0f;
        if (quick_ben != NULL_ENTITY && reg.has<WarrenChannelerComponent>(quick_ben)) {
            const auto& wc = reg.get<WarrenChannelerComponent>(quick_ben);
            std::string st = "法门压力：" + std::to_string(static_cast<int32_t>(wc.current_stress)) + "/" +
                             std::to_string(static_cast<int32_t>(wc.max_safe_stress)) +
                             "  |  阿扎斯觉醒：" + std::to_string(static_cast<int32_t>(state.warren.azath_house_alertness)) + "%";
            FontRenderer::draw_text(renderer, st, cx, cy, 1.22f, {150, 222, 255, 255});
        }
        cy += 30.0f;

        const auto& spells = WarrenSystem::ordered_spells();
        for (size_t i = 0; i < spells.size() && i < 4; ++i) {
            const auto& sp = spells[i];
            int32_t cd = 0;
            auto cd_it = state.warren.spell_cooldowns.find(sp.id);
            if (cd_it != state.warren.spell_cooldowns.end()) cd = cd_it->second;
            bool ready = (cd <= 0);
            std::string tgt = (sp.target == SpellTargetType::Self) ? "自身"
                            : ((sp.target == SpellTargetType::Ally) ? "友方" : "敌方");
            std::string title = "[" + std::to_string(i + 1) + "] " + sp.name +
                                " · 目标:" + tgt + " 射程:" + std::to_string(sp.range) +
                                (ready ? "  [就绪]" : ("  [冷却 " + std::to_string(cd) + " 回合]"));

            SDL_FRect row_r{cx, cy, inner_w, 64.0f};
            bool hov = ready && vp.is_hovered(row_r);
            if (!ready) {
                SDL_SetRenderDrawColor(renderer, 22, 20, 30, 230);
            } else if (hov) {
                SDL_SetRenderDrawColor(renderer, 54, 40, 86, 248);
            } else {
                SDL_SetRenderDrawColor(renderer, 30, 24, 50, 235);
            }
            SDL_RenderFillRect(renderer, &row_r);
            if (hov) {
                SDL_SetRenderDrawColor(renderer, 255, 230, 130, 255);
            } else {
                SDL_SetRenderDrawColor(renderer, ready ? 185 : 85, ready ? 122 : 85, ready ? 255 : 100, 230);
            }
            SDL_RenderRect(renderer, &row_r);

            SDL_Keycode rkey = (i == 0) ? SDLK_1 : ((i == 1) ? SDLK_2 : ((i == 2) ? SDLK_3 : SDLK_4));
            vp.ui_buttons.push_back(UiHitBox{row_r.x, row_r.y, row_r.w, row_r.h, static_cast<uint32_t>(rkey), static_cast<int32_t>(i)});
            FontRenderer::draw_text(renderer, HudRenderer::fit_text_width(title, inner_w - 20.0f, 1.3f), cx + 10.0f, cy + 8.0f, 1.3f,
                                    ready ? (hov ? SDL_Color{255, 246, 205, 255} : SDL_Color{250, 240, 255, 255}) : SDL_Color{140, 140, 152, 255});
            FontRenderer::draw_text(renderer, HudRenderer::fit_text_width(sp.description, inner_w - 20.0f, 1.12f), cx + 10.0f, cy + 34.0f, 1.12f, {185, 198, 222, 255});
            cy += 72.0f;
        }

        float foot_y = box.y + box.h - 40.0f;
        FontRenderer::draw_text(renderer, "点击法术行或按 [1~4] 施放", cx, foot_y + 6.0f, 1.18f, {165, 178, 202, 255});
        draw_button(renderer, vp, SDL_FRect{box.x + box.w - 156.0f, foot_y, 128.0f, 26.0f}, "[ESC] 关闭", SDLK_ESCAPE, {210, 175, 255, 255});
    }

    static void render_crafting_modal(SDL_Renderer* renderer, ViewportState& vp, Registry& reg, Entity kalam) {
        SDL_FRect box = draw_modal_frame(renderer, vp, 720.0f, 590.0f, {255, 150, 40, 255}, {15, 18, 26, 250});
        float cx = box.x + 28.0f;
        float cy = box.y + 22.0f;
        float inner_w = box.w - 56.0f;

        FontRenderer::draw_text(renderer, "莫兰斯军火炼金工坊", cx, cy, 1.65f, {255, 155, 50, 255});
        cy += 26.0f;
        FontRenderer::draw_text(renderer, "以蓝火残渣与莫兰斯甲壳锻造高爆炼金弹药", cx, cy, 1.2f, {0, 229, 255, 255});
        cy += 28.0f;

        if (kalam != NULL_ENTITY && reg.has<InventoryComponent>(kalam)) {
            const auto& inv = reg.get<InventoryComponent>(kalam);
            int chitin = inv.count_item("mat_moranth_chitin");
            int sulfur = inv.count_item("mat_sulfur_crystal");
            int blue_fire = inv.count_item("mat_blue_fire_residue");
            int fuse = inv.count_item("mat_quick_fuse");

            std::string mat_str = "库存原料：莫兰斯甲壳 " + std::to_string(chitin) +
                                  " | 硫磺结晶 " + std::to_string(sulfur) +
                                  " | 蓝火残渣 " + std::to_string(blue_fire) +
                                  " | 炼金引信 " + std::to_string(fuse);
            FontRenderer::draw_text(renderer, HudRenderer::fit_text_width(mat_str, inner_w, 1.18f), cx, cy, 1.18f, {215, 232, 195, 255});
            cy += 28.0f;
        }

        FontRenderer::draw_text(renderer, "可锻造配方（点击或按 [1~4] 合成）", cx, cy, 1.28f, {255, 218, 95, 255});
        cy += 24.0f;

        auto recipes = MoranthCraftingSystem::get_all_recipes();
        for (size_t i = 0; i < recipes.size(); ++i) {
            const auto& r = recipes[i];
            bool can = (kalam != NULL_ENTITY) && MoranthCraftingSystem::can_craft(kalam, r.type, reg);
            SDL_FRect row_r{cx, cy, inner_w, 60.0f};
            bool hov = can && vp.is_hovered(row_r);

            if (!can) {
                SDL_SetRenderDrawColor(renderer, 20, 24, 30, 225);
            } else if (hov) {
                SDL_SetRenderDrawColor(renderer, 52, 46, 36, 248);
            } else {
                SDL_SetRenderDrawColor(renderer, 28, 34, 46, 232);
            }
            SDL_RenderFillRect(renderer, &row_r);
            if (hov) {
                SDL_SetRenderDrawColor(renderer, 255, 230, 125, 255);
            } else {
                SDL_SetRenderDrawColor(renderer, can ? 255 : 85, can ? 160 : 85, can ? 55 : 95, 225);
            }
            SDL_RenderRect(renderer, &row_r);

            SDL_Keycode rkey = (i == 0) ? SDLK_1 : ((i == 1) ? SDLK_2 : ((i == 2) ? SDLK_3 : SDLK_4));
            vp.ui_buttons.push_back(UiHitBox{row_r.x, row_r.y, row_r.w, row_r.h, static_cast<uint32_t>(rkey), static_cast<int32_t>(i)});

            std::string key_str = "[" + std::to_string(i + 1) + "] " + r.name + (can ? "  [可锻造]" : "  [材料不足]");
            FontRenderer::draw_text(renderer, HudRenderer::fit_text_width(key_str, inner_w - 18.0f, 1.3f), cx + 10.0f, cy + 5.0f, 1.3f,
                                    can ? SDL_Color{255, 248, 230, 255} : SDL_Color{135, 138, 148, 255});

            std::string req_str = "消耗：";
            for (size_t k = 0; k < r.required_materials.size(); ++k) {
                req_str += r.required_materials[k].material_id + " x" + std::to_string(r.required_materials[k].quantity);
                if (k + 1 < r.required_materials.size()) req_str += "，";
            }
            FontRenderer::draw_text(renderer, HudRenderer::fit_text_width(req_str, inner_w - 18.0f, 1.08f), cx + 10.0f, cy + 25.0f, 1.08f, {178, 182, 192, 255});
            FontRenderer::draw_text(renderer, HudRenderer::fit_text_width("效果：" + r.description, inner_w - 18.0f, 1.08f), cx + 10.0f, cy + 41.0f, 1.08f, {145, 195, 232, 255});
            cy += 68.0f;
        }

        float foot_y = box.y + box.h - 40.0f;
        draw_button(renderer, vp, SDL_FRect{box.x + box.w - 172.0f, foot_y, 144.0f, 26.0f}, "[C/ESC] 关闭工坊", SDLK_ESCAPE, {255, 215, 95, 255});
    }

    static void render_chronicle_modal(SDL_Renderer* renderer, ViewportState& vp, const WorldState& state) {
        SDL_FRect box = draw_modal_frame(renderer, vp, 780.0f, 640.0f, {218, 165, 32, 255}, {14, 18, 28, 250});
        float cx = box.x + 26.0f;
        float cy = box.y + 22.0f;
        float inner_w = box.w - 52.0f;

        FontRenderer::draw_text(renderer, "《月之花园》多视角群像编年史", cx, cy, 1.65f, {255, 218, 90, 255});
        cy += 30.0f;

        // 4 个可点击群像视角切换标签（支持悬停高亮与直接点击切换）
        const NarrativePov povs[4] = {
            NarrativePov::Kalam_Bridgeburners,
            NarrativePov::Paran_AdjunctTrail,
            NarrativePov::Crokus_PhoenixInn,
            NarrativePov::Rake_MoonsSpawn
        };
        const SDL_Keycode pkeys[4] = {SDLK_1, SDLK_2, SDLK_3, SDLK_4};
        constexpr float tab_gap = 6.0f;
        float tw = (inner_w - tab_gap * 3.0f) / 4.0f;
        for (int i = 0; i < 4; ++i) {
            float tx = cx + static_cast<float>(i) * (tw + tab_gap);
            bool active = (state.narrative.active_pov == povs[i]);
            SDL_FRect tr{tx, cy, tw, 26.0f};
            bool hov = vp.is_hovered(tr);
            SDL_SetRenderDrawColor(renderer,
                                   active ? 44 : (hov ? 34 : 22),
                                   active ? 70 : (hov ? 50 : 28),
                                   active ? 106 : (hov ? 74 : 42), 245);
            SDL_RenderFillRect(renderer, &tr);
            SDL_SetRenderDrawColor(renderer,
                                   (active || hov) ? 255 : 90,
                                   (active || hov) ? 218 : 118,
                                   (active || hov) ? 85 : 148, 255);
            SDL_RenderRect(renderer, &tr);
            std::string lbl = "[" + std::to_string(i + 1) + "] " + NarrativeSystem::pov_short_label(povs[i]);
            FontRenderer::draw_text(renderer, HudRenderer::fit_text_width(lbl, tw - 12.0f, 1.18f), tx + 6.0f, cy + 5.0f, 1.18f,
                                    active ? SDL_Color{255, 232, 122, 255} : SDL_Color{190, 205, 222, 255});
            vp.ui_buttons.push_back(UiHitBox{tx, cy, tw, 26.0f, static_cast<uint32_t>(pkeys[i]), i});
        }
        cy += 34.0f;

        FontRenderer::draw_text(renderer, HudRenderer::fit_text_width(NarrativeSystem::pov_tactical_insight(state.narrative.active_pov), inner_w, 1.18f),
                                cx, cy, 1.18f, {135, 230, 255, 255});
        cy += 22.0f;

        const auto& nv = state.narrative;
        std::string flags1 = std::string("事件链 · 洛恩精魄:") + (nv.lorn_finnest_planted ? "已触发" : "未触发")
                           + " | 雷克立约:" + (nv.rake_pact_sealed ? "已立约" : "未立约")
                           + " | 克鲁普大梦:" + (nv.kruppe_dream_council ? "已揭露" : "未触发");
        std::string flags2 = std::string("         沃尔坎停火:") + (nv.vorcan_guild_truce ? "已同盟" : "未同盟")
                           + " | 奥彭硬币:" + (nv.crokus_coin_flipped ? "已翻转" : "未翻转")
                           + " | 终局:" + NarrativeSystem::get_ending_title(nv.unlocked_ending);
        FontRenderer::draw_text(renderer, HudRenderer::fit_text_width(flags1, inner_w, 1.12f), cx, cy, 1.12f, {220, 232, 192, 255});
        cy += 18.0f;
        FontRenderer::draw_text(renderer, HudRenderer::fit_text_width(flags2, inner_w, 1.12f), cx, cy, 1.12f, {220, 212, 178, 255});
        cy += 24.0f;

        FontRenderer::draw_text(renderer, "群像编年史记录（最近 7 条）", cx, cy, 1.25f, {180, 198, 218, 255});
        cy += 20.0f;

        size_t total = nv.chronicle.size();
        size_t start_idx = (total > 7) ? (total - 7) : 0;
        float list_bottom = box.y + box.h - 52.0f;
        for (size_t i = start_idx; i < total && (cy + 36.0f) <= list_bottom; ++i) {
            const auto& ce = nv.chronicle[i];
            std::string hdr = "[" + NarrativeSystem::pov_short_label(ce.pov) + "] 《" + ce.title + "》（回合 " + std::to_string(ce.tick) + "）";
            FontRenderer::draw_text(renderer, HudRenderer::fit_text_width(hdr, inner_w - 8.0f, 1.18f), cx + 4.0f, cy, 1.18f, {255, 226, 112, 255});
            cy += 17.0f;
            FontRenderer::draw_text(renderer, HudRenderer::fit_text_width("  " + ce.text, inner_w - 8.0f, 1.08f), cx + 4.0f, cy, 1.08f, {215, 222, 232, 255});
            cy += 22.0f;
        }

        float foot_y = box.y + box.h - 40.0f;
        FontRenderer::draw_text(renderer, "点击标签或按 [1~4] 切换视角", cx, foot_y + 6.0f, 1.15f, {165, 180, 200, 255});
        draw_button(renderer, vp, SDL_FRect{box.x + box.w - 172.0f, foot_y, 146.0f, 26.0f}, "[J/ESC] 关闭编年史", SDLK_ESCAPE, {255, 218, 95, 255});
    }

    static void render_epilogue_modal(SDL_Renderer* renderer, ViewportState& vp, const WorldState& state) {
        SDL_FRect box = draw_modal_frame(renderer, vp, 720.0f, 450.0f, {0, 225, 255, 255}, {12, 14, 24, 252});
        float ex = box.x + 28.0f;
        float ey = box.y + 26.0f;
        float inner_w = box.w - 56.0f;

        FontRenderer::draw_text(renderer, "达鲁基斯坦终章 · 分支结局", ex, ey, 1.7f, {0, 229, 255, 255});
        ey += 34.0f;
        FontRenderer::draw_text(renderer, HudRenderer::fit_text_width(NarrativeSystem::get_ending_title(state.narrative.unlocked_ending), inner_w, 1.48f),
                                ex, ey, 1.48f, {255, 218, 90, 255});
        ey += 34.0f;

        auto lines = NarrativeSystem::get_ending_epilogue(state.narrative.unlocked_ending);
        for (const auto& line : lines) {
            FontRenderer::draw_text(renderer, HudRenderer::fit_text_width(line, inner_w, 1.22f), ex, ey, 1.22f, {235, 238, 244, 255});
            ey += 30.0f;
        }

        float foot_y = box.y + box.h - 44.0f;
        draw_button(renderer, vp, SDL_FRect{ex, foot_y, 200.0f, 28.0f}, "[J] 查看群像编年史", SDLK_J, {255, 218, 95, 255});
        draw_button(renderer, vp, SDL_FRect{box.x + box.w - 178.0f, foot_y, 150.0f, 28.0f}, "[ESC] 关闭终章", SDLK_ESCAPE, {145, 228, 255, 255});
    }

    static void render_game_over_modal(SDL_Renderer* renderer, ViewportState& vp) {
        SDL_FRect box = draw_modal_frame(renderer, vp, 540.0f, 230.0f, {255, 68, 68, 255}, {28, 10, 14, 252}, 200);
        float gx = box.x + 28.0f;
        float gy = box.y + 28.0f;
        float inner_w = box.w - 56.0f;

        FontRenderer::draw_text(renderer, "焚桥者阵亡 · 潜入失败", gx, gy, 1.65f, {255, 90, 90, 255});
        gy += 42.0f;
        FontRenderer::draw_text(renderer, HudRenderer::fit_text_width("卡拉姆在达鲁基斯坦的夜色中倒下，蓝火之城陷入未知的命运。", inner_w, 1.2f),
                                gx, gy, 1.2f, {235, 235, 242, 255});

        float foot_y = box.y + box.h - 48.0f;
        draw_button(renderer, vp, SDL_FRect{gx, foot_y, 220.0f, 30.0f}, "[F9] 读取快速存档", SDLK_F9, {255, 218, 95, 255});
        draw_button(renderer, vp, SDL_FRect{gx + 236.0f, foot_y, 240.0f, 30.0f}, "[R] 从自动存档重开", SDLK_R, {140, 235, 165, 255});
    }

    static void render_title_screen(SDL_Renderer* renderer, ViewportState& vp, float pulse) {
        SDL_FRect card = draw_modal_frame(renderer, vp, 680.0f, 520.0f, {218, 172, 52, 255}, {12, 18, 30, 244}, 196);
        float bx = card.x;
        float by = card.y;
        float box_w = card.w;
        float box_h = card.h;

        // 内层蓝火脉冲框
        uint8_t glow_b = static_cast<uint8_t>(std::clamp(190.0f + 55.0f * std::sin(pulse * 2.4f), 0.0f, 255.0f));
        SDL_FRect inner{bx + 6.0f, by + 6.0f, box_w - 12.0f, box_h - 12.0f};
        SDL_SetRenderDrawColor(renderer, 0, glow_b, 255, 165);
        SDL_RenderRect(renderer, &inner);

        float cx = bx + 36.0f;
        float cy = by + 32.0f;
        FontRenderer::draw_text(renderer, "MALAZAN: GARDENS OF THE MOON", cx, cy, 2.05f, {245, 212, 118, 255});
        cy += 34.0f;
        FontRenderer::draw_text(renderer, "《玛拉赞陨落之书：月之花园》· 达鲁基斯坦战术核心", cx, cy, 1.42f, {0, 229, 255, 255});
        cy += 26.0f;
        FontRenderer::draw_text(renderer, "蓝火之夜，焚桥者第九小队潜入青石屋脊，暗影、爪牙与古神正在苏醒。", cx, cy, 1.18f, {195, 210, 228, 255});
        cy += 36.0f;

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
            bool hov = !vp.show_help_modal && items[i].enabled && vp.is_hovered(br);
            if (!items[i].enabled) {
                SDL_SetRenderDrawColor(renderer, 16, 20, 28, 235);
            } else if (hov) {
                SDL_SetRenderDrawColor(renderer, 34, 52, 82, 248);
            } else {
                SDL_SetRenderDrawColor(renderer, 22, 32, 50, 238);
            }
            SDL_RenderFillRect(renderer, &br);

            if (hov) {
                SDL_SetRenderDrawColor(renderer, 255, 232, 128, 255);
            } else {
                SDL_SetRenderDrawColor(renderer, items[i].accent.r, items[i].accent.g, items[i].accent.b, items[i].enabled ? 220 : 100);
            }
            SDL_RenderRect(renderer, &br);

            FontRenderer::draw_text(renderer, items[i].label, cx + 16.0f, cy + 10.0f, 1.42f, hov ? SDL_Color{255, 246, 205, 255} : items[i].accent);
            FontRenderer::draw_text(renderer, items[i].sub, cx + 16.0f, cy + 33.0f, 1.08f, {175, 192, 212, 255});
            vp.ui_buttons.push_back(UiHitBox{br.x, br.y, br.w, br.h, static_cast<uint32_t>(items[i].key), i});
            cy += btn_h + 12.0f;
        }

        if (!vp.title_notice.empty()) {
            FontRenderer::draw_text(renderer, vp.title_notice, cx, cy + 4.0f, 1.18f, {255, 145, 95, 255});
        }

        FontRenderer::draw_text(renderer, "鼠标左键点击或按对应快捷键选择  |  游戏中随时按 [F1] 打开操作帮助",
                                cx, by + box_h - 30.0f, 1.12f, {155, 175, 200, 255});
    }

    static void render_help_modal(SDL_Renderer* renderer, ViewportState& vp) {
        SDL_FRect box = draw_modal_frame(renderer, vp, 820.0f, 590.0f, {0, 215, 255, 255}, {14, 20, 32, 250}, 180);
        float bx = box.x;
        float by = box.y;
        float box_w = box.w;
        float box_h = box.h;

        float pad = 26.0f;
        float lx = bx + pad;
        float rx = bx + box_w * 0.50f + 8.0f;
        float y = by + 22.0f;

        FontRenderer::draw_text(renderer, "达鲁基斯坦操作指南与核心机制（[F1] / [ESC] 关闭）", lx, y, 1.55f, {255, 218, 95, 255});
        y += 32.0f;

        float ly = y;
        FontRenderer::draw_text(renderer, "移动、立体层级与探索", lx, ly, 1.32f, {0, 229, 255, 255});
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
            FontRenderer::draw_text(renderer, line, lx + 4.0f, ly, 1.12f, {225, 232, 240, 255});
            ly += 19.0f;
        }

        ly += 14.0f;
        FontRenderer::draw_text(renderer, "焚桥者小队协同战术", lx, ly, 1.32f, {120, 240, 155, 255});
        ly += 22.0f;
        const char* squad_lines[] = {
            "[Y] 或点击小队卡片 : 切换主控（卡拉姆 / 快本 / 费德勒）",
            "[K] : 消耗 100 合击槽发动三人合击终结技",
            "[H] : 进入警戒伏击姿态（敌入射程自动截击）",
            "[T] : 切换阵型（楔形突击 / 交叉掩护 / 暗影潜行）",
            "[L] : 屋顶高空狙击（居高临下高爆击）",
            "[R] : 费德勒与快本协同压制掩护",
            "[U] : 拾取地面战利品  |  [B] : 触发当前区块遭遇战"
        };
        for (const char* line : squad_lines) {
            FontRenderer::draw_text(renderer, line, lx + 4.0f, ly, 1.12f, {225, 232, 240, 255});
            ly += 19.0f;
        }

        float ry = y;
        FontRenderer::draw_text(renderer, "沃伦法术、暗杀与莫兰斯军火", rx, ry, 1.32f, {210, 155, 255, 255});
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
            FontRenderer::draw_text(renderer, line, rx + 4.0f, ry, 1.12f, {225, 232, 240, 255});
            ry += 19.0f;
        }

        ry += 14.0f;
        FontRenderer::draw_text(renderer, "叙事、存档与系统快捷键", rx, ry, 1.32f, {255, 200, 145, 255});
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
            FontRenderer::draw_text(renderer, line, rx + 4.0f, ry, 1.12f, {225, 232, 240, 255});
            ry += 19.0f;
        }

        float foot_y = by + box_h - 42.0f;
        draw_button(renderer, vp, SDL_FRect{bx + box_w - 176.0f, foot_y, 150.0f, 28.0f}, "[ESC] 关闭帮助", SDLK_ESCAPE, {255, 225, 110, 255});

        FontRenderer::draw_text(renderer, "提示：卡拉姆开局自带 3 回合隐匿，发动攻击或施法会现形；鼠标悬停地图格可查看战术情报。",
                                lx, foot_y + 6.0f, 1.12f, {165, 195, 225, 255});
    }
};

} // namespace Malazan
