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
#include "Systems/TacticalOverlaySystem.hpp"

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
    // 施法当回合不立即衰减，冷却保持 spells.json 配置的完整 4 回合
    CHECK(state.warren.spell_cooldowns["shadowfire_tempest"] == 4);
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

    // 1) rashan_veil (index 2, Self): 快本获得潜行状态
    REQUIRE(GameCommands::cast_spell_index(2, ctx));
    REQUIRE(reg.has<StealthComponent>(ent.quick_ben));
    CHECK(reg.get<StealthComponent>(ent.quick_ben).in_stealth);

    // 2) denul_restoration (index 3, Ally): 治疗受伤队友卡拉姆（而非只治快本自己）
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

TEST_CASE("Red + Orange fixes: plunging ambush single rep, guild loot, squad rashan_veil, tellann no friendly fire, dead caster blocked") {
    Registry reg;
    WorldManager world = WorldManager::create_darujhistan_world();
    WorldState state;
    BootstrapEntities ent = GameBootstrap::new_game(reg, world, state);
    std::vector<std::string> logs;

    // 1. 🔴 俯冲刺杀击杀帝国爪牙：刺客公会 +25 / 凤凰客栈 +15 仅加一次（不再双倍加声望）
    reg.get<PositionComponent>(ent.kalam).coord = {10, 6};
    reg.get<PositionComponent>(ent.kalam).elevation = ElevationLevel::Rooftop;
    reg.get<PositionComponent>(ent.claw_agent).coord = {10, 7};
    reg.get<PositionComponent>(ent.claw_agent).elevation = ElevationLevel::Street;
    reg.get<ActorComponent>(ent.claw_agent).hp = 10;

    int32_t guild_before = reg.get<FactionReputationComponent>(ent.kalam).get(Faction::CityAssassinsGuild);
    int32_t inn_before = reg.get<FactionReputationComponent>(ent.kalam).get(Faction::PhoenixInnCircle);

    GameContext ctx{
        .reg = reg, .world = &world, .fallback_map = &world.active_map(), .state = state,
        .kalam = ent.kalam, .quick_ben = ent.quick_ben, .claw = ent.claw_agent,
        .selected_target = ent.claw_agent, .view_elevation = ElevationLevel::Rooftop,
        .show_game_over_modal = false, .show_epilogue_modal = false, .logs = {}
    };
    REQUIRE(GameCommands::execute(GameAction::PlungingAmbush, ctx));
    CHECK_FALSE(reg.get<ActorComponent>(ent.claw_agent).is_alive);
    CHECK(reg.get<FactionReputationComponent>(ent.kalam).get(Faction::CityAssassinsGuild) == guild_before + 25);
    CHECK(reg.get<FactionReputationComponent>(ent.kalam).get(Faction::PhoenixInnCircle) == inn_before + 15);

    // 2. 🟠 #1 刺客公会成员击杀后恢复正常掉落（使用友方排除名单），凤凰客栈/提斯·安迪尔/平民仍不掉
    Entity guild_killer = reg.create_entity();
    reg.emplace<PositionComponent>(guild_killer, PositionComponent{.coord = {8, 8}, .elevation = ElevationLevel::Street, .sector = SectorId::PhoenixInnQuarter});
    reg.emplace<ActorComponent>(guild_killer, ActorComponent{"公会刺客", Faction::CityAssassinsGuild, 20, 20, true});
    // 多次击杀确保概率掉落触发，且验证友方阵营绝对 0 掉落
    bool guild_dropped = false;
    for (int i = 0; i < 20 && !guild_dropped; ++i) {
        Entity g = reg.create_entity();
        reg.emplace<PositionComponent>(g, PositionComponent{.coord = {8, 8}, .elevation = ElevationLevel::Street, .sector = SectorId::PhoenixInnQuarter});
        reg.emplace<ActorComponent>(g, ActorComponent{"公会刺客", Faction::CityAssassinsGuild, 10, 10, true});
        size_t before = state.loot.ground_drops.size();
        CombatSystem::apply_damage(ent.kalam, g, 999, DamageType::PhysicalSlash, reg, &state, &logs, false);
        if (state.loot.ground_drops.size() > before) guild_dropped = true;
    }
    CHECK(guild_dropped);

    size_t drops_before_friendly = state.loot.ground_drops.size();
    CombatSystem::apply_damage(ent.kalam, ent.guard, 999, DamageType::PhysicalSlash, reg, &state, &logs, false);
    CombatSystem::apply_damage(ent.kalam, ent.rake, 9999, DamageType::PhysicalSlash, reg, &state, &logs, false);
    CHECK(state.loot.ground_drops.size() == drops_before_friendly);

    // 3. 🟠 #2 暗影斗篷 (rashan_veil) 覆盖当前主控（卡拉姆）与全小队，AI 判定生效
    reg.get<StealthComponent>(ent.kalam).in_stealth = false;
    REQUIRE(GameCommands::cast_spell_index(2, ctx));
    CHECK(reg.get<StealthComponent>(ent.kalam).in_stealth);
    CHECK(reg.get<StealthComponent>(ent.quick_ben).in_stealth);

    // 4. 🟠 #3 提兰火浪 (wave_of_tellann) 群体范围不伤及凤凰客栈友军（克鲁普）
    Entity fresh_enemy = reg.create_entity();
    reg.emplace<PositionComponent>(fresh_enemy, PositionComponent{.coord = {5, 5}, .elevation = ElevationLevel::Street, .sector = SectorId::PhoenixInnQuarter});
    reg.emplace<ActorComponent>(fresh_enemy, ActorComponent{"敌方爪牙", Faction::ImperialClaw, 100, 100, true});
    reg.get<PositionComponent>(ent.quick_ben).coord = {4, 5};
    reg.get<PositionComponent>(ent.quick_ben).elevation = ElevationLevel::Street;
    reg.get<PositionComponent>(ent.kruppe).coord = {6, 5}; // 距爆心 1 格
    reg.get<PositionComponent>(ent.kruppe).elevation = ElevationLevel::Street;
    int32_t kruppe_hp0 = reg.get<ActorComponent>(ent.kruppe).hp;
    ctx.selected_target = fresh_enemy;
    REQUIRE(GameCommands::cast_spell_index(1, ctx));
    CHECK_FALSE(reg.get<ActorComponent>(fresh_enemy).is_alive);
    CHECK(reg.get<ActorComponent>(ent.kruppe).hp == kruppe_hp0);

    // 5. 🟡 施法者阵亡后禁止施法
    reg.get<ActorComponent>(ent.quick_ben).is_alive = false;
    state.warren.spell_cooldowns.clear();
    CHECK_FALSE(GameCommands::cast_spell_index(0, ctx));
    CHECK_FALSE(WarrenSystem::cast_spell_by_id(ent.quick_ben, reg, state, "rashan_veil", {4, 5}, &logs, false));
}

