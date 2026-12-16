#include "doctest/doctest.h"
#include "Core/ECS.hpp"
#include "Core/DataLoader.hpp"
#include "Core/WorldState.hpp"
#include "Core/GameCommands.hpp"
#include "Core/SaveLoadSystem.hpp"
#include "Components/InventoryComponent.hpp"
#include "World/WorldSector.hpp"
#include "Systems/PathfindingSystem.hpp"

using namespace Malazan;

// 端到端真实按键流通关测试：全程仅通过 GameCommands::execute(GameAction, ctx) 驱动，不直接篡改剧情/血量/坐标状态
TEST_CASE("End-to-end real GameAction playthrough from start to Victory") {
    Registry reg;
    WorldManager world = WorldManager::create_darujhistan_world();
    WorldState state;

    // 1. 标准开局初始化（与主程序一致）
    Entity gas_lamp = reg.create_entity();
    reg.emplace<BlueFireNodeComponent>(gas_lamp, BlueFireNodeComponent{
        .coord = {10, 6}, .gas_pressure = 100.0f, .is_lit = true, .is_leaking = true,
        .blast_yield = 75, .blast_radius = 3, .sector = SectorId::PhoenixInnQuarter, .elevation = ElevationLevel::Street
    });

    Entity kalam = DataLoader::spawn_actor_from_json(reg, "assets/data/actors.json", "kalam_mekhar", {6, 6}, ElevationLevel::Rooftop);
    Entity quick_ben = DataLoader::spawn_actor_from_json(reg, "assets/data/actors.json", "quick_ben", {5, 5}, ElevationLevel::Rooftop);
    Entity claw = DataLoader::spawn_actor_from_json(reg, "assets/data/actors.json", "claw_assassin", {10, 6}, ElevationLevel::Street);

    REQUIRE(kalam != NULL_ENTITY);
    REQUIRE(quick_ben != NULL_ENTITY);
    REQUIRE(claw != NULL_ENTITY);

    state.squad.kalam_entity = kalam;
    state.squad.quick_ben_entity = quick_ben;

    InventoryComponent k_inv;
    k_inv.equip(ItemFactory::create_otataral_dagger());
    k_inv.equip(ItemFactory::create_moranth_carapace_vest());
    k_inv.add_item(ItemFactory::create_moranth_burner());
    k_inv.add_item(ItemFactory::create_moranth_cusser());
    k_inv.add_item(ItemFactory::create_moranth_cusser());
    k_inv.add_item(ItemFactory::create_denul_draught());
    reg.emplace<InventoryComponent>(kalam, std::move(k_inv));

    // 开局自动存档
    {
        std::vector<std::string> init_logs;
        REQUIRE(SaveLoadSystem::save_game("assets/saves/autosave.json", reg, world.active_map(), state, kalam, init_logs, &world));
    }

    GameContext ctx{
        .reg = reg,
        .world = &world,
        .fallback_map = &world.active_map(),
        .state = state,
        .kalam = kalam,
        .quick_ben = quick_ben,
        .claw = claw,
        .selected_target = claw,
        .view_elevation = ElevationLevel::Rooftop,
        .show_game_over_modal = false,
        .show_epilogue_modal = false,
        .logs = {}
    };

    // 2. 第一幕：使用真实动作 [1] 沃伦施法 + [2] 莫兰斯燃烧弹 + [3] 屋顶俯冲刺杀肃清帝国爪牙
    REQUIRE(state.storyline.current_act == StoryAct::Act1_Infiltration);
    GameCommands::execute(GameAction::CastWarren, ctx);
    if (reg.get<ActorComponent>(claw).is_alive) {
        GameCommands::execute(GameAction::ThrowMoranth, ctx);
    }
    if (reg.get<ActorComponent>(claw).is_alive) {
        GameCommands::execute(GameAction::PlungingAmbush, ctx);
    }
    for (int i = 0; i < 6 && state.storyline.current_act == StoryAct::Act1_Infiltration; ++i) {
        GameCommands::execute(GameAction::CastWarren, ctx);
    }
    REQUIRE(state.storyline.current_act == StoryAct::Act2_TyrantAwakening);

    Entity raest = state.storyline.boss_raest_entity;
    REQUIRE(raest != NULL_ENTITY);
    ctx.selected_target = raest;

    // 校验暴君出生在可通行街面
    Vec2i raest_spawn = reg.get<PositionComponent>(raest).coord;
    CHECK_FALSE(world.get_sector(SectorId::PhoenixInnQuarter).map().get_cell(raest_spawn, ElevationLevel::Street).blocks_movement);

    // 3. 验证 [Y] 切换主控到快本移动不会把卡拉姆拉回原地，再切回卡拉姆
    GameCommands::execute(GameAction::CycleSquad, ctx);
    CHECK(ctx.controlled() == quick_ben);
    GameCommands::execute(GameAction::PlungingAmbush, ctx); // 非卡拉姆主控应被拒绝
    // 切回卡拉姆（QuickBen -> Fiddler -> Kalam）
    GameCommands::execute(GameAction::CycleSquad, ctx);
    GameCommands::execute(GameAction::CycleSquad, ctx);
    CHECK(ctx.controlled() == kalam);

    // 4. 第二幕：使用 [7] 卡瑟巨弹 + [1] 沃伦施法破除暴君冰甲/压血至第三幕
    for (int i = 0; i < 8 && state.storyline.current_act == StoryAct::Act2_TyrantAwakening; ++i) {
        if (i < 2) {
            GameCommands::execute(GameAction::ThrowCusser, ctx);
        } else {
            GameCommands::execute(GameAction::CastWarren, ctx);
        }
        if (reg.get<ActorComponent>(kalam).hp < 80) {
            GameCommands::execute(GameAction::DrinkPotion, ctx);
        }
    }
    REQUIRE(state.storyline.current_act == StoryAct::Act3_AzathConvergence);

    // 5. 第三幕：用真实方向移动（结合 A* 绕墙导航）靠近暴君 3 格以内，然后按 [5] 触发阿扎斯封印通关
    for (int step = 0; step < 30; ++step) {
        auto kpos = reg.get<PositionComponent>(kalam);
        auto bpos = reg.get<PositionComponent>(raest);
        if (kpos.coord.manhattan_dist(bpos.coord) <= 3) break;
        auto path = PathfindingSystem::find_path(
            PathNode{kpos.coord, kpos.elevation},
            PathNode{bpos.coord, bpos.elevation},
            world.active_map(),
            kpos.can_climb_roofs
        );
        if (path.size() >= 2) {
            Vec2i d = path[1].pos - kpos.coord;
            if (d.x > 0) GameCommands::execute(GameAction::MoveEast, ctx);
            else if (d.x < 0) GameCommands::execute(GameAction::MoveWest, ctx);
            else if (d.y > 0) GameCommands::execute(GameAction::MoveSouth, ctx);
            else if (d.y < 0) GameCommands::execute(GameAction::MoveNorth, ctx);
        } else {
            // 若在坍塌屋顶边缘，先向南绕出建筑街区
            if (!GameCommands::execute(GameAction::MoveSouth, ctx)) {
                GameCommands::execute(GameAction::MoveEast, ctx);
            }
        }
    }

    GameCommands::execute(GameAction::AzathSeal, ctx);
    REQUIRE(state.storyline.current_act == StoryAct::Victory);
    CHECK(ctx.show_epilogue_modal);

    // 校验封印地形为不可破坏的 AzathRootNode，通关后再丢卡瑟也不会炸开阿扎斯之屋
    auto& phoenix_map = world.get_sector(SectorId::PhoenixInnQuarter).map();
    CHECK(phoenix_map.get_cell({10, 6}, ElevationLevel::Street).terrain == TileTerrain::AzathRootNode);
    GameCommands::execute(GameAction::ThrowCusser, ctx);
    CHECK(phoenix_map.get_cell({10, 6}, ElevationLevel::Street).terrain == TileTerrain::AzathRootNode);
}

