#include "doctest/doctest.h"
#include "Core/ECS.hpp"
#include "Core/Types.hpp"
#include "Core/WorldState.hpp"
#include "Core/AssetPaths.hpp"
#include "Components/Components.hpp"
#include "Components/AIComponent.hpp"
#include "Components/InventoryComponent.hpp"
#include "Components/OtataralComponent.hpp"
#include "World/DarujhistanMap.hpp"
#include "World/WorldSector.hpp"
#include "Systems/TurnSystem.hpp"
#include "Systems/AISystem.hpp"
#include "Systems/FOVSystem.hpp"
#include "Systems/FactionSystem.hpp"
#include "Systems/OtataralSystem.hpp"
#include "Systems/InteractionSystem.hpp"
#include <filesystem>

using namespace Malazan;

TEST_CASE("TurnSystem energy & speed scheduling and infinite-loop guard") {
    Registry reg;
    WorldState state;
    DarujhistanMap map(20, 20);
    std::vector<std::string> logs;

    // Empty registry returns NULL_ENTITY without hanging
    CHECK(TurnSystem::advance_until_actor_ready(reg, state) == NULL_ENTITY);

    Entity fast_kalam = reg.create_entity();
    reg.emplace<PositionComponent>(fast_kalam, PositionComponent{.coord = {5, 5}, .elevation = ElevationLevel::Street, .sector = SectorId::PhoenixInnQuarter});
    reg.emplace<ActorComponent>(fast_kalam, ActorComponent{"卡拉姆", Faction::Bridgeburners, 140, 140, true});
    reg.emplace<TurnEnergyComponent>(fast_kalam, TurnEnergyComponent{1000, 1500});

    Entity slow_guard = reg.create_entity();
    reg.emplace<PositionComponent>(slow_guard, PositionComponent{.coord = {18, 18}, .elevation = ElevationLevel::Street, .sector = SectorId::PhoenixInnQuarter});
    reg.emplace<ActorComponent>(slow_guard, ActorComponent{"慢速敌人", Faction::ImperialClaw, 100, 100, true});
    reg.emplace<TurnEnergyComponent>(slow_guard, TurnEnergyComponent{0, 1000});
    AIComponent guard_ai; guard_ai.state = AIBehaviorState::Patrol; guard_ai.sight_range = 3; reg.emplace<AIComponent>(slow_guard, std::move(guard_ai));

    int32_t total_ai_acts = 0;
    for (int t = 0; t < 3; ++t) {
        total_ai_acts += AISystem::advance_energy_scheduled_turns(reg, map, state, fast_kalam, logs);
    }
    CHECK(total_ai_acts < 3);
    CHECK(total_ai_acts >= 1);
}

TEST_CASE("FOVSystem underground occlusion and rooftop non-regression") {
    WorldManager world = WorldManager::create_darujhistan_world();
    const auto& phoenix_map = world.get_sector(SectorId::PhoenixInnQuarter).map();

    // Rooftop at (6,6) on Phoenix Inn building must NOT be truncated by its own building wall
    std::vector<VisibilityState> roof_fog;
    FOVSystem::compute_fov({6, 6}, ElevationLevel::Rooftop, 10, phoenix_map, roof_fog);
    int32_t visible_cnt = 0;
    for (auto v : roof_fog) {
        if (v == VisibilityState::Visible) visible_cnt++;
    }
    CHECK(visible_cnt > 200);

    // Underground CatacombWall blocks sight
    DarujhistanMap fov_map(20, 20);
    std::vector<VisibilityState> ug_fog;
    FOVSystem::compute_fov({5, 4}, ElevationLevel::Underground, 8, fov_map, ug_fog);
    CHECK(ug_fog[1 * 20 + 5] == VisibilityState::Unexplored);

    // Rooftop caps penetration at 1 separate building after leaving origin roof
    fov_map.add_building({4, 4}, 4, 4, TileTerrain::SlateRooftop);
    fov_map.add_building({10, 4}, 2, 4, TileTerrain::SlateRooftop);
    fov_map.add_building({14, 4}, 2, 4, TileTerrain::SlateRooftop);
    std::vector<VisibilityState> cap_fog;
    FOVSystem::compute_fov({6, 6}, ElevationLevel::Rooftop, 8, fov_map, cap_fog);
    CHECK(cap_fog[6 * 20 + 12] == VisibilityState::Visible);
    CHECK(cap_fog[6 * 20 + 17] == VisibilityState::Unexplored);
}