TEST_CASE("Gameplay polish: non-hostile spell guard, stealth TTL & break, Act1 local claw, MoonSpawn baseline, corpse cleanup & actor_id") {
    Registry reg;
    WorldManager world = WorldManager::create_darujhistan_world();
    WorldState state;
    BootstrapEntities ent = GameBootstrap::new_game(reg, world, state);
    GameContext ctx{
        .reg = reg, .world = &world, .fallback_map = &world.active_map(), .state = state,
        .kalam = ent.kalam, .quick_ben = ent.quick_ben, .claw = ent.claw_agent,
        .selected_target = NULL_ENTITY, .view_elevation = ElevationLevel::Street,
        .show_game_over_modal = false, .show_epilogue_modal = false, .logs = {}
    };

    // 1. 范围法术选中非敌对目标（公会刺客，且范围无敌对）直接拒绝，不耗压力与冷却
    Entity guild_npc = reg.create_entity();
    reg.emplace<PositionComponent>(guild_npc, PositionComponent{
        .coord = {15, 12}, .elevation = ElevationLevel::Street, .sector = SectorId::PhoenixInnQuarter
    });
    reg.emplace<ActorComponent>(guild_npc, ActorComponent{"刺客公会哨兵", Faction::CityAssassinsGuild, 80, 80, true, "guild_sentinel"});
    reg.get<PositionComponent>(ent.quick_ben).coord = {14, 12};
    reg.get<PositionComponent>(ent.quick_ben).elevation = ElevationLevel::Street;
    float stress_before = reg.get<WarrenChannelerComponent>(ent.quick_ben).current_stress;
    ctx.selected_target = guild_npc;
    CHECK_FALSE(GameCommands::cast_spell_index(1, ctx)); // wave_of_tellann
    CHECK(reg.get<WarrenChannelerComponent>(ent.quick_ben).current_stress == doctest::Approx(stress_before));
    CHECK(state.warren.spell_cooldowns.find("wave_of_tellann") == state.warren.spell_cooldowns.end());

    // 2. 隐匿持续回合到期自动解除 + 进攻性施法破隐
    reg.get<StealthComponent>(ent.kalam).in_stealth = false;
    reg.get<StealthComponent>(ent.kalam).stealth_turns = 0;
    REQUIRE(GameCommands::cast_spell_index(2, ctx)); // rashan_veil -> stealth_turns = 4 -> after advance_turn = 3
    CHECK(reg.get<StealthComponent>(ent.kalam).in_stealth);
    CHECK(reg.get<StealthComponent>(ent.kalam).stealth_turns == 3);
    CHECK(reg.get<StealthComponent>(ent.quick_ben).in_stealth);
    // 进攻性法术破隐
    reg.get<PositionComponent>(ent.claw_agent).coord = {reg.get<PositionComponent>(ent.quick_ben).coord.x + 1, reg.get<PositionComponent>(ent.quick_ben).coord.y};
    reg.get<PositionComponent>(ent.claw_agent).elevation = ElevationLevel::Street;
    ctx.selected_target = ent.claw_agent;
    REQUIRE(GameCommands::cast_spell_index(0, ctx)); // shadowfire_tempest
    CHECK_FALSE(reg.get<StealthComponent>(ent.quick_ben).in_stealth);
    // 按比例行动力：若施法未交出世界回合，隐匿剩余 3 回合需推进 3 次世界回合到期解除
    GameCommands::execute(GameAction::Wait, ctx);
    GameCommands::execute(GameAction::Wait, ctx);
    if (reg.get<StealthComponent>(ent.kalam).in_stealth) {
        GameCommands::execute(GameAction::Wait, ctx);
    }
    CHECK_FALSE(reg.get<StealthComponent>(ent.kalam).in_stealth);

    // 3. just_cast_spell_id 存档往返保留
    state.warren.spell_cooldowns.clear();
    state.warren.spell_cooldowns["shadowfire_tempest"] = 4;
    state.warren.just_cast_spell_id = "shadowfire_tempest";
    std::vector<std::string> sl_logs;
    std::string tmp_save = "assets/saves/test_polish_roundtrip.json";
    REQUIRE(SaveLoadSystem::save_game(tmp_save, reg, world.active_map(), state, ent.kalam, sl_logs, &world));
    Registry reg2;
    WorldManager world2 = WorldManager::create_darujhistan_world();
    WorldState state2;
    Entity loaded_player = NULL_ENTITY;
    REQUIRE(SaveLoadSystem::load_game(tmp_save, reg2, world2.active_map(), state2, loaded_player, sl_logs, &world2));
    CHECK(state2.warren.just_cast_spell_id == "shadowfire_tempest");
    state2.warren.tick_cooldowns();
    CHECK(state2.warren.spell_cooldowns["shadowfire_tempest"] == 4);

    // 4. 第一幕仅看凤凰城区爪牙：其他区块仍有存活爪牙时仍可推进至第二幕
    Registry act_reg;
    WorldManager act_world = WorldManager::create_darujhistan_world();
    WorldState act_state;
    BootstrapEntities act_ent = GameBootstrap::new_game(act_reg, act_world, act_state);
    Entity remote_claw = act_reg.create_entity();
    act_reg.emplace<PositionComponent>(remote_claw, PositionComponent{
        .coord = {10, 10}, .elevation = ElevationLevel::Street, .sector = SectorId::MajestyHallEstate
    });
    act_reg.emplace<ActorComponent>(remote_claw, ActorComponent{"庄园帝国副官", Faction::ImperialClaw, 200, 200, true, "adjunct_lorn"});
    act_reg.get<ActorComponent>(act_ent.claw_agent).is_alive = false;
    std::vector<std::string> st_logs;
    StorylineSystem::check_progression(act_reg, act_world.active_map(), act_state, st_logs);
    CHECK(act_state.storyline.current_act == StoryAct::Act2_TyrantAwakening);

    // 5. 漂浮城暗影契约：接取前已有爪牙尸体时不会一接就完成，需接取后再击杀一名
    Registry q_reg;
    WorldManager q_world = WorldManager::create_darujhistan_world();
    WorldState q_state;
    BootstrapEntities q_ent = GameBootstrap::new_game(q_reg, q_world, q_state);
    q_reg.get<ActorComponent>(q_ent.claw_agent).is_alive = false; // 接取前已死亡
    q_reg.get<PositionComponent>(q_ent.kalam).coord = q_reg.get<PositionComponent>(q_ent.rake).coord;
    std::vector<std::string> q_logs;
    SideQuestSystem::update_quests(q_reg, q_state, q_ent.kalam, q_logs);
    auto* q3 = SideQuestSystem::find_quest(q_state, SideQuestId::MoonSpawnWhisper);
    REQUIRE(q3 != nullptr);
    CHECK(q3->status == QuestStatus::Active);
    CHECK(q3->baseline_count == 1);
    // 再击杀一名新爪牙 -> 完成
    Entity new_claw = q_reg.create_entity();
    q_reg.emplace<PositionComponent>(new_claw, PositionComponent{.coord = {8, 8}, .elevation = ElevationLevel::Street, .sector = SectorId::PhoenixInnQuarter});
    q_reg.emplace<ActorComponent>(new_claw, ActorComponent{"新帝国爪牙", Faction::ImperialClaw, 0, 80, false, "claw_assassin"});
    SideQuestSystem::update_quests(q_reg, q_state, q_ent.kalam, q_logs);
    CHECK(q3->status == QuestStatus::Completed);

    // 6. 过期普通敌军尸体通过 destroy_entity 清理，且受保护关键角色不被销毁
    q_reg.get<ActorComponent>(new_claw).death_turn = 1;
    size_t cleaned = CombatSystem::cleanup_expired_corpses(q_reg, q_state, 10, nullptr, 8);
    CHECK(cleaned >= 1);
    CHECK_FALSE(q_reg.is_alive(new_claw));
    CHECK(q_reg.is_alive(q_ent.kalam));
    CHECK(q_state.storyline.destroyed_claw_demon_corpses >= 1);

    // 7. actor_id 解耦显示译名：修改克鲁普 name 后仍可打开克鲁普对话
    q_reg.get<ActorComponent>(q_ent.kruppe).name = "无名圆润贤者 (Renamed)";
    auto dlg = DialogueSystem::get_dialogue_for(q_ent.kruppe, q_ent.kalam, q_reg);
    CHECK(dlg.speaker_title.find("凤凰客栈") != std::string::npos);
}