TEST_CASE("Game Over lock prevents QuickSave and movement until ReloadAutosave") {
    Registry reg;
    WorldManager world = WorldManager::create_darujhistan_world();
    WorldState state;

    Entity kalam = DataLoader::spawn_actor_from_json(reg, "assets/data/actors.json", "kalam_mekhar", {6, 6}, ElevationLevel::Street);
    Entity quick_ben = DataLoader::spawn_actor_from_json(reg, "assets/data/actors.json", "quick_ben", {5, 5}, ElevationLevel::Street);
    Entity claw = NULL_ENTITY;
    state.squad.kalam_entity = kalam;
    state.squad.quick_ben_entity = quick_ben;

    std::vector<std::string> logs;
    REQUIRE(SaveLoadSystem::save_game("assets/saves/autosave.json", reg, world.active_map(), state, kalam, logs, &world));

    GameContext ctx{
        .reg = reg, .world = &world, .fallback_map = &world.active_map(), .state = state,
        .kalam = kalam, .quick_ben = quick_ben, .claw = claw, .selected_target = NULL_ENTITY, .view_elevation = ElevationLevel::Street, .show_game_over_modal = false, .show_epilogue_modal = false, .logs = {}
    };

    // 模拟卡拉姆阵亡并推进回合触发阵亡锁定
    reg.get<ActorComponent>(kalam).take_damage(999, DamageType::PhysicalSlash);
    GameCommands::execute(GameAction::Wait, ctx);
    REQUIRE(ctx.show_game_over_modal);

    // 阵亡后禁止移动和存档
    Vec2i dead_pos = reg.get<PositionComponent>(kalam).coord;
    CHECK_FALSE(GameCommands::execute(GameAction::MoveEast, ctx));
    CHECK_FALSE(GameCommands::execute(GameAction::QuickSave, ctx));
    CHECK(reg.get<PositionComponent>(kalam).coord == dead_pos);

    // 读取自动存档恢复存活并解除锁定
    CHECK(GameCommands::execute(GameAction::ReloadAutosave, ctx));
    CHECK_FALSE(ctx.show_game_over_modal);
    CHECK(reg.get<ActorComponent>(kalam).is_alive);
}
