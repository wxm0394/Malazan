#pragma once
#include "Core/Types.hpp"
#include "Items/Item.hpp"
#include <algorithm>
#include <vector>
#include <optional>
#include <string>

namespace Malazan {

struct InventoryComponent {
    std::optional<Item> equipped_main_hand{std::nullopt};
    std::optional<Item> equipped_off_hand{std::nullopt};
    std::optional<Item> equipped_armor{std::nullopt};
    std::optional<Item> equipped_relic{std::nullopt};
    std::vector<Item> backpack;
    size_t max_capacity{24};

    bool add_item(Item item) {
        if (backpack.size() >= max_capacity) {
            return false;
        }
        backpack.push_back(std::move(item));
        return true;
    }

    void equip(Item item) {
        if (item.category == ItemCategory::Weapon) {
            equipped_main_hand = std::move(item);
        } else if (item.category == ItemCategory::Armor) {
            equipped_armor = std::move(item);
        } else if (item.category == ItemCategory::Relic) {
            equipped_relic = std::move(item);
        } else {
            equipped_off_hand = std::move(item);
        }
    }

    bool remove_item(size_t index) {
        if (index >= backpack.size()) return false;
        backpack.erase(backpack.begin() + static_cast<std::ptrdiff_t>(index));
        return true;
    }

    bool equip_main_hand(size_t backpack_index) {
        if (backpack_index >= backpack.size()) return false;
        if (backpack[backpack_index].category != ItemCategory::Weapon) return false;

        Item to_equip = std::move(backpack[backpack_index]);
        backpack.erase(backpack.begin() + static_cast<std::ptrdiff_t>(backpack_index));

        if (equipped_main_hand.has_value()) {
            backpack.push_back(std::move(*equipped_main_hand));
        }
        equipped_main_hand = std::move(to_equip);
        return true;
    }

    bool equip_off_hand(size_t backpack_index) {
        if (backpack_index >= backpack.size()) return false;
        if (backpack[backpack_index].category != ItemCategory::Weapon &&
            backpack[backpack_index].category != ItemCategory::Armor) return false;

        Item to_equip = std::move(backpack[backpack_index]);
        backpack.erase(backpack.begin() + static_cast<std::ptrdiff_t>(backpack_index));

        if (equipped_off_hand.has_value()) {
            backpack.push_back(std::move(*equipped_off_hand));
        }
        equipped_off_hand = std::move(to_equip);
        return true;
    }

    bool equip_armor(size_t backpack_index) {
        if (backpack_index >= backpack.size()) return false;
        if (backpack[backpack_index].category != ItemCategory::Armor) return false;

        Item to_equip = std::move(backpack[backpack_index]);
        backpack.erase(backpack.begin() + static_cast<std::ptrdiff_t>(backpack_index));

        if (equipped_armor.has_value()) {
            backpack.push_back(std::move(*equipped_armor));
        }
        equipped_armor = std::move(to_equip);
        return true;
    }

    bool equip_relic(size_t backpack_index) {
        if (backpack_index >= backpack.size()) return false;
        if (backpack[backpack_index].category != ItemCategory::Relic) return false;

        Item to_equip = std::move(backpack[backpack_index]);
        backpack.erase(backpack.begin() + static_cast<std::ptrdiff_t>(backpack_index));

        if (equipped_relic.has_value()) {
            backpack.push_back(std::move(*equipped_relic));
        }
        equipped_relic = std::move(to_equip);
        return true;
    }

    [[nodiscard]] bool has_otataral_equipped() const {
        if (equipped_main_hand.has_value() && equipped_main_hand->has_otataral) return true;
        if (equipped_off_hand.has_value() && equipped_off_hand->has_otataral) return true;
        if (equipped_armor.has_value() && equipped_armor->has_otataral) return true;
        if (equipped_relic.has_value() && equipped_relic->has_otataral) return true;
        return false;
    }

    [[nodiscard]] float get_max_otataral_radius() const {
        float r = 0.0f;
        if (equipped_main_hand.has_value() && equipped_main_hand->has_otataral) {
            r = std::max(r, equipped_main_hand->otataral_radius);
        }
        if (equipped_off_hand.has_value() && equipped_off_hand->has_otataral) {
            r = std::max(r, equipped_off_hand->otataral_radius);
        }
        if (equipped_armor.has_value() && equipped_armor->has_otataral) {
            r = std::max(r, equipped_armor->otataral_radius);
        }
        if (equipped_relic.has_value() && equipped_relic->has_otataral) {
            r = std::max(r, equipped_relic->otataral_radius);
        }
        return r;
    }

    [[nodiscard]] int32_t get_total_weapon_damage() const {
        int32_t total = 0;
        if (equipped_main_hand.has_value()) total += equipped_main_hand->damage;
        if (equipped_off_hand.has_value()) total += equipped_off_hand->damage / 3;
        return total;
    }

    [[nodiscard]] int32_t get_total_armor_bonus() const {
        int32_t total = 0;
        if (equipped_main_hand.has_value()) total += equipped_main_hand->armor_bonus;
        if (equipped_off_hand.has_value()) total += equipped_off_hand->armor_bonus;
        if (equipped_armor.has_value()) total += equipped_armor->armor_bonus;
        if (equipped_relic.has_value()) total += equipped_relic->armor_bonus;
        return total;
    }

    [[nodiscard]] int32_t get_total_crit_chance_pct() const {
        int32_t total = 0;
        if (equipped_main_hand.has_value()) total += equipped_main_hand->crit_chance_pct;
        if (equipped_off_hand.has_value()) total += equipped_off_hand->crit_chance_pct;
        if (equipped_armor.has_value()) total += equipped_armor->crit_chance_pct;
        if (equipped_relic.has_value()) total += equipped_relic->crit_chance_pct;
        return std::min(total, 85);
    }

    [[nodiscard]] int32_t get_total_stealth_bonus() const {
        int32_t total = 0;
        if (equipped_main_hand.has_value()) total += equipped_main_hand->stealth_bonus;
        if (equipped_off_hand.has_value()) total += equipped_off_hand->stealth_bonus;
        if (equipped_armor.has_value()) total += equipped_armor->stealth_bonus;
        if (equipped_relic.has_value()) total += equipped_relic->stealth_bonus;
        return total;
    }

    [[nodiscard]] float get_total_warren_power_bonus() const {
        float total = 0.0f;
        if (equipped_main_hand.has_value()) total += equipped_main_hand->warren_power_bonus;
        if (equipped_off_hand.has_value()) total += equipped_off_hand->warren_power_bonus;
        if (equipped_armor.has_value()) total += equipped_armor->warren_power_bonus;
        if (equipped_relic.has_value()) total += equipped_relic->warren_power_bonus;
        return total;
    }

    [[nodiscard]] int32_t count_item(const std::string& item_id) const {
        int32_t total = 0;
        for (const auto& item : backpack) {
            if (item.id == item_id) {
                total += std::max(1, item.charges);
            }
        }
        return total;
    }
};

} // namespace Malazan
