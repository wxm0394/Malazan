#include "doctest/doctest.h"
#include "Core/ECS.hpp"
#include "Core/Types.hpp"
#include "Core/WorldState.hpp"
#include "Components/Components.hpp"
#include "World/DarujhistanMap.hpp"
#include "World/HazardSystem.hpp"
#include "Systems/WarrenSystem.hpp"
#include "Systems/BlueFireGasSystem.hpp"
#include "Systems/WarrenRiftSystem.hpp"
#include "Systems/SkirmishSystem.hpp"
#include "World/WorldSector.hpp"
#include "Core/GameBootstrap.hpp"
#include "Core/GameCommands.hpp"

using namespace Malazan;

TEST_CASE("Warren stress decays per turn and spells isolate sector, elevation, and allies") {
    Registry reg;
    WorldState state;
    std::vector<std::string> logs;

    Entity qb = reg.create_entity();
    reg.emplace<PositionComponent>(qb, PositionComponent{.coord = {8, 8}, .elevation = ElevationLevel::Street, .sector = SectorId::PhoenixInnQuarter});
    reg.emplace<ActorComponent>(qb, ActorComponent{"快本", Faction::Bridgeburners, 110, 110, true});
    WarrenChannelerComponent wc;
    wc.affinities[WarrenType::Telas] = 90.0f;
    wc.max_safe_stress = 110.0f;
    reg.emplace<WarrenChannelerComponent>(qb, std::move(wc));

    Entity ally = reg.create_entity();
    reg.emplace<PositionComponent>(ally, PositionComponent{.coord = {10, 8}, .elevation = ElevationLevel::Street, .sector = SectorId::PhoenixInnQuarter});
    reg.emplace<ActorComponent>(ally, ActorComponent{"卡拉姆", Faction::Bridgeburners, 140, 140, true});

    Entity other_sector = reg.create_entity();
    reg.emplace<PositionComponent>(other_sector, PositionComponent{.coord = {10, 8}, .elevation = ElevationLevel::Street, .sector = SectorId::DarujhistanCatacombs});
    reg.emplace<ActorComponent>(other_sector, ActorComponent{"古墓敌人", Faction::TlanImass, 200, 200, true});

    Entity underground = reg.create_entity();
    reg.emplace<PositionComponent>(underground, PositionComponent{.coord = {10, 8}, .elevation = ElevationLevel::Underground, .sector = SectorId::PhoenixInnQuarter});
    reg.emplace<ActorComponent>(underground, ActorComponent{"地下敌人", Faction::ImperialClaw, 150, 150, true});

    Entity valid_enemy = reg.create_entity();
    reg.emplace<PositionComponent>(valid_enemy, PositionComponent{.coord = {10, 8}, .elevation = ElevationLevel::Street, .sector = SectorId::PhoenixInnQuarter});
    reg.emplace<ActorComponent>(valid_enemy, ActorComponent{"街面敌人", Faction::ImperialClaw, 150, 150, true});

    WarrenSystem::cast_multi_warren_spell(qb, reg, state, "测试烈焰", {{WarrenType::Telas, 40.0f}}, {10, 8}, &logs);
    CHECK(reg.get<ActorComponent>(valid_enemy).hp < 150);
    CHECK(reg.get<ActorComponent>(ally).hp == 140);
    CHECK(reg.get<ActorComponent>(other_sector).hp == 200);
    CHECK(reg.get<ActorComponent>(underground).hp == 150);

    float stress_before = reg.get<WarrenChannelerComponent>(qb).current_stress;
    WarrenSystem::tick_stress_decay(reg, state, 14.0f);
    CHECK(reg.get<WarrenChannelerComponent>(qb).current_stress < stress_before);
}

TEST_CASE("HazardSystem retains unignited clouds and WarrenRift isolates sector") {
    Registry reg;
    WorldState state;
    DarujhistanMap map(20, 20);
    std::vector<std::string> logs;

    Entity catacomb_enemy = reg.create_entity();
    reg.emplace<PositionComponent>(catacomb_enemy, PositionComponent{.coord = {10, 8}, .elevation = ElevationLevel::Street, .sector = SectorId::DarujhistanCatacombs});
    reg.emplace<ActorComponent>(catacomb_enemy, ActorComponent{"古墓敌人", Faction::TlanImass, 200, 200, true});

    HazardSystem::spawn_gas_leak(state, {4, 4}, ElevationLevel::Street, 85.0f, SectorId::PhoenixInnQuarter);
    HazardSystem::spawn_gas_leak(state, {16, 16}, ElevationLevel::Street, 85.0f, SectorId::PhoenixInnQuarter);
    HazardSystem::spawn_gas_leak(state, {4, 4}, ElevationLevel::Street, 85.0f, SectorId::DarujhistanCatacombs);

    CHECK(HazardSystem::check_and_detonate_gas({4, 4}, ElevationLevel::Street, reg, map, state, logs, SectorId::PhoenixInnQuarter));
    CHECK(state.hazards.active_gas_clouds.size() == 2);

    WarrenRiftSystem::open_rift({10, 8}, ElevationLevel::Street, RiftType::ChaosDistortion, state, logs, SectorId::PhoenixInnQuarter);
    WarrenRiftSystem::update_rifts(reg, map, state, logs);
    CHECK(reg.get<ActorComponent>(catacomb_enemy).hp == 200);
}

