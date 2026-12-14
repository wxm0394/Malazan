#pragma once
#include "Core/ECS.hpp"
#include "Core/Types.hpp"
#include "Core/json.hpp"
#include "Components/Components.hpp"
#include "Components/InventoryComponent.hpp"
#include "Components/OtataralComponent.hpp"
#include "Components/DragnipurComponent.hpp"
#include "Components/FactionReputationComponent.hpp"
#include "Components/BossComponent.hpp"
#include "Items/Item.hpp"
#include "World/DarujhistanMap.hpp"
#include "World/WorldSector.hpp"
#include "World/HazardSystem.hpp"
#include "Systems/TurnSystem.hpp"
#include "Systems/WarrenSystem.hpp"
#include "Systems/WarrenRiftSystem.hpp"
#include "Systems/SquadTacticsSystem.hpp"
#include "Story/StorylineSystem.hpp"
#include "Systems/DeckOfDragonsSystem.hpp"

#include <chrono>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace Malazan {

using json = nlohmann::json;

class SaveLoadSystem {
public:
    static std::string current_utc_timestamp() {
        auto now = std::chrono::system_clock::now();
        std::time_t t = std::chrono::system_clock::to_time_t(now);
        std::tm utc_tm{};
#if defined(_WIN32)
        gmtime_s(&utc_tm, &t);
#else
        gmtime_r(&t, &utc_tm);
#endif
        std::ostringstream oss;
        oss << std::put_time(&utc_tm, "%Y-%m-%dT%H:%M:%SZ");
        return oss.str();
    }

