#include "doctest/doctest.h"
#include "Core/ECS.hpp"
#include "Core/WorldState.hpp"
#include "Core/SaveLoadSystem.hpp"
#include "World/WorldSector.hpp"
#include "Story/StorylineSystem.hpp"
#include "Systems/TacticalCombatSystem.hpp"
#include "Core/GameCommands.hpp"
#include "Core/GameBootstrap.hpp"

using namespace Malazan;

TEST_CASE("Raest spawns on walkable street, AzathRootNode is indestructible, and pre-seal load reverts walls") {
    Registry reg;
    WorldManager world = WorldManager::create_darujhistan_world();
    WorldState state;
    std::vector<std::string> logs;

    Entity kalam = reg.create_entity();
    reg.emplace<PositionComponent>(kalam, PositionComponent{.coord = {10, 6}, .elevation = ElevationLevel::Street, .sector = SectorId::PhoenixInnQuarter});
    reg.emplace<ActorComponent>(kalam, ActorComponent{"卡拉姆", Faction::Bridgeburners, 140, 140, true});
    reg.emplace<TurnEnergyComponent>(kalam, TurnEnergyComponent{1000, 1350});

    REQUIRE(SaveLoadSystem::save_game("assets/saves/ctest_pre_seal.json", reg, world.active_map(), state, kalam, logs, &world));

    // Act 1 -> Act 2
    StorylineSystem::check_progression(reg, world.active_map(), state, logs);
    REQUIRE(state.storyline.current_act == StoryAct::Act2_TyrantAwakening);
    Entity raest = state.storyline.boss_raest_entity;
    REQUIRE(raest != NULL_ENTITY);
    Vec2i raest_pos = reg.get<PositionComponent>(raest).coord;
    CHECK_FALSE(world.get_sector(SectorId::PhoenixInnQuarter).map().get_cell(raest_pos, ElevationLevel::Street).blocks_movement);

    // Act 2 -> Act 3 regardless of coordinates
    reg.get<PositionComponent>(raest).coord = {10, 6};
    reg.get<ActorComponent>(raest).hp = 120;
    StorylineSystem::check_progression(reg, world.active_map(), state, logs);
    REQUIRE(state.storyline.current_act == StoryAct::Act3_AzathConvergence);

    // Sealing relocates Kalam out of (9..11, 5..7) and uses AzathRootNode
    StorylineSystem::trigger_azath_sealing(reg, world.active_map(), state, logs, kalam, &world);
    REQUIRE(state.storyline.current_act == StoryAct::Victory);
    auto& phoenix_map = world.get_sector(SectorId::PhoenixInnQuarter).map();
    CHECK(phoenix_map.get_cell({10, 6}, ElevationLevel::Street).terrain == TileTerrain::AzathRootNode);
    CHECK(phoenix_map.get_cell({10, 6}, ElevationLevel::Street).blocks_movement);

    Vec2i k_after = reg.get<PositionComponent>(kalam).coord;
    CHECK_FALSE((k_after.x >= 9 && k_after.x <= 11 && k_after.y >= 5 && k_after.y <= 7));
    CHECK_FALSE(phoenix_map.get_cell(k_after, ElevationLevel::Street).blocks_movement);

    // Blasting AzathRootNode with Cusser/cover breach must NOT destroy it
    CHECK_FALSE(phoenix_map.damage_cover_at({10, 6}, ElevationLevel::Street, 200));
    CHECK(phoenix_map.get_cell({10, 6}, ElevationLevel::Street).terrain == TileTerrain::AzathRootNode);

    // Loading pre-seal save reverts AzathRootNode cleanly
    REQUIRE(SaveLoadSystem::load_game("assets/saves/ctest_pre_seal.json", reg, world.active_map(), state, kalam, logs, &world));
    CHECK(phoenix_map.get_cell({10, 6}, ElevationLevel::Street).terrain != TileTerrain::AzathRootNode);
    CHECK_FALSE(phoenix_map.get_cell({10, 6}, ElevationLevel::Street).blocks_movement);
}

TEST_CASE("GameCommands::choose_dialogue applies reward to controlled actor and advances turn") {
    Registry reg;
    WorldManager world = WorldManager::create_darujhistan_world();
    WorldState state;
    BootstrapEntities ent = GameBootstrap::new_game(reg, world, state);

    GameContext ctx{
        .reg = reg, .world = &world, .fallback_map = &world.active_map(), .state = state,
        .kalam = ent.kalam, .quick_ben = ent.quick_ben, .claw = ent.claw_agent,
        .selected_target = NULL_ENTITY, .view_elevation = ElevationLevel::Rooftop,
        .show_game_over_modal = false, .show_epilogue_modal = false, .logs = {}
    };

    uint64_t ticks_before = state.turn.global_tick_count;
    REQUIRE(GameCommands::choose_dialogue(ent.rake, 0, ctx));
    CHECK(state.narrative.rake_pact_sealed);
    CHECK(state.turn.global_tick_count > ticks_before);
    CHECK_FALSE(ctx.logs.empty());
}

TEST_CASE("GameCommands::craft_recipe_index matches get_all_recipes() menu order (1=Sharper, 2=Burner)") {
    Registry reg;
    WorldManager world = WorldManager::create_darujhistan_world();
    WorldState state;
    BootstrapEntities ent = GameBootstrap::new_game(reg, world, state);

    GameContext ctx{
        .reg = reg, .world = &world, .fallback_map = &world.active_map(), .state = state,
        .kalam = ent.kalam, .quick_ben = ent.quick_ben, .claw = ent.claw_agent,
        .selected_target = NULL_ENTITY, .view_elevation = ElevationLevel::Rooftop,
        .show_game_over_modal = false, .show_epilogue_modal = false, .logs = {}
    };

    auto count_munition = [&](MoranthMunitionType mtype) {
        int total = 0;
        for (const auto& item : reg.get<InventoryComponent>(ent.kalam).backpack) {
            if (item.is_munition && item.munition_type == mtype) total += item.charges;
        }
        return total;
    };

    int sharpers_before = count_munition(MoranthMunitionType::Sharper);
    int burners_before = count_munition(MoranthMunitionType::Burner);

    REQUIRE(GameCommands::craft_recipe_index(0, ctx));
    CHECK(count_munition(MoranthMunitionType::Sharper) > sharpers_before);
    CHECK(count_munition(MoranthMunitionType::Burner) == burners_before);

    REQUIRE(GameCommands::craft_recipe_index(1, ctx));
    CHECK(count_munition(MoranthMunitionType::Burner) > burners_before);
}