TEST_CASE("FactionSystem unified hostility and InteractionSystem Paran vs Quick Ben") {
    CHECK(FactionSystem::are_factions_hostile(Faction::Bridgeburners, Faction::TlanImass));
    CHECK(FactionSystem::are_factions_hostile(Faction::Bridgeburners, Faction::ImperialClaw));
    CHECK_FALSE(FactionSystem::are_factions_hostile(Faction::Bridgeburners, Faction::PhoenixInnCircle));

    Registry reg;
    WorldState state;
    Entity kalam = reg.create_entity();
    reg.emplace<PositionComponent>(kalam, PositionComponent{.coord = {6, 6}, .elevation = ElevationLevel::Street, .sector = SectorId::PhoenixInnQuarter});
    reg.emplace<ActorComponent>(kalam, ActorComponent{"卡拉姆", Faction::Bridgeburners, 140, 140, true});

    Entity qben = reg.create_entity();
    reg.emplace<PositionComponent>(qben, PositionComponent{.coord = {7, 6}, .elevation = ElevationLevel::Street, .sector = SectorId::PhoenixInnQuarter});
    reg.emplace<ActorComponent>(qben, ActorComponent{"快本", Faction::Bridgeburners, 110, 110, true});

    Entity paran = reg.create_entity();
    reg.emplace<PositionComponent>(paran, PositionComponent{.coord = {8, 6}, .elevation = ElevationLevel::Street, .sector = SectorId::PhoenixInnQuarter});
    reg.emplace<ActorComponent>(paran, ActorComponent{"加诺斯·帕兰 (Paran)", Faction::Bridgeburners, 120, 120, true});

    state.squad.kalam_entity = kalam;
    state.squad.quick_ben_entity = qben;

    CHECK(InteractionSystem::find_nearby_interactable(kalam, reg, 2, &state) == paran);
}

TEST_CASE("OtataralSystem excludes same-faction allies and suppresses enemies") {
    Registry reg;
    std::vector<std::string> logs;

    Entity kalam = reg.create_entity();
    reg.emplace<PositionComponent>(kalam, PositionComponent{.coord = {6, 6}, .elevation = ElevationLevel::Street, .sector = SectorId::PhoenixInnQuarter});
    reg.emplace<ActorComponent>(kalam, ActorComponent{"卡拉姆", Faction::Bridgeburners, 140, 140, true});
    InventoryComponent inv;
    inv.equip(ItemFactory::create_otataral_dagger());
    reg.emplace<InventoryComponent>(kalam, std::move(inv));

    Entity qben = reg.create_entity();
    reg.emplace<PositionComponent>(qben, PositionComponent{.coord = {7, 6}, .elevation = ElevationLevel::Street, .sector = SectorId::PhoenixInnQuarter});
    reg.emplace<ActorComponent>(qben, ActorComponent{"快本", Faction::Bridgeburners, 110, 110, true});

    CHECK_FALSE(OtataralSystem::check_and_suppress_spell(qben, {10, 6}, reg, logs));

    Entity enemy_ota = reg.create_entity();
    reg.emplace<PositionComponent>(enemy_ota, PositionComponent{.coord = {7, 7}, .elevation = ElevationLevel::Street, .sector = SectorId::PhoenixInnQuarter});
    reg.emplace<ActorComponent>(enemy_ota, ActorComponent{"帝国奥塔拉尔猎手", Faction::ImperialClaw, 100, 100, true});
    reg.emplace<OtataralComponent>(enemy_ota, OtataralComponent{.radius = 3.0f, .deaden_intensity = 1.0f, .is_active = true});

    CHECK(OtataralSystem::check_and_suppress_spell(qben, {10, 6}, reg, logs));
}

TEST_CASE("AssetPaths resolves core data and bundled CJK font") {
    CHECK(std::filesystem::exists(resolve_asset_path("assets/data/actors.json")));
    CHECK(std::filesystem::exists(resolve_asset_path("assets/data/spells.json")));
    CHECK(std::filesystem::exists(resolve_asset_path("assets/fonts/NotoSansSC-Malazan.otf")));
}

TEST_CASE("Batch D: Strong-typed generational Entity prevents int swaps and ABA stale access") {
    static_assert(!std::is_convertible_v<Entity, int>);
    static_assert(!std::is_convertible_v<int, Entity>);
    static_assert(!std::is_convertible_v<Entity, uint32_t>);

    Registry reg;
    Entity e1 = reg.create_entity();
    REQUIRE(reg.is_alive(e1));
    reg.emplace<ActorComponent>(e1, ActorComponent{"旧单位", Faction::ImperialClaw, 50, 50, true});
    CHECK(reg.has<ActorComponent>(e1));

    // 销毁 e1 后立即创建 e2，复用同一 index 但代际递增
    reg.destroy_entity(e1);
    CHECK_FALSE(reg.is_alive(e1));
    CHECK_FALSE(reg.has<ActorComponent>(e1));

    Entity e2 = reg.create_entity();
    CHECK(e2.index == e1.index);
    CHECK(e2.generation == e1.generation + 1);
    CHECK(e2 != e1);
    reg.emplace<ActorComponent>(e2, ActorComponent{"新单位", Faction::Bridgeburners, 120, 120, true});

    // 旧句柄 e1 无法访问也无法移除新句柄 e2 的组件
    CHECK_FALSE(reg.is_alive(e1));
    CHECK_FALSE(reg.has<ActorComponent>(e1));
    reg.remove<ActorComponent>(e1);
    CHECK(reg.has<ActorComponent>(e2));
    CHECK(reg.get<ActorComponent>(e2).hp == 120);
}