TEST_CASE("SkirmishSystem spawns combatants with 1000-scale speeds") {
    Registry reg;
    WorldState state;
    std::vector<std::string> logs;
    CHECK(SkirmishSystem::trigger_skirmish(SkirmishId::RooftopGuildAmbush, reg, state, logs));
    int count = 0;
    for (auto [e, te] : reg.view<TurnEnergyComponent>()) {
        (void)e;
        CHECK(te.speed >= 1000);
        count++;
    }
    CHECK(count >= 2);
}

TEST_CASE("Batch C1: spells.json range/cooldown and range limits on [1]/[2]/[7]/[K]") {
    Registry reg;
    WorldManager world = WorldManager::create_darujhistan_world();
    WorldState state;
    BootstrapEntities ent = GameBootstrap::new_game(reg, world, state);

    // 将卡拉姆与快本置于 (1,1)，爪牙置于 (15,15)，曼哈顿距离 28 > 6
    reg.get<PositionComponent>(ent.kalam).coord = {1, 1};
    reg.get<PositionComponent>(ent.kalam).elevation = ElevationLevel::Street;
    reg.get<PositionComponent>(ent.quick_ben).coord = {1, 2};
    reg.get<PositionComponent>(ent.quick_ben).elevation = ElevationLevel::Street;
    reg.get<PositionComponent>(ent.claw_agent).coord = {15, 15};
    reg.get<PositionComponent>(ent.claw_agent).elevation = ElevationLevel::Street;

    GameContext ctx{
        .reg = reg, .world = &world, .fallback_map = &world.active_map(), .state = state,
        .kalam = ent.kalam, .quick_ben = ent.quick_ben, .claw = ent.claw_agent,
        .selected_target = ent.claw_agent, .view_elevation = ElevationLevel::Street,
        .show_game_over_modal = false, .show_epilogue_modal = false, .logs = {}
    };

    uint64_t tick0 = state.turn.global_tick_count;
    CHECK_FALSE(GameCommands::execute(GameAction::CastWarren, ctx));
    CHECK_FALSE(GameCommands::execute(GameAction::ThrowMoranth, ctx));
    CHECK_FALSE(GameCommands::execute(GameAction::ThrowCusser, ctx));
    CHECK_FALSE(GameCommands::execute(GameAction::SquadCombo, ctx));
    CHECK(state.turn.global_tick_count == tick0); // 超射程不消耗回合

    // 拉近到 4 格内后施放 shadowfire_tempest：生效并进入 spells.json 配置的 4 回合冷却
    reg.get<PositionComponent>(ent.claw_agent).coord = {4, 2};
    REQUIRE(GameCommands::execute(GameAction::CastWarren, ctx));
    // execute 会调用 advance_turn 衰减 1 回合，因此剩余冷却为 3
    CHECK(state.warren.spell_cooldowns["shadowfire_tempest"] == 3);
    CHECK_FALSE(GameCommands::execute(GameAction::CastWarren, ctx)); // 冷却期间禁止连放
}

TEST_CASE("Batch C3: collapse_rooftop unifies rubble to walkable DestroyedRubble while sparing AzathRootNode") {
    DarujhistanMap map(20, 16);
    map.add_building({4, 4}, 2, 2, TileTerrain::SlateRooftop);
    REQUIRE(map.get_cell({4, 4}, ElevationLevel::Street).blocks_movement);

    map.collapse_rooftop({4, 4});
    const auto& rubble = map.get_cell({4, 4}, ElevationLevel::Street);
    CHECK(rubble.terrain == TileTerrain::DestroyedRubble);
    CHECK_FALSE(rubble.blocks_movement);
    CHECK_FALSE(rubble.blocks_sight);
    CHECK(rubble.cover_destroyed);

    // AzathRootNode 不受 collapse_rooftop 覆盖
    auto& az = map.get_cell({5, 5}, ElevationLevel::Street);
    az.terrain = TileTerrain::AzathRootNode;
    az.blocks_movement = true;
    az.blocks_sight = true;
    map.collapse_rooftop({5, 5});
    CHECK(map.get_cell({5, 5}, ElevationLevel::Street).terrain == TileTerrain::AzathRootNode);
    CHECK(map.get_cell({5, 5}, ElevationLevel::Street).blocks_movement);
}
