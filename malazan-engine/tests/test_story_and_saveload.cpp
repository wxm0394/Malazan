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

TEST_CASE("Batch C2: atomic save, RNG state roundtrip, version check, and transactional load") {
    Registry reg;
    WorldManager world = WorldManager::create_darujhistan_world();
    WorldState state;
    BootstrapEntities ent = GameBootstrap::new_game(reg, world, state);
    std::vector<std::string> logs;

    state.turn.global_tick_count = 42;
    REQUIRE(SaveLoadSystem::save_game("assets/saves/ctest_c2.json", reg, world.active_map(), state, ent.kalam, logs, &world));

    // 无残留 .tmp 文件
    std::string saved_path = resolve_writable_path("assets/saves/ctest_c2.json");
    CHECK_FALSE(std::filesystem::exists(saved_path + ".tmp"));

    // 验证 RNG 状态读档完全一致
    auto next_deck_rng = state.deck.rng();
    auto next_warren_rng = state.warren.rng();

    REQUIRE(SaveLoadSystem::load_game("assets/saves/ctest_c2.json", reg, world.active_map(), state, ent.kalam, logs, &world));
    CHECK(state.deck.rng() == next_deck_rng);
    CHECK(state.warren.rng() == next_warren_rng);

    // 事务性读档：损坏的 JSON 与不支持的未来版本号都不得破坏当前存活世界
    size_t ents_before = reg.entity_count();
    uint64_t tick_before = state.turn.global_tick_count;

    std::string bad_path = resolve_writable_path("assets/saves/ctest_corrupt.json");
    {
        std::ofstream bad(bad_path);
        bad << "{ broken json !!!";
    }
    CHECK_FALSE(SaveLoadSystem::load_game("assets/saves/ctest_corrupt.json", reg, world.active_map(), state, ent.kalam, logs, &world));
    CHECK(reg.entity_count() == ents_before);
    CHECK(state.turn.global_tick_count == tick_before);

    std::string future_path = resolve_writable_path("assets/saves/ctest_future.json");
    {
        std::ofstream fut(future_path);
        fut << "{\"save_format_version\": 999, \"entities\": []}";
    }
    CHECK_FALSE(SaveLoadSystem::load_game("assets/saves/ctest_future.json", reg, world.active_map(), state, ent.kalam, logs, &world));
    CHECK(reg.entity_count() == ents_before);
    CHECK(state.turn.global_tick_count == tick_before);
}

TEST_CASE("Batch C4: dialogue dedup, squad reputation under Quick Ben, and [R] covering fire cooldown") {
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

    // 1. 重复对话不能无限刷取 HP 或声望
    reg.get<ActorComponent>(ent.kalam).hp = 60;
    int32_t rep0 = reg.get<FactionReputationComponent>(ent.kalam).get(Faction::PhoenixInnCircle);
    REQUIRE(GameCommands::choose_dialogue(ent.kruppe, 0, ctx));
    int32_t hp_after_1 = reg.get<ActorComponent>(ent.kalam).hp;
    int32_t rep_after_1 = reg.get<FactionReputationComponent>(ent.kalam).get(Faction::PhoenixInnCircle);
    CHECK(hp_after_1 > 60);
    CHECK(rep_after_1 == rep0 + 15);

    reg.get<ActorComponent>(ent.kalam).hp = 60;
    REQUIRE(GameCommands::choose_dialogue(ent.kruppe, 0, ctx));
    CHECK(reg.get<ActorComponent>(ent.kalam).hp == 60);
    CHECK(reg.get<FactionReputationComponent>(ent.kalam).get(Faction::PhoenixInnCircle) == rep_after_1);

    // 2. 切到快本后与雷克对话，声望依然正确记入卡拉姆的小队声望组件
    GameCommands::execute(GameAction::CycleSquad, ctx);
    REQUIRE(ctx.controlled() == ent.quick_ben);
    int32_t tiste_before = reg.get<FactionReputationComponent>(ent.kalam).get(Faction::TisteAndii);
    REQUIRE(GameCommands::choose_dialogue(ent.rake, 0, ctx));
    CHECK(reg.get<FactionReputationComponent>(ent.kalam).get(Faction::TisteAndii) == tiste_before + 20);

    // 3. [R] 掩护/幻象脱离具备冷却，禁止连续刷满血
    reg.get<ActorComponent>(ent.quick_ben).hp = 30;
    REQUIRE(GameCommands::execute(GameAction::CoveringFire, ctx));
    CHECK(state.squad.covering_fire_cooldown == 3);
    CHECK_FALSE(GameCommands::execute(GameAction::CoveringFire, ctx));
}