    static bool save_game(
        const std::string& filepath,
        Registry& reg,
        const DarujhistanMap& map,
        Entity player,
        std::vector<std::string>& out_logs,
        const WorldManager* world = nullptr
    ) {
        try {
            std::filesystem::path p(filepath);
            if (p.has_parent_path()) {
                std::filesystem::create_directories(p.parent_path());
            }

            json root;
            root["engine_version"] = "Malazan-0.5.0-Phase5";
            root["save_timestamp"] = current_utc_timestamp();
            root["global_tick"] = TurnSystem::global_tick_count;
            root["current_act"] = static_cast<uint8_t>(StorylineSystem::current_act);
            root["azath_alertness"] = WarrenSystem::azath_house_alertness;
            root["active_tarot_card"] = DeckOfDragonsSystem::active_card.title;
            root["active_sector"] = static_cast<uint8_t>(world ? world->active_sector_id() : SectorId::PhoenixInnQuarter);

            // 1. 玩家专属数据保存
            if (reg.has<ActorComponent>(player) && reg.has<PositionComponent>(player)) {
                auto& p_actor = reg.get<ActorComponent>(player);
                auto& p_pos = reg.get<PositionComponent>(player);

                json p_json;
                p_json["name"] = p_actor.name;
                p_json["hp"] = p_actor.hp;
                p_json["max_hp"] = p_actor.max_hp;
                p_json["is_alive"] = p_actor.is_alive;
                p_json["x"] = p_pos.coord.x;
                p_json["y"] = p_pos.coord.y;
                p_json["elevation"] = static_cast<uint8_t>(p_pos.elevation);
                p_json["sector"] = static_cast<uint8_t>(p_pos.sector);
                p_json["rooftop_jump_range"] = p_pos.rooftop_jump_range;

                // 背包与装备保存
                if (reg.has<InventoryComponent>(player)) {
                    auto& inv = reg.get<InventoryComponent>(player);
                    if (inv.equipped_main_hand.has_value()) {
                        p_json["equipped_main_hand"] = inv.equipped_main_hand->id;
                    }
                    if (inv.equipped_off_hand.has_value()) {
                        p_json["equipped_off_hand"] = inv.equipped_off_hand->id;
                    }
                    json backpack_arr = json::array();
                    for (const auto& item : inv.backpack) {
                        backpack_arr.push_back({
                            {"id", item.id},
                            {"name", item.name},
                            {"charges", item.charges}
                        });
                    }
                    p_json["backpack"] = backpack_arr;
                }

                // 阵营声望保存
                if (reg.has<FactionReputationComponent>(player)) {
                    auto& rep = reg.get<FactionReputationComponent>(player);
                    json rep_json;
                    for (auto& [fac, val] : rep.standing) {
                        rep_json[std::to_string(static_cast<uint8_t>(fac))] = val;
                    }
                    p_json["faction_standing"] = rep_json;
                }

                root["player"] = p_json;
            }

            // 2. 德拉格尼普尔黑剑世界状态保存
            for (auto [ent, drag, actor] : reg.view<DragnipurComponent, ActorComponent>()) {
                (void)ent;
                json drag_json;
                drag_json["bearer"] = actor.name;
                drag_json["wagon_weight"] = drag.wagon_weight;
                drag_json["chaos_distance"] = drag.chaos_pursuit_distance;
                json souls_arr = json::array();
                for (const auto& s : drag.trapped_souls) {
                    souls_arr.push_back({
                        {"name", s.name},
                        {"former_faction", static_cast<uint8_t>(s.former_faction)},
                        {"combat_power", s.combat_power},
                        {"pull_effort", s.pull_effort}
                    });
                }
                drag_json["trapped_souls"] = souls_arr;
                root["dragnipur"] = drag_json;
                break;
            }

            // 3. 地图状态保存 (坍塌的屋顶)
            json collapsed_arr = json::array();
            for (int32_t y = 0; y < map.height(); ++y) {
                for (int32_t x = 0; x < map.width(); ++x) {
                    Vec2i p_tile{x, y};
                    const auto& r_cell = map.get_cell(p_tile, ElevationLevel::Rooftop);
                    if (r_cell.roof_collapsed) {
                        collapsed_arr.push_back({x, y});
                    }
                }
            }
            root["map_collapsed_roofs"] = collapsed_arr;

            // 4. 灾害系统 (瓦斯气云)
            json gas_arr = json::array();
            for (const auto& g : HazardSystem::active_gas_clouds) {
                gas_arr.push_back({
                    {"x", g.pos.x},
                    {"y", g.pos.y},
                    {"elevation", static_cast<uint8_t>(g.elev)},
                    {"concentration", g.concentration},
                    {"is_combustible", g.is_combustible}
                });
            }
            root["gas_clouds"] = gas_arr;

            // 5. 沃伦裂隙状态
            root["local_planar_stress"] = WarrenRiftSystem::local_planar_stress;
            json rifts_arr = json::array();
            for (const auto& r : WarrenRiftSystem::active_rifts) {
                rifts_arr.push_back({
                    {"x", r.pos.x},
                    {"y", r.pos.y},
                    {"elevation", static_cast<uint8_t>(r.elev)},
                    {"type", static_cast<uint8_t>(r.type)},
                    {"instability", r.instability},
                    {"danger_radius", r.danger_radius},
                    {"demon_spawned", r.demon_spawned},
                    {"is_open", r.is_open}
                });
            }
            root["warren_rifts"] = rifts_arr;

            // 6. 工兵已布设地雷
            json mines_arr = json::array();
            for (const auto& m : SquadTacticsSystem::deployed_mines) {
                mines_arr.push_back({
                    {"x", m.pos.x},
                    {"y", m.pos.y},
                    {"elevation", static_cast<uint8_t>(m.elev)},
                    {"damage", m.damage},
                    {"trigger_dist", m.trigger_dist},
                    {"placed_by", static_cast<uint8_t>(m.placed_by)},
                    {"is_armed", m.is_armed}
                });
            }
            root["deployed_mines"] = mines_arr;

            // 写入磁盘文件
            std::ofstream out_file(filepath);
            if (!out_file.is_open()) {
                out_logs.push_back("[存档失败] 无法创建存档文件: " + filepath);
                return false;
            }
            out_file << root.dump(2);
            out_logs.push_back("=================================================================");
            out_logs.push_back("【世界存档成功】进度已安全写入: " + filepath);
            out_logs.push_back("当前世界时间片: Tick " + std::to_string(TurnSystem::global_tick_count)
                               + " | 剧幕: " + StorylineSystem::get_act_title());
            out_logs.push_back("=================================================================");
            return true;
        } catch (const std::exception& e) {
            out_logs.push_back(std::string("[存档异常] ") + e.what());
            return false;
        }
    }