TEST_CASE("Edge cases: no-target hostile spell abort & legacy save stealth/MoonSpawn migration") {
    Registry reg;
    WorldManager world = WorldManager::create_darujhistan_world();
    WorldState state;
    BootstrapEntities ent = GameBootstrap::new_game(reg, world, state);
    GameContext ctx{
        .reg = reg, .world = &world, .fallback_map = &world.active_map(), .state = state,
        .kalam = ent.kalam, .quick_ben = ent.quick_ben, .claw = ent.claw_agent,
        .selected_target = NULL_ENTITY, .view_elevation = ElevationLevel::Street,
        .show_game_over_modal = false, .show_epilogue_modal = false, .logs = {}
    };

    // 1. 场上无任何存活敌对目标时，敌对法术直接取消，不耗压力与冷却
    reg.get<ActorComponent>(ent.claw_agent).is_alive = false;
    float stress0 = reg.get<WarrenChannelerComponent>(ent.quick_ben).current_stress;
    CHECK_FALSE(GameCommands::cast_spell_index(0, ctx));
    CHECK_FALSE(GameCommands::cast_spell_index(1, ctx));
    CHECK(reg.get<WarrenChannelerComponent>(ent.quick_ben).current_stress == doctest::Approx(stress0));
    CHECK(state.warren.spell_cooldowns.empty());

    // 2. 模拟旧存档：删除 stealth_turns 与 MoonSpawnWhisper 的 baseline_count，读档自动迁移
    auto* q3 = SideQuestSystem::find_quest(state, SideQuestId::MoonSpawnWhisper);
    REQUIRE(q3 != nullptr);
    q3->status = QuestStatus::Active;
    reg.get<StealthComponent>(ent.kalam).in_stealth = true;
    std::vector<std::string> sl_logs;
    std::string legacy_path = "assets/saves/test_legacy_edge_migration.json";
    REQUIRE(SaveLoadSystem::save_game(legacy_path, reg, world.active_map(), state, ent.kalam, sl_logs, &world));

    // 手动剥离新字段以模拟旧版存档 JSON
    {
        std::string resolved = resolve_writable_path(legacy_path);
        std::ifstream ifs(resolved);
        nlohmann::json j = nlohmann::json::parse(ifs);
        for (auto& ej : j["entities"]) {
            if (ej.contains("stealth")) ej["stealth"].erase("stealth_turns");
        }
        for (auto& qj : j["side_quests"]["quests"]) {
            qj.erase("baseline_count");
        }
        std::ofstream ofs(resolved);
        ofs << j.dump(2);
    }

    Registry reg2;
    WorldManager world2 = WorldManager::create_darujhistan_world();
    WorldState state2;
    Entity loaded_player = NULL_ENTITY;
    REQUIRE(SaveLoadSystem::load_game(legacy_path, reg2, world2.active_map(), state2, loaded_player, sl_logs, &world2));
    CHECK(reg2.get<StealthComponent>(loaded_player).in_stealth);
    CHECK(reg2.get<StealthComponent>(loaded_player).stealth_turns == 3);
    auto* q3_loaded = SideQuestSystem::find_quest(state2, SideQuestId::MoonSpawnWhisper);
    REQUIRE(q3_loaded != nullptr);
    CHECK(q3_loaded->baseline_count >= 1);
    SideQuestSystem::update_quests(reg2, state2, loaded_player, sl_logs);
    CHECK(q3_loaded->status == QuestStatus::Active);
}

TEST_CASE("Tiled 1.10 .tmj maps load for all 5 sectors and SpriteAtlas BMP/manifest assets are valid") {
    WorldManager world = WorldManager::create_darujhistan_world();
    const SectorId sectors[5] = {
        SectorId::PhoenixInnQuarter,
        SectorId::DarujhistanCatacombs,
        SectorId::GadrobiHillsBarrow,
        SectorId::MajestyHallEstate,
        SectorId::LakeAzurShore
    };
    for (SectorId sid : sectors) {
        REQUIRE(world.has_sector(sid));
        const auto& sec = world.get_sector(sid);
        CHECK(sec.loaded_from_tiled());
        CHECK(!sec.get_portals().empty());
    }

    // 校验凤凰客栈既有建筑与屋顶，又有窄巷与下水道格栅
    const auto& inn_map = world.get_sector(SectorId::PhoenixInnQuarter).map();
    CHECK(inn_map.get_cell({4, 4}, ElevationLevel::Street).terrain == TileTerrain::BuildingWall);
    CHECK(inn_map.get_cell({4, 4}, ElevationLevel::Rooftop).terrain == TileTerrain::SlateRooftop);
    CHECK(inn_map.get_cell({2, 4}, ElevationLevel::Street).terrain == TileTerrain::SewerGrateStairs);
    CHECK(inn_map.get_cell({10, 4}, ElevationLevel::Street).terrain == TileTerrain::NarrowAlley);

    // 校验蓝湖畔的地下阿扎斯古树节点与西蒙迪庄园的平顶露台
    const auto& lake_map = world.get_sector(SectorId::LakeAzurShore).map();
    CHECK(lake_map.get_cell({10, 10}, ElevationLevel::Underground).terrain == TileTerrain::AzathRootNode);
    const auto& estate_map = world.get_sector(SectorId::MajestyHallEstate).map();
    CHECK(estate_map.get_cell({11, 3}, ElevationLevel::Rooftop).terrain == TileTerrain::FlatTerrace);

    // 校验精灵图集 manifest 与 32-bit BGRA BMP 文件头
    std::string manifest_path = resolve_asset_path("assets/sprites/atlas_manifest.json");
    std::ifstream mfs(manifest_path);
    REQUIRE(mfs.is_open());
    nlohmann::json mj = nlohmann::json::parse(mfs);
    REQUIRE(mj.contains("tiles"));
    REQUIRE(mj.contains("actors"));
    CHECK(mj["tiles"]["cols"].get<int>() == 8);
    CHECK(mj["actors"]["cols"].get<int>() == 6);

    for (const char* key : {"tiles", "actors"}) {
        std::string bmp_path = resolve_asset_path(mj[key]["sheet"].get<std::string>());
        std::ifstream bfs(bmp_path, std::ios::binary);
        REQUIRE(bfs.is_open());
        char hdr[30]{};
        bfs.read(hdr, sizeof(hdr));
        REQUIRE(bfs.gcount() == static_cast<std::streamsize>(sizeof(hdr)));
        CHECK(hdr[0] == 'B');
        CHECK(hdr[1] == 'M');
        uint16_t bpp = static_cast<uint16_t>(static_cast<uint8_t>(hdr[28]) | (static_cast<uint8_t>(hdr[29]) << 8));
        CHECK(bpp == 32);
    }
}

