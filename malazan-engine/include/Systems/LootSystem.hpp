#pragma once
#include "Core/ECS.hpp"
#include "Core/WorldState.hpp"
#include "Components/Components.hpp"
#include "Components/BossComponent.hpp"
#include "Components/OtataralComponent.hpp"
#include "Components/InventoryComponent.hpp"
#include "Items/Item.hpp"
#include "Systems/VfxSystem.hpp"
#include <algorithm>
#include <random>
#include <string>
#include <vector>

namespace Malazan {

class LootSystem {
public:
    // 为装备附加词条并强化数值与名称前缀
    static void apply_affix(Item& item, ItemAffix affix) {
        if (affix == ItemAffix::None) return;
        item.affix = affix;

        std::string prefix = "【" + item_affix_to_string(affix) + "】";
        if (item.name.find(prefix) == std::string::npos) {
            item.name = prefix + item.name;
        }

        switch (affix) {
            case ItemAffix::OtataralTempered:
                item.has_otataral = true;
                item.otataral_radius = std::max(item.otataral_radius, 3.0f);
                item.damage += 6;
                break;
            case ItemAffix::ShadowVeiled:
                item.stealth_bonus += 25;
                item.crit_chance_pct += 15;
                break;
            case ItemAffix::MoranthReinforced:
                item.armor_bonus += 10;
                item.max_hp_bonus += 15;
                break;
            case ItemAffix::WarrenConductive:
                item.warren_power_bonus += 0.25f;
                item.crit_chance_pct += 10;
                break;
            case ItemAffix::JaghutFrostbitten:
                item.damage += 12;
                item.armor_bonus += 5;
                break;
            case ItemAffix::TisteNightforged:
                item.damage += 16;
                item.crit_chance_pct += 20;
                item.stealth_bonus += 15;
                break;
            default:
                break;
        }
    }

    // 敌人阵亡时按身份/阵营/Boss 权重掉落带词条战利品到地面
    static std::vector<GroundLoot> roll_enemy_loot(
        Entity victim,
        Registry& reg,
        WorldState& state,
        std::vector<std::string>& out_logs
    ) {
        std::vector<GroundLoot> spawned;
        if (victim == NULL_ENTITY || !reg.has<ActorComponent>(victim) || !reg.has<PositionComponent>(victim)) {
            return spawned;
        }

        const auto& actor = reg.get<ActorComponent>(victim);
        const auto& pos = reg.get<PositionComponent>(victim);

        auto push_drop = [&](Item item) {
            GroundLoot gl{
                .drop_id = state.loot.next_drop_id++,
                .sector = pos.sector,
                .coord = pos.coord,
                .elevation = pos.elevation,
                .item = std::move(item),
                .source_name = actor.name
            };
            state.loot.total_drops_generated++;
            out_logs.push_back(
                "【战利品掉落】" + actor.name + " 倒下并遗落了 [" +
                item_rarity_to_string(gl.item.rarity) + "] " + gl.item.name +
                " (词条: " + item_affix_to_string(gl.item.affix) + ") @ (" +
                std::to_string(pos.coord.x) + "," + std::to_string(pos.coord.y) + ")"
            );
            VfxSystem::spawn_hit_sparks(state, pos.sector, pos.coord, pos.elevation, true);
            VfxSystem::spawn_floating_text(state, pos.sector, pos.coord, pos.elevation,
                                           "掉落: " + item_rarity_to_string(gl.item.rarity),
                                           255, 220, 80, 1.5f);
            state.loot.ground_drops.push_back(gl);
            spawned.push_back(std::move(gl));
        };

        // 1. 首领与传奇原著目标必定掉落专属高阶装备
        if (reg.has<JaghutTyrantComponent>(victim)) {
            Item amulet = ItemFactory::create_jaghut_frost_amulet();
            apply_affix(amulet, ItemAffix::JaghutFrostbitten);
            push_drop(std::move(amulet));
            push_drop(ItemFactory::create_moranth_cusser());
            return spawned;
        }

        if (actor.name.find("洛恩") != std::string::npos ||
            (actor.faction == Faction::ImperialClaw && reg.has<OtataralComponent>(victim))) {
            Item sword = ItemFactory::create_adjunct_otataral_sword();
            apply_affix(sword, ItemAffix::OtataralTempered);
            push_drop(std::move(sword));
            return spawned;
        }

        if (actor.faction == Faction::ShadowThrone || actor.name.find("暗影猎犬") != std::string::npos) {
            Item fang = ItemFactory::create_hound_shadow_fang();
            apply_affix(fang, ItemAffix::TisteNightforged);
            push_drop(std::move(fang));
            return spawned;
        }

        // 2. 常规阵营敌军使用确定性 RNG 生成词条战利品
        uint32_t roll = static_cast<uint32_t>(state.ai_rng() % 100);
        if (actor.faction == Faction::ImperialClaw) {
            if (roll < 55) {
                Item blade = ItemFactory::create_claw_shadow_stiletto();
                if (roll < 25) apply_affix(blade, ItemAffix::ShadowVeiled);
                else apply_affix(blade, ItemAffix::OtataralTempered);
                push_drop(std::move(blade));
            } else {
                Item vest = ItemFactory::create_moranth_carapace_vest();
                apply_affix(vest, ItemAffix::MoranthReinforced);
                push_drop(std::move(vest));
            }
        } else if (actor.faction == Faction::CityAssassinsGuild) {
            Item cloak = ItemFactory::create_guild_night_cloak();
            apply_affix(cloak, ItemAffix::ShadowVeiled);
            push_drop(std::move(cloak));
        } else if (actor.faction == Faction::TlanImass) {
            Item flint = ItemFactory::create_tlan_flint_sword();
            apply_affix(flint, ItemAffix::WarrenConductive);
            push_drop(std::move(flint));
        } else {
            push_drop(ItemFactory::create_denul_draught());
        }

        return spawned;
    }