TEST_CASE("Batch D: JSON recipes.json, cached actors.json templates, and generational Entity save/load") {
    // 1. recipes.json 正常加载 4 条莫兰斯炼金配方
    auto recipes = MoranthCraftingSystem::load_recipes_from_json("assets/data/recipes.json");
    REQUIRE(recipes.size() == 4);
    CHECK(recipes[0].recipe_id == "craft_sharper");
    CHECK(recipes[0].output_builder().id == "moranth_sharper");
    CHECK(recipes[1].recipe_id == "craft_burner");
    CHECK(recipes[1].output_builder().id == "moranth_burner");
    CHECK(recipes[2].recipe_id == "craft_cusser");
    CHECK(recipes[2].output_builder().id == "moranth_cusser");
    CHECK(recipes[3].recipe_id == "craft_mine");
    CHECK(recipes[3].output_builder().id == "moranth_directional_mine");

    // 2. actors.json 新增 fiddler 与 raest_tyrant 模板可通过缓存正常生成
    Registry reg;
    Entity fid = DataLoader::spawn_actor_from_json(reg, "assets/data/actors.json", "fiddler", {4, 4}, ElevationLevel::Street);
    Entity raest = DataLoader::spawn_actor_from_json(reg, "assets/data/actors.json", "raest_tyrant", {11, 7}, ElevationLevel::Street);
    REQUIRE(fid != NULL_ENTITY);
    REQUIRE(raest != NULL_ENTITY);
    CHECK(reg.get<TurnEnergyComponent>(fid).speed == 1150);
    CHECK(reg.get<ActorComponent>(raest).max_hp == 350);

    // 3. 代际实体（销毁复用后 generation >= 2）经存档/读档无损还原
    reg.destroy_entity(fid);
    Entity fid_v2 = DataLoader::spawn_actor_from_json(reg, "assets/data/actors.json", "fiddler", {5, 5}, ElevationLevel::Street);
    REQUIRE(fid_v2.index == fid.index);
    REQUIRE(fid_v2.generation >= 2);

    WorldManager world = WorldManager::create_darujhistan_world();
    WorldState state;
    std::vector<std::string> logs;
    REQUIRE(SaveLoadSystem::save_game("assets/saves/ctest_gen_entity.json", reg, world.active_map(), state, fid_v2, logs, &world));

    Registry reg2;
    WorldManager world2 = WorldManager::create_darujhistan_world();
    WorldState state2;
    Entity loaded_player = NULL_ENTITY;
    REQUIRE(SaveLoadSystem::load_game("assets/saves/ctest_gen_entity.json", reg2, world2.active_map(), state2, loaded_player, logs, &world2));
    CHECK(loaded_player == fid_v2);
    CHECK(loaded_player.generation == fid_v2.generation);
    CHECK(reg2.is_alive(loaded_player));
    CHECK_FALSE(reg2.is_alive(fid));
}

TEST_CASE("Orange #1: mid-deserialization type error rolls back entities, state, AND map mutations") {
    Registry reg;
    WorldManager world = WorldManager::create_darujhistan_world();
    WorldState state;
    BootstrapEntities ent = GameBootstrap::new_game(reg, world, state);
    std::vector<std::string> logs;

    // 先保存一份合法存档，然后修改其中的 entities[1].actor.hp 为字符串（通过头部校验，但在反序列化中途抛异常）
    REQUIRE(SaveLoadSystem::save_game("assets/saves/ctest_mid_fail.json", reg, world.active_map(), state, ent.kalam, logs, &world));
    std::string full_path = resolve_writable_path("assets/saves/ctest_mid_fail.json");
    {
        std::ifstream ifs(full_path);
        nlohmann::json j = nlohmann::json::parse(ifs);
        REQUIRE(j["entities"].size() >= 3);
        bool poisoned = false;
        for (size_t i = 1; i < j["entities"].size(); ++i) {
            if (j["entities"][i].contains("actor")) {
                j["entities"][i]["actor"]["hp"] = "NOT_AN_INTEGER";
                poisoned = true;
                break;
            }
        }
        REQUIRE(poisoned);
        std::ofstream ofs(full_path, std::ios::trunc);
        ofs << j.dump(2);
    }

    // 在当前实时世界制造可观测变更：推进回合、修改卡拉姆血量、塌陷一格屋顶并设置阿扎斯封印格
    state.turn.global_tick_count = 77;
    reg.get<ActorComponent>(ent.kalam).hp = 99;
    world.active_map().collapse_rooftop({6, 6});
    auto& az_cell = world.active_map().get_cell({10, 6}, ElevationLevel::Street);
    az_cell.terrain = TileTerrain::AzathRootNode;
    az_cell.blocks_movement = true;
    state.storyline.azath_sealed_tiles.push_back({10, 6});
    size_t ents_before = reg.entity_count();

    CHECK_FALSE(SaveLoadSystem::load_game("assets/saves/ctest_mid_fail.json", reg, world.active_map(), state, ent.kalam, logs, &world));

    // 实体、世界状态、地图屋顶坍塌与阿扎斯封印格必须全部无损回滚
    CHECK(reg.entity_count() == ents_before);
    CHECK(state.turn.global_tick_count == 77);
    CHECK(reg.get<ActorComponent>(ent.kalam).hp == 99);
    CHECK(world.active_map().get_cell({6, 6}, ElevationLevel::Street).terrain == TileTerrain::DestroyedRubble);
    CHECK(world.active_map().get_cell({10, 6}, ElevationLevel::Street).terrain == TileTerrain::AzathRootNode);
}