TEST_CASE("Enemy visible sight cone (LOS-clipped) and patrol/suspicious intent preview") {
    Registry reg;
    WorldManager world = WorldManager::create_darujhistan_world();
    WorldState state;
    BootstrapEntities ent = GameBootstrap::new_game(reg, world, state);
    const auto& map = world.active_map();

    // 将帝国爪牙放到 (10, 8) 街面，配置朝北巡逻路径 (10, 4) -> (10, 12)
    auto& cpos = reg.get<PositionComponent>(ent.claw_agent);
    cpos.coord = {10, 8};
    cpos.elevation = ElevationLevel::Street;
    cpos.sector = SectorId::PhoenixInnQuarter;
    auto& cai = reg.get<AIComponent>(ent.claw_agent);
    cai.state = AIBehaviorState::Patrol;
    cai.sight_range = 6;
    cai.patrol_waypoints = {{10, 4}, {10, 12}};
    cai.current_waypoint_idx = 0;

    auto snap_patrol = TacticalOverlaySystem::build_overlay_snapshot(
        reg, map, state, NULL_ENTITY, SectorId::PhoenixInnQuarter);

    // 仅包含敌对 AI（凤凰客栈克鲁普/克罗库斯/平民卫兵等友方或中立不生成敌对扇区）
    REQUIRE(snap_patrol.enemy_vision_intents.size() == 1);
    const auto& ov_p = snap_patrol.enemy_vision_intents[0];
    CHECK(ov_p.enemy == ent.claw_agent);
    CHECK(ov_p.intent_tag == "巡逻");
    CHECK(ov_p.has_intent_goal);
    CHECK(ov_p.intent_path.size() >= 2);
    CHECK(!ov_p.vision_tiles.empty());

    // 校验视野扇区不包含建筑墙体格（如 (4,4) 或 (9,5) 若为 BuildingWall）
    for (const Vec2i& vt : ov_p.vision_tiles) {
        CHECK(map.get_cell(vt, ElevationLevel::Street).terrain != TileTerrain::BuildingWall);
    }

    // 切换至 Suspicious 状态：视野扇区宽度扩大，覆盖瓦片数 >= Patrol
    cai.state = AIBehaviorState::Suspicious;
    cai.target_interest_pos = {10, 5};
    auto snap_susp = TacticalOverlaySystem::build_overlay_snapshot(
        reg, map, state, NULL_ENTITY, SectorId::PhoenixInnQuarter);
    REQUIRE(snap_susp.enemy_vision_intents.size() == 1);
    CHECK(snap_susp.enemy_vision_intents[0].intent_tag == "调查");
    CHECK(snap_susp.enemy_vision_intents[0].vision_tiles.size() >= ov_p.vision_tiles.size());
}

TEST_CASE("OpenXcom + BrogueCE: rooftop collapse fall+stun, gas diffusion, grate seepage, confined detonation vs open fire wall") {
    Registry reg;
    WorldManager world = WorldManager::create_darujhistan_world();
    WorldState state;
    BootstrapEntities ent = GameBootstrap::new_game(reg, world, state);
    auto& map = world.active_map();
    std::vector<std::string> logs;

    // 1. OpenXcom 屋顶塌方坠落 + 眩晕
    Entity roof_enemy = reg.create_entity();
    reg.emplace<PositionComponent>(roof_enemy, PositionComponent{
        .coord = {4, 4}, .elevation = ElevationLevel::Rooftop, .sector = SectorId::PhoenixInnQuarter
    });
    reg.emplace<ActorComponent>(roof_enemy, ActorComponent{"屋顶爪牙", Faction::ImperialClaw, 120, 120, true, "claw_roof"});
    int32_t fallen = HazardSystem::collapse_rooftop_with_fall(
        {4, 4}, reg, map, &state, SectorId::PhoenixInnQuarter, &logs, ent.kalam);
    CHECK(fallen == 1);
    CHECK(reg.get<PositionComponent>(roof_enemy).elevation == ElevationLevel::Street);
    CHECK(reg.get<ActorComponent>(roof_enemy).hp == 120 - 32);
    CHECK(TacticalCombatSystem::is_stunned(roof_enemy, reg));

    // 2. BrogueCE 瓦斯元胞扩散 + 下水道格栅垂直渗流 (Underground (2,4) -> Street (2,4))
    state.hazards.active_gas_clouds.clear();
    state.hazards.active_fires.clear();
    REQUIRE(map.get_cell({2, 4}, ElevationLevel::Underground).terrain == TileTerrain::SewerGrateStairs);
    HazardSystem::spawn_gas_leak(state, {2, 4}, ElevationLevel::Underground, 80.0f, SectorId::PhoenixInnQuarter);
    HazardSystem::update_environment(reg, map, state, logs, SectorId::PhoenixInnQuarter);

    bool seeped_to_street = false;
    bool diffused_in_tunnel = false;
    for (const auto& c : state.hazards.active_gas_clouds) {
        if (c.pos == Vec2i{2, 4} && c.elev == ElevationLevel::Street && c.concentration >= 14.0f) {
            seeped_to_street = true;
        }
        if (c.elev == ElevationLevel::Underground && c.pos != Vec2i{2, 4}) {
            diffused_in_tunnel = true;
        }
    }
    CHECK(seeped_to_street);
    CHECK(diffused_in_tunnel);

    // 3. 开阔街面稀薄瓦斯 (conc=45, 无围合) 点燃 -> 转为 3 回合蓝火火墙（不塌屋顶），每回合灼烧停留者
    state.hazards.active_gas_clouds.clear();
    state.hazards.active_fires.clear();
    Entity open_victim = reg.create_entity();
    reg.emplace<PositionComponent>(open_victim, PositionComponent{
        .coord = {1, 14}, .elevation = ElevationLevel::Street, .sector = SectorId::PhoenixInnQuarter
    });
    reg.emplace<ActorComponent>(open_victim, ActorComponent{"街面测试目标", Faction::ImperialClaw, 100, 100, true, "open_test"});
    HazardSystem::spawn_gas_leak(state, {1, 14}, ElevationLevel::Street, 45.0f, SectorId::PhoenixInnQuarter);
    REQUIRE(HazardSystem::check_and_detonate_gas({1, 14}, ElevationLevel::Street, reg, map, state, logs, SectorId::PhoenixInnQuarter));
    CHECK(state.hazards.active_fires.size() == 1);
    CHECK(reg.get<ActorComponent>(open_victim).hp == 100 - 18); // 仅火墙灼烧 18，非 65 爆燃
    HazardSystem::update_environment(reg, map, state, logs, SectorId::PhoenixInnQuarter);
    CHECK(reg.get<ActorComponent>(open_victim).hp == 100 - 36); // 下回合继续灼烧

    // 4. 窄巷 NarrowAlley (10,4) 即使中等浓度 (conc=45) 点燃 -> 密闭剧烈爆燃 (65 伤)
    state.hazards.active_gas_clouds.clear();
    state.hazards.active_fires.clear();
    REQUIRE(map.get_cell({10, 4}, ElevationLevel::Street).terrain == TileTerrain::NarrowAlley);
    Entity alley_victim = reg.create_entity();
    reg.emplace<PositionComponent>(alley_victim, PositionComponent{
        .coord = {10, 4}, .elevation = ElevationLevel::Street, .sector = SectorId::PhoenixInnQuarter
    });
    reg.emplace<ActorComponent>(alley_victim, ActorComponent{"窄巷爪牙", Faction::ImperialClaw, 120, 120, true, "alley_test"});
    HazardSystem::spawn_gas_leak(state, {10, 4}, ElevationLevel::Street, 45.0f, SectorId::PhoenixInnQuarter);
    REQUIRE(HazardSystem::check_and_detonate_gas({10, 4}, ElevationLevel::Street, reg, map, state, logs, SectorId::PhoenixInnQuarter));
    CHECK(reg.get<ActorComponent>(alley_victim).hp == 120 - 65);
}

