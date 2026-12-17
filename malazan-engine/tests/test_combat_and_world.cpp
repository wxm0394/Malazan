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
#include "Systems/RooftopTacticsSystem.hpp"
#include "Systems/TacticalCombatSystem.hpp"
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

TEST_CASE("Orange #2: all 4 spells.json entries work with damage_type, target, ally heal, and self stealth") {
    const auto& spells = WarrenSystem::ordered_spells();
    REQUIRE(spells.size() == 4);
    CHECK(spells[0].id == "shadowfire_tempest");
    CHECK(spells[0].target == SpellTargetType::Enemy);
    CHECK(spells[0].damage_type == DamageType::WarrenFire);
    CHECK(spells[2].id == "rashan_veil");
    CHECK(spells[2].target == SpellTargetType::Self);
    CHECK(spells[2].damage_type == DamageType::WarrenDarkness);
    CHECK(spells[3].id == "denul_restoration");
    CHECK(spells[3].target == SpellTargetType::Ally);
    CHECK(spells[3].damage_type == DamageType::WarrenLife);

    Registry reg;
    WorldManager world = WorldManager::create_darujhistan_world();
    WorldState state;
    BootstrapEntities ent = GameBootstrap::new_game(reg, world, state);
    reg.get<PositionComponent>(ent.kalam).coord = {4, 4};
    reg.get<PositionComponent>(ent.kalam).elevation = ElevationLevel::Street;
    reg.get<PositionComponent>(ent.quick_ben).coord = {4, 5};
    reg.get<PositionComponent>(ent.quick_ben).elevation = ElevationLevel::Street;
    reg.get<PositionComponent>(ent.claw_agent).coord = {6, 5};
    reg.get<PositionComponent>(ent.claw_agent).elevation = ElevationLevel::Street;

    // 额外在目标邻格放一名敌人验证 wave_of_tellann 群体范围
    Entity adj_enemy = reg.create_entity();
    reg.emplace<PositionComponent>(adj_enemy, PositionComponent{.coord = {7, 5}, .elevation = ElevationLevel::Street, .sector = SectorId::PhoenixInnQuarter});
    reg.emplace<ActorComponent>(adj_enemy, ActorComponent{"邻格爪牙", Faction::ImperialClaw, 150, 150, true});

    GameContext ctx{
        .reg = reg, .world = &world, .fallback_map = &world.active_map(), .state = state,
        .kalam = ent.kalam, .quick_ben = ent.quick_ben, .claw = ent.claw_agent,
        .selected_target = ent.claw_agent, .view_elevation = ElevationLevel::Street,
        .show_game_over_modal = false, .show_epilogue_modal = false, .logs = {}
    };

    // 1) rashan_veil (index 2, Self): 快班获得潜行状态
    REQUIRE(GameCommands::cast_spell_index(2, ctx));
    REQUIRE(reg.has<StealthComponent>(ent.quick_ben));
    CHECK(reg.get<StealthComponent>(ent.quick_ben).in_stealth);

    // 2) denul_restoration (index 3, Ally): 治疗受伤队友卡拉姆（而非只治快班自己）
    reg.get<ActorComponent>(ent.kalam).hp = 60;
    ctx.selected_target = ent.kalam;
    REQUIRE(GameCommands::cast_spell_index(3, ctx));
    CHECK(reg.get<ActorComponent>(ent.kalam).hp > 60);

    // 3) wave_of_tellann (index 1, Enemy AoE): 同时命中目标格与邻格敌人
    ctx.selected_target = ent.claw_agent;
    int32_t adj_hp_before = reg.get<ActorComponent>(adj_enemy).hp;
    REQUIRE(GameCommands::cast_spell_index(1, ctx));
    CHECK(reg.get<ActorComponent>(adj_enemy).hp < adj_hp_before);
}