    static bool load_game(
        const std::string& filepath,
        Registry& reg,
        DarujhistanMap& map,
        Entity& player,
        std::vector<std::string>& out_logs,
        WorldManager* world = nullptr
    ) {
        try {
            std::ifstream in_file(filepath);
            if (!in_file.is_open()) {
                out_logs.push_back("[读档失败] 未找到存档文件: " + filepath);
                return false;
            }

            json root = json::parse(in_file);

            // 恢复全局状态
            TurnSystem::global_tick_count = root.value("global_tick", static_cast<uint64_t>(0));
            StorylineSystem::current_act = static_cast<StoryAct>(root.value("current_act", 1));
            WarrenSystem::azath_house_alertness = root.value("azath_alertness", 0.0f);
            if (world && root.contains("active_sector")) {
                world->set_active_sector(static_cast<SectorId>(root["active_sector"].get<uint8_t>()));
            }

            // 恢复当前龙之塔罗牌
            if (root.contains("active_tarot_card")) {
                std::string saved_title = root["active_tarot_card"].get<std::string>();
                for (const auto& card : DeckOfDragonsSystem::deck) {
                    if (card.title == saved_title) {
                        DeckOfDragonsSystem::active_card = card;
                        break;
                    }
                }
            }

            // 恢复玩家状态
            if (root.contains("player") && reg.has<ActorComponent>(player) && reg.has<PositionComponent>(player)) {
                const auto& p_json = root["player"];
                auto& p_actor = reg.get<ActorComponent>(player);
                auto& p_pos = reg.get<PositionComponent>(player);

                p_actor.hp = p_json.value("hp", 100);
                p_actor.max_hp = p_json.value("max_hp", 100);
                p_actor.is_alive = p_json.value("is_alive", true);
                p_pos.coord = {p_json.value("x", 6), p_json.value("y", 6)};
                p_pos.elevation = static_cast<ElevationLevel>(p_json.value("elevation", 2));
                p_pos.sector = static_cast<SectorId>(p_json.value("sector", static_cast<uint8_t>(SectorId::PhoenixInnQuarter)));
                p_pos.rooftop_jump_range = p_json.value("rooftop_jump_range", 3);

                // 恢复装备与背包
                if (reg.has<InventoryComponent>(player)) {
                    auto& inv = reg.get<InventoryComponent>(player);
                    if (p_json.contains("equipped_main_hand")) {
                        inv.equipped_main_hand = ItemFactory::create_by_id(p_json["equipped_main_hand"].get<std::string>());
                    } else {
                        inv.equipped_main_hand.reset();
                    }
                    if (p_json.contains("equipped_off_hand")) {
                        inv.equipped_off_hand = ItemFactory::create_by_id(p_json["equipped_off_hand"].get<std::string>());
                    } else {
                        inv.equipped_off_hand.reset();
                    }
                    if (p_json.contains("backpack")) {
                        inv.backpack.clear();
                        for (const auto& item_j : p_json["backpack"]) {
                            std::string item_id = item_j.value("id", "unknown_item");
                            int32_t charges = item_j.value("charges", 1);
                            inv.backpack.push_back(ItemFactory::create_by_id(item_id, charges));
                        }
                    }
                }

                // 恢复阵营声望
                if (p_json.contains("faction_standing") && reg.has<FactionReputationComponent>(player)) {
                    auto& rep = reg.get<FactionReputationComponent>(player);
                    rep.standing.clear();
                    for (auto& [k, v] : p_json["faction_standing"].items()) {
                        Faction f = static_cast<Faction>(std::stoi(k));
                        rep.standing[f] = v.get<int32_t>();
                    }
                }
            }

            // 恢复德拉格尼普尔状态
            if (root.contains("dragnipur")) {
                const auto& d_json = root["dragnipur"];
                for (auto [ent, drag, actor] : reg.view<DragnipurComponent, ActorComponent>()) {
                    (void)ent;
                    (void)actor;
                    drag.wagon_weight = d_json.value("wagon_weight", 1200.0f);
                    drag.chaos_pursuit_distance = d_json.value("chaos_distance", 85.0f);
                    if (d_json.contains("trapped_souls")) {
                        drag.trapped_souls.clear();
                        for (const auto& s : d_json["trapped_souls"]) {
                            drag.trapped_souls.push_back(TrappedSoul{
                                .name = s.value("name", "Unknown Soul"),
                                .former_faction = static_cast<Faction>(s.value("former_faction", static_cast<uint8_t>(Faction::NeutralCivilians))),
                                .combat_power = s.value("combat_power", 100),
                                .pull_effort = s.value("pull_effort", 1.0f)
                            });
                        }
                    }
                    break;
                }
            }

            // 恢复地图坍塌瓦砾（先还原存档后新坍塌的屋顶，再重放存档中的坍塌记录）
            map.restore_all_rooftops();
            if (root.contains("map_collapsed_roofs")) {
                for (const auto& c_pt : root["map_collapsed_roofs"]) {
                    Vec2i p_tile{c_pt[0].get<int32_t>(), c_pt[1].get<int32_t>()};
                    map.collapse_rooftop(p_tile);
                }
            }

            // 恢复瓦斯气云
            if (root.contains("gas_clouds")) {
                HazardSystem::active_gas_clouds.clear();
                for (const auto& g : root["gas_clouds"]) {
                    HazardSystem::active_gas_clouds.push_back(GasCloud{
                        .pos = {g.value("x", 0), g.value("y", 0)},
                        .elev = static_cast<ElevationLevel>(g.value("elevation", static_cast<uint8_t>(ElevationLevel::Street))),
                        .concentration = g.value("concentration", 80.0f),
                        .is_combustible = g.value("is_combustible", true)
                    });
                }
            }

            // 恢复沃伦裂隙
            WarrenRiftSystem::local_planar_stress = root.value("local_planar_stress", 0.0f);
            if (root.contains("warren_rifts")) {
                WarrenRiftSystem::active_rifts.clear();
                for (const auto& r : root["warren_rifts"]) {
                    Vec2i rp{r.value("x", 0), r.value("y", 0)};
                    auto re = static_cast<ElevationLevel>(r.value("elevation", static_cast<uint8_t>(ElevationLevel::Street)));
                    WarrenRiftSystem::active_rifts.push_back(WarrenRift{
                        .pos = rp,
                        .elev = re,
                        .coord = rp,
                        .elevation = re,
                        .type = static_cast<RiftType>(r.value("type", static_cast<uint8_t>(RiftType::ChaosDistortion))),
                        .instability = r.value("instability", 100.0f),
                        .danger_radius = r.value("danger_radius", 2),
                        .demon_spawned = r.value("demon_spawned", false),
                        .is_open = r.value("is_open", true)
                    });
                }
            }

            // 恢复工兵地雷
            if (root.contains("deployed_mines")) {
                SquadTacticsSystem::deployed_mines.clear();
                for (const auto& m : root["deployed_mines"]) {
                    Vec2i mp{m.value("x", 0), m.value("y", 0)};
                    auto me = static_cast<ElevationLevel>(m.value("elevation", static_cast<uint8_t>(ElevationLevel::Street)));
                    SquadTacticsSystem::deployed_mines.push_back(SapperMine{
                        .pos = mp,
                        .elev = me,
                        .coord = mp,
                        .elevation = me,
                        .damage = m.value("damage", 125),
                        .trigger_dist = m.value("trigger_dist", 1),
                        .placed_by = static_cast<Faction>(m.value("placed_by", static_cast<uint8_t>(Faction::Bridgeburners))),
                        .is_armed = m.value("is_armed", true)
                    });
                }
            }

            out_logs.push_back("=================================================================");
            out_logs.push_back("【世界读档成功】已成功恢复达鲁基斯坦战术局势!");
            out_logs.push_back("当前主线: " + StorylineSystem::get_act_title() 
                               + " | 玩家 HP: " + std::to_string(reg.get<ActorComponent>(player).hp)
                               + " | 恢复世界时间片: Tick " + std::to_string(TurnSystem::global_tick_count));
            out_logs.push_back("=================================================================");
            return true;
        } catch (const std::exception& e) {
            out_logs.push_back(std::string("[读档异常] ") + e.what());
            return false;
        }
    }
};

} // namespace Malazan