TEST_CASE("Proportional action energy cost allows chained light actions and skips AI on zero-cost UI") {
    Registry reg;
    WorldManager world = WorldManager::create_darujhistan_world();
    WorldState state;
    DataLoader::load_spells("assets/data/spells.json");

    Entity kalam = reg.create_entity();
    reg.emplace<ActorComponent>(kalam, ActorComponent{"卡拉姆·梅哈尔", Faction::Bridgeburners, 180, 180, true, "kalam_mekhar"});
    reg.emplace<PositionComponent>(kalam, PositionComponent{
        .coord = {1, 14}, .elevation = ElevationLevel::Street, .can_climb_roofs = true, .rooftop_jump_range = 3, .sector = SectorId::PhoenixInnQuarter
    });
    reg.emplace<TurnEnergyComponent>(kalam, TurnEnergyComponent{.energy = 1350, .speed = 1350});
    reg.emplace<ReactionComponent>(kalam, ReactionComponent{.reactions = 70});

    Entity qben = reg.create_entity();
    reg.emplace<ActorComponent>(qben, ActorComponent{"快本·阿达汉", Faction::Bridgeburners, 120, 120, true, "quick_ben"});
    reg.emplace<PositionComponent>(qben, PositionComponent{
        .coord = {1, 13}, .elevation = ElevationLevel::Street, .sector = SectorId::PhoenixInnQuarter
    });
    reg.emplace<TurnEnergyComponent>(qben, TurnEnergyComponent{.energy = 1100, .speed = 1100});
    WarrenChannelerComponent wc;
    wc.max_safe_stress = 110.0f;
    wc.affinities[WarrenType::Telas] = 85.0f;
    wc.affinities[WarrenType::Rashan] = 90.0f;
    reg.emplace<WarrenChannelerComponent>(qben, std::move(wc));

    Entity enemy = reg.create_entity();
    reg.emplace<ActorComponent>(enemy, ActorComponent{"帝国爪牙特工", Faction::ImperialClaw, 110, 110, true, "claw_assassin"});
    reg.emplace<PositionComponent>(enemy, PositionComponent{
        .coord = {12, 14}, .elevation = ElevationLevel::Street, .sector = SectorId::PhoenixInnQuarter
    });
    reg.emplace<TurnEnergyComponent>(enemy, TurnEnergyComponent{.energy = 0, .speed = 1000});
    AIComponent ai;
    ai.state = AIBehaviorState::Patrol;
    ai.patrol_waypoints = {{12, 14}, {13, 14}};
    reg.emplace<AIComponent>(enemy, std::move(ai));

    state.squad.kalam_entity = kalam;
    state.squad.quick_ben_entity = qben;
    state.squad.active_slot = SquadMemberSlot::Kalam;

    GameContext ctx{
        .reg = reg, .world = &world, .fallback_map = &world.active_map(), .state = state,
        .kalam = kalam, .quick_ben = qben, .claw = enemy, .selected_target = enemy,
        .view_elevation = ElevationLevel::Street,
        .show_game_over_modal = false, .show_epilogue_modal = false, .logs = {}
    };

    // 1. 0 消耗动作（切换视口层级）不扣能量也不推进世界 tick
    uint64_t tick0 = state.turn.global_tick_count;
    CHECK(GameCommands::action_cost(GameAction::ToggleElevation) == 0);
    GameCommands::execute(GameAction::ToggleElevation, ctx);
    CHECK(reg.get<TurnEnergyComponent>(kalam).energy == 1350);
    CHECK(state.turn.global_tick_count == tick0);
    ctx.view_elevation = ElevationLevel::Street;

    // 2. 速度 1350、起始能量 1350：第一次移动 (-250 -> 1100 >= 1000) 不交出回合，AI 不动
    REQUIRE(GameCommands::execute(GameAction::MoveEast, ctx));
    CHECK(reg.get<TurnEnergyComponent>(kalam).energy == 1100);
    CHECK(state.turn.global_tick_count == tick0);

    // 3. 第二次移动 (-250 -> 850 < 1000) 交出回合，推进世界 tick 并重新充能回 >=1000
    REQUIRE(GameCommands::execute(GameAction::MoveEast, ctx));
    CHECK(state.turn.global_tick_count > tick0);
    CHECK(reg.get<TurnEnergyComponent>(kalam).energy >= 1000);

    // 4. 施法 (-600) 紧接移动 (-250)：验证累计扣能而非双倍扣 1000
    reg.get<TurnEnergyComponent>(kalam).energy = 1900;
    uint64_t tick_before_spell = state.turn.global_tick_count;
    REQUIRE(GameCommands::cast_spell_index(2, ctx)); // rashan_veil -> 600 cost -> 1300 >= 1000
    CHECK(reg.get<TurnEnergyComponent>(kalam).energy == 1300);
    CHECK(state.turn.global_tick_count == tick_before_spell);
    REQUIRE(GameCommands::execute(GameAction::MoveEast, ctx)); // 250 cost -> 1050 >= 1000
    CHECK(reg.get<TurnEnergyComponent>(kalam).energy == 1050);
    CHECK(state.turn.global_tick_count == tick_before_spell);
}

TEST_CASE("Reaction-score overwatch compares reactions*energy, honors stealth ambush, and preserves failed shots") {
    Registry reg;
    DarujhistanMap map(16, 16);
    WorldState state;
    std::vector<std::string> logs;

    Entity kalam = reg.create_entity();
    reg.emplace<ActorComponent>(kalam, ActorComponent{"卡拉姆·梅哈尔", Faction::Bridgeburners, 180, 180, true, "kalam_mekhar"});
    reg.emplace<PositionComponent>(kalam, PositionComponent{
        .coord = {4, 14}, .elevation = ElevationLevel::Street, .sector = SectorId::PhoenixInnQuarter
    });
    reg.emplace<TurnEnergyComponent>(kalam, TurnEnergyComponent{.energy = 1000, .speed = 1350});
    reg.emplace<ReactionComponent>(kalam, ReactionComponent{.reactions = 70});
    reg.emplace<StealthComponent>(kalam, StealthComponent{.in_stealth = false, .stealth_power = 85.0f, .stealth_turns = 0});

    Entity claw = reg.create_entity();
    reg.emplace<ActorComponent>(claw, ActorComponent{"帝国爪牙特工", Faction::ImperialClaw, 120, 120, true, "claw_assassin"});
    reg.emplace<PositionComponent>(claw, PositionComponent{
        .coord = {6, 14}, .elevation = ElevationLevel::Street, .sector = SectorId::PhoenixInnQuarter
    });
    reg.emplace<TurnEnergyComponent>(claw, TurnEnergyComponent{.energy = 300, .speed = 1050});
    reg.emplace<ReactionComponent>(claw, ReactionComponent{.reactions = 50});

    // 1. 警戒方反应力 70 × 1.0 = 70 > 移动方 50 × 0.3 = 15 -> 拦截命中，消耗哨戒次数
    REQUIRE(TacticalCombatSystem::enter_overwatch(kalam, SquadMemberSlot::Kalam, reg, state, logs));
    int32_t hp0 = reg.get<ActorComponent>(claw).hp;
    CHECK(TacticalCombatSystem::check_overwatch_triggers(claw, reg, map, state, logs));
    CHECK(reg.get<ActorComponent>(claw).hp < hp0);
    CHECK(state.tactics.active_overwatches.empty());

    // 2. 警戒方低能量 (70 × 0.2 = 14) <= 移动方满能量 (65 × 1.0 = 65) -> 判定失败，哨戒保留且打印玩家提示
    reg.get<TurnEnergyComponent>(kalam).energy = 200;
    reg.get<TurnEnergyComponent>(claw).energy = 1000;
    reg.get<ReactionComponent>(claw).reactions = 65;
    REQUIRE(TacticalCombatSystem::enter_overwatch(kalam, SquadMemberSlot::Kalam, reg, state, logs));
    int32_t hp1 = reg.get<ActorComponent>(claw).hp;
    logs.clear();
    CHECK_FALSE(TacticalCombatSystem::check_overwatch_triggers(claw, reg, map, state, logs));
    CHECK(reg.get<ActorComponent>(claw).hp == hp1);
    REQUIRE(state.tactics.active_overwatches.size() == 1);
    CHECK(state.tactics.active_overwatches[0].shots_remaining == 1);
    CHECK_FALSE(logs.empty());

    // 3. 隐匿伏击例外：警戒方低能量但处于隐匿状态 -> 必定命中且破隐
    reg.get<StealthComponent>(kalam).in_stealth = true;
    reg.get<StealthComponent>(kalam).stealth_turns = 2;
    CHECK(TacticalCombatSystem::check_overwatch_triggers(claw, reg, map, state, logs));
    CHECK(reg.get<ActorComponent>(claw).hp < hp1);
    CHECK_FALSE(reg.get<StealthComponent>(kalam).in_stealth);
    CHECK(state.tactics.active_overwatches.empty());

    // 4. ReactionComponent 存档往返校验
    std::vector<std::string> slogs, llogs;
    REQUIRE(SaveLoadSystem::save_game("assets/saves/test_reaction_rt.json", reg, map, state, kalam, slogs, nullptr));
    Registry fresh_reg;
    WorldState fresh_state;
    Entity rebuilt_k = NULL_ENTITY;
    REQUIRE(SaveLoadSystem::load_game("assets/saves/test_reaction_rt.json", fresh_reg, map, fresh_state, rebuilt_k, llogs, nullptr));
    REQUIRE(rebuilt_k != NULL_ENTITY);
    REQUIRE(fresh_reg.has<ReactionComponent>(rebuilt_k));
    CHECK(fresh_reg.get<ReactionComponent>(rebuilt_k).reactions == 70);
}