TEST_CASE("Orange #3: melee, plunge, gas, and sapper mines all respect Raest frost_armor and hostile-only loot") {
    Registry reg;
    WorldManager world = WorldManager::create_darujhistan_world();
    WorldState state;
    BootstrapEntities ent = GameBootstrap::new_game(reg, world, state);
    std::vector<std::string> logs;

    // 触发第二幕生成暴君雷斯特（从 actors.json raest_tyrant 生成，HP=350, frost_armor=100）
    for (auto [e, a] : reg.view<ActorComponent>()) {
        (void)e;
        if (a.faction == Faction::ImperialClaw) a.is_alive = false;
    }
    StorylineSystem::check_progression(reg, world.active_map(), state, logs);
    Entity boss = state.storyline.boss_raest_entity;
    REQUIRE(boss != NULL_ENTITY);
    CHECK(reg.get<ActorComponent>(boss).max_hp == 350);
    auto& tyrant = reg.get<JaghutTyrantComponent>(boss);
    tyrant.frost_armor = 300; // 给足够护甲测试全部 4 条路径均先扣护甲不绕过 HP
    int32_t boss_hp0 = reg.get<ActorComponent>(boss).hp;

    // 1) 战术近战 (TacticalCombatSystem::execute_tactical_attack)
    reg.get<PositionComponent>(ent.kalam).coord = {11, 6};
    reg.get<PositionComponent>(ent.kalam).elevation = ElevationLevel::Street;
    TacticalCombatSystem::execute_tactical_attack(ent.kalam, boss, 25, DamageType::PhysicalSlash, reg, world.active_map(), state, logs);
    CHECK(tyrant.frost_armor < 300);
    CHECK(reg.get<ActorComponent>(boss).hp == boss_hp0);
    int32_t armor_after_melee = tyrant.frost_armor;

    // 2) 高空俯冲刺杀 (RooftopTacticsSystem::execute_plunging_ambush)
    reg.get<PositionComponent>(ent.kalam).coord = {11, 6};
    reg.get<PositionComponent>(ent.kalam).elevation = ElevationLevel::Rooftop;
    REQUIRE(RooftopTacticsSystem::execute_plunging_ambush(ent.kalam, boss, reg, world.active_map(), &logs));
    CHECK(tyrant.frost_armor < armor_after_melee);
    CHECK(reg.get<ActorComponent>(boss).hp == boss_hp0);
    int32_t armor_after_plunge = tyrant.frost_armor;

    // 3) 瓦斯云爆 (HazardSystem)
    HazardSystem::spawn_gas_leak(state, {11, 7}, ElevationLevel::Street, 90.0f, SectorId::PhoenixInnQuarter);
    REQUIRE(HazardSystem::check_and_detonate_gas({11, 7}, ElevationLevel::Street, reg, world.active_map(), state, logs, SectorId::PhoenixInnQuarter));
    CHECK(tyrant.frost_armor < armor_after_plunge);
    CHECK(reg.get<ActorComponent>(boss).hp == boss_hp0);
    int32_t armor_after_gas = tyrant.frost_armor;

    // 4) 定向工兵地雷 (SquadTacticsSystem)
    state.squad.deployed_mines.push_back(SapperMine{
        .pos = {11, 7}, .elev = ElevationLevel::Street, .coord = {11, 7}, .elevation = ElevationLevel::Street,
        .damage = 40, .trigger_dist = 1, .placed_by = Faction::Bridgeburners, .is_armed = true,
        .sector = SectorId::PhoenixInnQuarter
    });
    SquadTacticsSystem::check_mine_triggers(reg, world.active_map(), state, logs);
    CHECK(tyrant.frost_armor < armor_after_gas);
    CHECK(reg.get<ActorComponent>(boss).hp == boss_hp0);

    // 5) 友方阵营 (PhoenixInnCircle) 死亡不应掉落敌方战利品
    size_t loot_before = state.loot.ground_drops.size();
    CombatSystem::apply_damage(ent.kalam, ent.kruppe, 9999, DamageType::PhysicalSlash, reg, &state, &logs, false);
    CHECK(state.loot.ground_drops.size() == loot_before);
}