    // 拾取指定半径内的同区块地面战利品
    static int32_t pickup_loot_at(
        Entity looter,
        Registry& reg,
        WorldState& state,
        int32_t radius = 1,
        std::vector<std::string>* out_logs = nullptr
    ) {
        if (looter == NULL_ENTITY || !reg.has<PositionComponent>(looter) || !reg.has<InventoryComponent>(looter)) {
            return 0;
        }

        const auto& pos = reg.get<PositionComponent>(looter);
        auto& inv = reg.get<InventoryComponent>(looter);
        int32_t picked = 0;

        std::vector<GroundLoot> remaining;
        remaining.reserve(state.loot.ground_drops.size());

        for (auto& drop : state.loot.ground_drops) {
            if (drop.sector == pos.sector && pos.coord.manhattan_dist(drop.coord) <= radius) {
                if (inv.add_item(drop.item)) {
                    picked++;
                    state.loot.total_items_looted++;
                    if (out_logs) {
                        out_logs->push_back("【拾取战利品】收入行囊: " + drop.item.name +
                                            " (来自 " + drop.source_name + ")");
                    }
                    continue;
                } else if (out_logs) {
                    out_logs->push_back("【行囊已满】无法拾取 " + drop.item.name);
                }
            }
            remaining.push_back(std::move(drop));
        }

        state.loot.ground_drops = std::move(remaining);
        return picked;
    }

    // 从行囊中自动换装更高伤害主手武器、更高护甲防具与圣物
    static int32_t auto_equip_best_gear(
        Entity actor_ent,
        Registry& reg,
        std::vector<std::string>* out_logs = nullptr
    ) {
        if (actor_ent == NULL_ENTITY || !reg.has<InventoryComponent>(actor_ent)) return 0;
        auto& inv = reg.get<InventoryComponent>(actor_ent);
        int32_t changes = 0;

        // 1. 最优主手武器
        int32_t best_weapon_idx = -1;
        int32_t best_weapon_score = inv.equipped_main_hand.has_value()
            ? (inv.equipped_main_hand->damage * 10 + inv.equipped_main_hand->crit_chance_pct)
            : -1;
        for (size_t i = 0; i < inv.backpack.size(); ++i) {
            if (inv.backpack[i].category == ItemCategory::Weapon) {
                int32_t score = inv.backpack[i].damage * 10 + inv.backpack[i].crit_chance_pct;
                if (score > best_weapon_score) {
                    best_weapon_score = score;
                    best_weapon_idx = static_cast<int32_t>(i);
                }
            }
        }
        if (best_weapon_idx >= 0) {
            std::string name = inv.backpack[static_cast<size_t>(best_weapon_idx)].name;
            if (inv.equip_main_hand(static_cast<size_t>(best_weapon_idx))) {
                changes++;
                if (out_logs) out_logs->push_back("【自动换装】主手装备: " + name);
            }
        }

        // 2. 最优护甲
        int32_t best_armor_idx = -1;
        int32_t best_armor_score = inv.equipped_armor.has_value()
            ? (inv.equipped_armor->armor_bonus * 10 + inv.equipped_armor->stealth_bonus)
            : -1;
        for (size_t i = 0; i < inv.backpack.size(); ++i) {
            if (inv.backpack[i].category == ItemCategory::Armor) {
                int32_t score = inv.backpack[i].armor_bonus * 10 + inv.backpack[i].stealth_bonus;
                if (score > best_armor_score) {
                    best_armor_score = score;
                    best_armor_idx = static_cast<int32_t>(i);
                }
            }
        }
        if (best_armor_idx >= 0) {
            std::string name = inv.backpack[static_cast<size_t>(best_armor_idx)].name;
            if (inv.equip_armor(static_cast<size_t>(best_armor_idx))) {
                changes++;
                if (out_logs) out_logs->push_back("【自动换装】护甲装备: " + name);
            }
        }

        // 3. 最优圣物
        int32_t best_relic_idx = -1;
        int32_t best_relic_score = inv.equipped_relic.has_value()
            ? (inv.equipped_relic->armor_bonus * 10 + static_cast<int32_t>(inv.equipped_relic->warren_power_bonus * 100.0f))
            : -1;
        for (size_t i = 0; i < inv.backpack.size(); ++i) {
            if (inv.backpack[i].category == ItemCategory::Relic) {
                int32_t score = inv.backpack[i].armor_bonus * 10 + static_cast<int32_t>(inv.backpack[i].warren_power_bonus * 100.0f);
                if (score > best_relic_score) {
                    best_relic_score = score;
                    best_relic_idx = static_cast<int32_t>(i);
                }
            }
        }
        if (best_relic_idx >= 0) {
            std::string name = inv.backpack[static_cast<size_t>(best_relic_idx)].name;
            if (inv.equip_relic(static_cast<size_t>(best_relic_idx))) {
                changes++;
                if (out_logs) out_logs->push_back("【自动换装】圣物装备: " + name);
            }
        }

        return changes;
    }
};

} // namespace Malazan