TEST_CASE("MoraleSystem: damage, ally death, fire panic, bravery growth, panicked AI flee, and save/load") {
    Registry reg;
    DarujhistanMap map(16, 12);
    for (int32_t y = 0; y < 12; ++y) {
        for (int32_t x = 0; x < 16; ++x) {
            auto& sc = map.get_cell({x, y}, ElevationLevel::Street);
            sc.terrain = TileTerrain::OpenPaved;
            sc.blocks_movement = false;
            sc.blocks_sight = false;
        }
    }
    WorldState state;
    std::vector<std::string> logs;

    Entity kalam = reg.create_entity();
    reg.emplace<ActorComponent>(kalam, ActorComponent{.name = "卡拉姆", .faction = Faction::Bridgeburners, .hp = 180, .max_hp = 180, .is_alive = true, .actor_id = "kalam_mekhar"});
    reg.emplace<PositionComponent>(kalam, PositionComponent{.coord = {5, 6}, .elevation = ElevationLevel::Street});
    reg.emplace<TurnEnergyComponent>(kalam, TurnEnergyComponent{.energy = 1000, .speed = 1350});
    reg.emplace<MoraleComponent>(kalam, MoraleComponent{.morale = 100, .bravery = 95, .bravery_exp = 0, .panicked_turns = 0});

    Entity claw1 = reg.create_entity();
    reg.emplace<ActorComponent>(claw1, ActorComponent{.name = "爪牙甲", .faction = Faction::ImperialClaw, .hp = 100, .max_hp = 100, .is_alive = true, .actor_id = "claw_assassin"});
    reg.emplace<PositionComponent>(claw1, PositionComponent{.coord = {7, 6}, .elevation = ElevationLevel::Street});
    reg.emplace<TurnEnergyComponent>(claw1, TurnEnergyComponent{.energy = 1000, .speed = 1000});
    AIComponent ai1; ai1.state = AIBehaviorState::Combat; ai1.sight_range = 7; ai1.attack_range = 2; ai1.attack_power = 25;
    reg.emplace<AIComponent>(claw1, std::move(ai1));
    reg.emplace<MoraleComponent>(claw1, MoraleComponent{.morale = 100, .bravery = 20, .bravery_exp = 0, .panicked_turns = 0});

    Entity claw2 = reg.create_entity();
    reg.emplace<ActorComponent>(claw2, ActorComponent{.name = "爪牙乙", .faction = Faction::ImperialClaw, .hp = 30, .max_hp = 100, .is_alive = true, .actor_id = "claw_assassin"});
    reg.emplace<PositionComponent>(claw2, PositionComponent{.coord = {8, 6}, .elevation = ElevationLevel::Street});
    reg.emplace<TurnEnergyComponent>(claw2, TurnEnergyComponent{.energy = 0, .speed = 1000});
    reg.emplace<MoraleComponent>(claw2, MoraleComponent{.morale = 100, .bravery = 40, .bravery_exp = 0, .panicked_turns = 0});

    // 1. 队友阵亡 -> 同阵营同区块爪牙甲士气明显下滑
    CombatSystem::apply_damage(kalam, claw2, 50, DamageType::PhysicalSlash, reg, &state, &logs, false, false);
    CHECK_FALSE(reg.get<ActorComponent>(claw2).is_alive);
    int32_t morale_after_ally_death = reg.get<MoraleComponent>(claw1).morale;
    CHECK(morale_after_ally_death < 100);

    // 2. 低勇气单位受蓝火灼烧 -> 士气再降并触发恐慌（Panicked）
    CombatSystem::apply_damage(kalam, claw1, 25, DamageType::WarrenFire, reg, &state, &logs, false, false);
    CHECK(reg.get<MoraleComponent>(claw1).morale < morale_after_ally_death);
    // 确保即便随机 roll 恰好未触发，再低士气多次检定也会进入恐慌；对于 bravery=20 on_fire 概率为 0.95
    if (reg.get<MoraleComponent>(claw1).panicked_turns == 0) {
        MoraleSystem::roll_panic_check(claw1, true, reg, &state, &logs);
    }
    REQUIRE(reg.get<MoraleComponent>(claw1).panicked_turns > 0);
    CHECK(reg.get<AIComponent>(claw1).state == AIBehaviorState::Panicked);

    // 3. Panicked AI 回合：不攻击卡拉姆，而是向远离卡拉姆方向逃窜
    int32_t kalam_hp_before = reg.get<ActorComponent>(kalam).hp;
    int32_t dist_before = reg.get<PositionComponent>(claw1).coord.manhattan_dist(reg.get<PositionComponent>(kalam).coord);
    AISystem::update_ai_turns(reg, map, state, kalam, logs);
    CHECK(reg.get<ActorComponent>(kalam).hp == kalam_hp_before);
    int32_t dist_after = reg.get<PositionComponent>(claw1).coord.manhattan_dist(reg.get<PositionComponent>(kalam).coord);
    CHECK(dist_after > dist_before);

    // 4. 高勇气单位（bravery >= 90）抵抗着火恐慌，累积 3 次 bravery_exp 触发勇气成长
    reg.get<MoraleComponent>(kalam).bravery = 90;
    reg.get<MoraleComponent>(kalam).bravery_exp = 0;
    CHECK_FALSE(MoraleSystem::roll_panic_check(kalam, true, reg, &state, &logs));
    CHECK(reg.get<MoraleComponent>(kalam).bravery_exp == 1);
    CHECK_FALSE(MoraleSystem::roll_panic_check(kalam, true, reg, &state, &logs));
    CHECK(reg.get<MoraleComponent>(kalam).bravery_exp == 2);
    CHECK_FALSE(MoraleSystem::roll_panic_check(kalam, true, reg, &state, &logs));
    CHECK(reg.get<MoraleComponent>(kalam).bravery == 95);
    CHECK(reg.get<MoraleComponent>(kalam).bravery_exp == 0);

    // 5. MoraleComponent 存档往返校验
    std::vector<std::string> slogs, llogs;
    REQUIRE(SaveLoadSystem::save_game("assets/saves/test_morale_rt.json", reg, map, state, kalam, slogs, nullptr));
    Registry fresh_reg;
    WorldState fresh_state;
    Entity rebuilt_k = NULL_ENTITY;
    REQUIRE(SaveLoadSystem::load_game("assets/saves/test_morale_rt.json", fresh_reg, map, fresh_state, rebuilt_k, llogs, nullptr));
    REQUIRE(rebuilt_k != NULL_ENTITY);
    REQUIRE(fresh_reg.has<MoraleComponent>(rebuilt_k));
    CHECK(fresh_reg.get<MoraleComponent>(rebuilt_k).bravery == 95);
}

TEST_CASE("Cumulative Gas Obscuration: FOV, LOS, and AI detection across gas clouds") {
    Registry reg;
    DarujhistanMap map(16, 12);
    for (int32_t y = 0; y < 12; ++y) {
        for (int32_t x = 0; x < 16; ++x) {
            auto& sc = map.get_cell({x, y}, ElevationLevel::Street);
            sc.terrain = TileTerrain::OpenPaved;
            sc.blocks_movement = false;
            sc.blocks_sight = false;
        }
    }
    WorldState state;
    SectorId sec = SectorId::PhoenixInnQuarter;

    // 1. 单格标准瓦斯云 (concentration=80 -> obscuration=52 < 100)：视线仍可穿透至后方目标
    state.hazards.active_gas_clouds.push_back(GasCloud{
        .pos = {6, 6}, .elev = ElevationLevel::Street, .concentration = 80.0f, .is_combustible = true, .sector = sec
    });
    auto los_thin = TacticalCombatSystem::check_line_of_sight(
        {4, 6}, ElevationLevel::Street, {9, 6}, ElevationLevel::Street, map, &state, sec
    );
    CHECK(los_thin.clear);
    CHECK_FALSE(los_thin.obscured_by_gas);
    CHECK(los_thin.obscuration > 40.0f);
    CHECK(los_thin.obscuration < FOVSystem::OBSCURATION_THRESHOLD);

    std::vector<VisibilityState> fog;
    FOVSystem::compute_fov({4, 6}, ElevationLevel::Street, 8, map, fog, &state, sec);
    CHECK(fog[static_cast<size_t>(6 * 16 + 9)] == VisibilityState::Visible);

    // 2. 再叠一格瓦斯云 (累计 obscuration=104 >= 100)：烟雾本身可见，但后方格位视野与 LOS 被截断
    state.hazards.active_gas_clouds.push_back(GasCloud{
        .pos = {7, 6}, .elev = ElevationLevel::Street, .concentration = 80.0f, .is_combustible = true, .sector = sec
    });
    auto los_thick = TacticalCombatSystem::check_line_of_sight(
        {4, 6}, ElevationLevel::Street, {9, 6}, ElevationLevel::Street, map, &state, sec
    );
    CHECK_FALSE(los_thick.clear);
    CHECK(los_thick.obscured_by_gas);
    CHECK(los_thick.obscuration >= FOVSystem::OBSCURATION_THRESHOLD);

    std::vector<VisibilityState> fog_thick;
    FOVSystem::compute_fov({4, 6}, ElevationLevel::Street, 8, map, fog_thick, &state, sec);
    CHECK(fog_thick[static_cast<size_t>(6 * 16 + 7)] == VisibilityState::Visible);
    CHECK(fog_thick[static_cast<size_t>(6 * 16 + 9)] != VisibilityState::Visible);

    // 3. AI 侦测受沿途累积瓦斯遮蔽阻断（距离在视距内但隔着两格浓瓦斯，无法进入 Combat）
    Entity kalam = reg.create_entity();
    reg.emplace<ActorComponent>(kalam, ActorComponent{.name = "卡拉姆", .faction = Faction::Bridgeburners, .hp = 180, .max_hp = 180, .is_alive = true});
    reg.emplace<PositionComponent>(kalam, PositionComponent{.coord = {4, 6}, .elevation = ElevationLevel::Street, .sector = sec});
    reg.emplace<TurnEnergyComponent>(kalam, TurnEnergyComponent{.energy = 1000, .speed = 1350});

    Entity guard = reg.create_entity();
    reg.emplace<ActorComponent>(guard, ActorComponent{.name = "爪牙哨兵", .faction = Faction::ImperialClaw, .hp = 100, .max_hp = 100, .is_alive = true});
    reg.emplace<PositionComponent>(guard, PositionComponent{.coord = {9, 6}, .elevation = ElevationLevel::Street, .sector = sec});
    reg.emplace<TurnEnergyComponent>(guard, TurnEnergyComponent{.energy = 1000, .speed = 1000});
    AIComponent gai; gai.state = AIBehaviorState::Patrol; gai.sight_range = 7; gai.hearing_range = 2; gai.attack_range = 2;
    reg.emplace<AIComponent>(guard, std::move(gai));

    std::vector<std::string> logs;
    AISystem::update_ai_turns(reg, map, state, kalam, logs);
    CHECK(reg.get<AIComponent>(guard).state == AIBehaviorState::Patrol);
}

TEST_CASE("OpenXcom Blast Attenuation & Spreading Fire Tiles with Smoke and Scorch Marks") {
    // 1. 统一 3D 爆炸衰减公式：水平每格 -10，高度层差每层 -15
    CHECK(CombatSystem::compute_blast_damage(100, {5, 5}, ElevationLevel::Street, {5, 5}, ElevationLevel::Street) == 100);
    CHECK(CombatSystem::compute_blast_damage(100, {5, 5}, ElevationLevel::Street, {7, 5}, ElevationLevel::Street) == 80);
    CHECK(CombatSystem::compute_blast_damage(100, {5, 5}, ElevationLevel::Street, {5, 5}, ElevationLevel::Rooftop) == 85);
    CHECK(CombatSystem::compute_blast_damage(100, {5, 5}, ElevationLevel::Street, {7, 5}, ElevationLevel::Rooftop) == 65);
    CHECK(CombatSystem::compute_blast_damage(20, {5, 5}, ElevationLevel::Street, {8, 5}, ElevationLevel::Street) == 0);

    // 2. 煤气节点殉爆：街面爆心炸同距离屋顶目标伤害低于街面目标
    Registry reg;
    DarujhistanMap map(16, 12);
    for (int32_t y = 0; y < 12; ++y) {
        for (int32_t x = 0; x < 16; ++x) {
            auto& sc = map.get_cell({x, y}, ElevationLevel::Street);
            sc.terrain = TileTerrain::OpenPaved;
            sc.blocks_movement = false;
            sc.blocks_sight = false;
            sc.is_scorched = false;
        }
    }
    WorldState state;
    SectorId sec = SectorId::PhoenixInnQuarter;
    std::vector<std::string> logs;

    Entity street_target = reg.create_entity();
    reg.emplace<ActorComponent>(street_target, ActorComponent{.name = "街面靶", .faction = Faction::ImperialClaw, .hp = 200, .max_hp = 200, .is_alive = true});
    reg.emplace<PositionComponent>(street_target, PositionComponent{.coord = {8, 6}, .elevation = ElevationLevel::Street, .sector = sec});

    Entity roof_target = reg.create_entity();
    reg.emplace<ActorComponent>(roof_target, ActorComponent{.name = "屋顶靶", .faction = Faction::ImperialClaw, .hp = 200, .max_hp = 200, .is_alive = true});
    reg.emplace<PositionComponent>(roof_target, PositionComponent{.coord = {8, 6}, .elevation = ElevationLevel::Rooftop, .sector = sec});

    Entity node = reg.create_entity();
    reg.emplace<BlueFireNodeComponent>(node, BlueFireNodeComponent{
        .coord = {5, 6}, .gas_pressure = 100.0f, .is_lit = true, .is_leaking = false,
        .blast_yield = 75, .blast_radius = 4, .sector = sec, .elevation = ElevationLevel::Street
    });
    BlueFireGasSystem::detonate_gas_node(node, reg, map, &logs, 1.0f, &state);
    int32_t dmg_street = 200 - reg.get<ActorComponent>(street_target).hp;
    int32_t dmg_roof = 200 - reg.get<ActorComponent>(roof_target).hp;
    CHECK(dmg_street == 45); // 75 - 10*3 = 45
    CHECK(dmg_roof == 30);   // 75 - 10*3 - 15*1 = 30
    CHECK(dmg_roof < dmg_street);

    // 3. 持续蔓延火焰 + 延后生烟 + 不可燃浓烟 + 燃尽焦痕 + 存档往返
    state.hazards.active_gas_clouds.clear();
    state.hazards.active_fires.clear();
    Entity thrower = reg.create_entity();
    reg.emplace<ActorComponent>(thrower, ActorComponent{.name = "费德勒", .faction = Faction::Bridgeburners, .hp = 135, .max_hp = 135, .is_alive = true});
    reg.emplace<PositionComponent>(thrower, PositionComponent{.coord = {3, 3}, .elevation = ElevationLevel::Street, .sector = sec});

    // 燃烧弹落地：产生火源但不立即冒烟
    REQUIRE(BlueFireGasSystem::throw_moranth_munition(thrower, MoranthMunitionType::Burner, {5, 5}, reg, map, false, &logs, 1.0f, &state));
    REQUIRE(state.hazards.active_fires.size() == 1);
    CHECK(state.hazards.active_gas_clouds.empty());

    // 第 1 回合推进：产生不可燃浓烟，并向外蔓延 1 格新火源
    HazardSystem::update_environment(reg, map, state, logs, sec);
    CHECK(state.hazards.active_fires.size() >= 2);
    bool has_non_combustible_smoke = false;
    for (const auto& c : state.hazards.active_gas_clouds) {
        if (c.pos == Vec2i{5, 5} && !c.is_combustible && c.concentration > 0.0f) {
            has_non_combustible_smoke = true;
            break;
        }
    }
    CHECK(has_non_combustible_smoke);
    // 不可燃浓烟不会被明火引爆
    CHECK_FALSE(HazardSystem::check_and_detonate_gas({5, 5}, ElevationLevel::Street, reg, map, state, logs, sec));

    // 再推进 2 回合：原始起火格燃尽并留下焦痕地格
    HazardSystem::update_environment(reg, map, state, logs, sec);
    HazardSystem::update_environment(reg, map, state, logs, sec);
    CHECK(map.get_cell({5, 5}, ElevationLevel::Street).is_scorched);

    // 焦痕地格与火焰蔓延代数存档往返校验
    std::vector<std::string> slogs, llogs;
    REQUIRE(SaveLoadSystem::save_game("assets/saves/test_fire_scorch_rt.json", reg, map, state, thrower, slogs, nullptr));
    Registry fresh_reg;
    DarujhistanMap fresh_map(16, 12);
    WorldState fresh_state;
    Entity rebuilt = NULL_ENTITY;
    REQUIRE(SaveLoadSystem::load_game("assets/saves/test_fire_scorch_rt.json", fresh_reg, fresh_map, fresh_state, rebuilt, llogs, nullptr));
    CHECK(fresh_map.get_cell({5, 5}, ElevationLevel::Street).is_scorched);
}

TEST_CASE("Review fixes: manual actor spawns have morale/reactions, load clears scorch marks, boss never panics") {
    Registry reg;
    WorldState state;
    std::vector<std::string> logs;

    Entity kalam = reg.create_entity();
    reg.emplace<ActorComponent>(kalam, ActorComponent{.name = "卡拉姆", .faction = Faction::Bridgeburners, .hp = 180, .max_hp = 180, .is_alive = true});
    reg.emplace<PositionComponent>(kalam, PositionComponent{.coord = {4, 4}, .elevation = ElevationLevel::Street});
    reg.emplace<TurnEnergyComponent>(kalam, TurnEnergyComponent{.energy = 1000, .speed = 1350});
    reg.emplace<ReactionComponent>(kalam, ReactionComponent{.reactions = 70});
    reg.emplace<MoraleComponent>(kalam, MoraleComponent{.morale = 100, .bravery = 85});

    // 1. 遭遇战与支线手写生成的角色自带 ReactionComponent 与 MoraleComponent，受伤立即扣士气
    REQUIRE(SkirmishSystem::trigger_skirmish(SkirmishId::RooftopGuildAmbush, reg, state, logs));
    Entity sk_unit = NULL_ENTITY;
    int32_t sk_count = 0;
    for (auto [ent, act] : reg.view<ActorComponent>()) {
        if (ent == kalam) continue;
        CHECK(reg.has<ReactionComponent>(ent));
        CHECK(reg.has<MoraleComponent>(ent));
        sk_unit = ent;
        sk_count++;
    }
    REQUIRE(sk_count > 0);
    REQUIRE(sk_unit != NULL_ENTITY);
    CombatSystem::apply_damage(NULL_ENTITY, sk_unit, 30, DamageType::PhysicalSlash, reg, &state, &logs, false, false);
    CHECK(reg.get<MoraleComponent>(sk_unit).morale < 100);

    SideQuestSystem::on_sector_entered(SectorId::GadrobiHillsBarrow, reg, state, kalam, logs);
    SideQuestSystem::on_sector_entered(SectorId::MajestyHallEstate, reg, state, kalam, logs);
    SideQuestSystem::on_sector_entered(SectorId::LakeAzurShore, reg, state, kalam, logs);
    int32_t named_checked = 0;
    for (auto [ent, act] : reg.view<ActorComponent>()) {
        if (act.actor_id == "hill_shadow_scout" || act.actor_id == "baruk" ||
            act.actor_id == "adjunct_lorn" || act.actor_id == "ganos_paran" ||
            act.actor_id == "rallick_nom" || act.actor_id == "apsalar" ||
            act.actor_id == "shadow_hound") {
            CHECK(reg.has<ReactionComponent>(ent));
            CHECK(reg.has<MoraleComponent>(ent));
            named_checked++;
        }
    }
    CHECK(named_checked == 7);

    // 2. 回退读取起火前的旧存档时，当前地图残留的焦痕必须被彻底清除
    DarujhistanMap map(20, 16);
    CHECK_FALSE(map.get_cell({5, 5}, ElevationLevel::Street).is_scorched);
    std::vector<std::string> slogs, llogs;
    REQUIRE(SaveLoadSystem::save_game("assets/saves/test_pre_scorch.json", reg, map, state, kalam, slogs, nullptr));

    // 在当前时间线烧焦 (5,5)，然后回退读取起火前存档
    map.get_cell({5, 5}, ElevationLevel::Street).is_scorched = true;
    REQUIRE(map.get_cell({5, 5}, ElevationLevel::Street).is_scorched);
    Entity rebuilt_k = NULL_ENTITY;
    REQUIRE(SaveLoadSystem::load_game("assets/saves/test_pre_scorch.json", reg, map, state, rebuilt_k, llogs, nullptr));
    CHECK_FALSE(map.get_cell({5, 5}, ElevationLevel::Street).is_scorched);

    // 3. 贾格特暴君 Boss 免疫恐慌检定，不写入无人消费的 panicked_turns
    Entity boss = reg.create_entity();
    reg.emplace<ActorComponent>(boss, ActorComponent{.name = "暴君雷斯特", .faction = Faction::JaghutTyrantRaest, .hp = 350, .max_hp = 350, .is_alive = true});
    reg.emplace<JaghutTyrantComponent>(boss, JaghutTyrantComponent{});
    reg.emplace<MoraleComponent>(boss, MoraleComponent{.morale = 5, .bravery = 20, .bravery_exp = 0, .panicked_turns = 0});
    CHECK_FALSE(MoraleSystem::roll_panic_check(boss, true, reg, &state, &logs));
    CHECK(reg.get<MoraleComponent>(boss).panicked_turns == 0);
}
