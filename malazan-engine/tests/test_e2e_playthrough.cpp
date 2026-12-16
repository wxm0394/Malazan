#include "doctest/doctest.h"
#include "Core/ECS.hpp"
#include "Core/GameBootstrap.hpp"
#include "Core/GameCommands.hpp"
#include "Core/SaveLoadSystem.hpp"
#include "World/WorldSector.hpp"
#include "Systems/PathfindingSystem.hpp"

using namespace Malazan;

// 端到端真实按键流通关测试：与正式游戏共用 GameBootstrap::new_game()，
// 全程仅通过 GameCommands::execute(GameAction, ctx) 驱动，不塞额外装备或多余卡瑟，不篡改剧情/血量/坐标
TEST_CASE("End-to-end real GameAction playthrough using real GameBootstrap to Victory") {
    Registry reg;
    WorldManager world = WorldManager::create_darujhistan_world();
    WorldState state;

    BootstrapEntities ent = GameBootstrap::new_game(reg, world, state);
    REQUIRE(ent.kalam != NULL_ENTITY);
    REQUIRE(ent.quick_ben != NULL_ENTITY);
    REQUIRE(ent.claw_agent != NULL_ENTITY);
    REQUIRE(ent.kruppe != NULL_ENTITY);
    REQUIRE(ent.rake != NULL_ENTITY);
    REQUIRE(ent.tlan_warrior != NULL_ENTITY);

    // 开局自动存档
    {
        std::vector<std::string> init_logs;
        REQUIRE(SaveLoadSystem::save_game("assets/saves/autosave.json", reg, world.active_map(), state, ent.kalam, init_logs, &world));
    }

    GameContext ctx{
        .reg = reg,
        .world = &world,
        .fallback_map = &world.active_map(),
        .state = state,
        .kalam = ent.kalam,
        .quick_ben = ent.quick_ben,
        .claw = ent.claw_agent,
        .selected_target = ent.claw_agent,
        .view_elevation = ElevationLevel::Rooftop,
        .show_game_over_modal = false,
        .show_epilogue_modal = false,
        .logs = {}
    };

    // 1. 第一幕：使用真实开局资源（[1] 沃伦施法 + [2] 莫兰斯燃烧弹）肃清帝国爪牙 -> 暴君出世
    REQUIRE(state.storyline.current_act == StoryAct::Act1_Infiltration);
    GameCommands::execute(GameAction::CastWarren, ctx);
    for (int i = 0; i < 6 && state.storyline.current_act == StoryAct::Act1_Infiltration; ++i) {
        if (i == 0) GameCommands::execute(GameAction::ThrowMoranth, ctx);
        else GameCommands::execute(GameAction::CastWarren, ctx);
    }
    REQUIRE(state.storyline.current_act == StoryAct::Act2_TyrantAwakening);

    Entity raest = state.storyline.boss_raest_entity;
    REQUIRE(raest != NULL_ENTITY);
    ctx.selected_target = raest;

    Vec2i raest_spawn = reg.get<PositionComponent>(raest).coord;
    CHECK_FALSE(world.get_sector(SectorId::PhoenixInnQuarter).map().get_cell(raest_spawn, ElevationLevel::Street).blocks_movement);

    // 2. 验证 [Y] 切换主控到快本并实际移动：快本坐标应移动，卡拉姆绝不被拉回原地
    GameCommands::execute(GameAction::CycleSquad, ctx);
    REQUIRE(ctx.controlled() == ent.quick_ben);
    Vec2i qb_before = reg.get<PositionComponent>(ent.quick_ben).coord;
    Vec2i kalam_before = reg.get<PositionComponent>(ent.kalam).coord;
    CHECK(GameCommands::execute(GameAction::MoveEast, ctx));
    CHECK(reg.get<PositionComponent>(ent.quick_ben).coord != qb_before);
    CHECK(reg.get<PositionComponent>(ent.kalam).coord == kalam_before);
    // 非卡拉姆主控下 [3] 俯冲刺杀应被拒绝
    CHECK_FALSE(GameCommands::execute(GameAction::PlungingAmbush, ctx));
    // 切回卡拉姆（QuickBen -> Fiddler -> Kalam）
    GameCommands::execute(GameAction::CycleSquad, ctx);
    GameCommands::execute(GameAction::CycleSquad, ctx);
    REQUIRE(ctx.controlled() == ent.kalam);

    // 3. 第二幕中途存读档校验：[F5] 快速存档 -> [F9] 快速读档 -> 继续战斗打到第三幕
    GameCommands::execute(GameAction::QuickSave, ctx);
    GameCommands::execute(GameAction::QuickLoad, ctx);
    raest = state.storyline.boss_raest_entity;
    REQUIRE(raest != NULL_ENTITY);
    ctx.selected_target = raest;

    // 4. 第二幕：真实开局仅 1 枚卡瑟 + 沃伦施法/合击/喝药打穿暴君至第三幕
    for (int i = 0; i < 12 && state.storyline.current_act == StoryAct::Act2_TyrantAwakening; ++i) {
        if (i == 0) {
            GameCommands::execute(GameAction::ThrowCusser, ctx);
        } else {
            GameCommands::execute(GameAction::CastWarren, ctx);
        }
        if (reg.get<ActorComponent>(ent.kalam).hp < 85) {
            GameCommands::execute(GameAction::DrinkPotion, ctx);
        }
    }
    REQUIRE(state.storyline.current_act == StoryAct::Act3_AzathConvergence);

    // 5. 第三幕：用真实方向键绕墙走到暴君 3 格以内 -> [5] 触发阿扎斯封印通关
    for (int step = 0; step < 30; ++step) {
        auto kpos = reg.get<PositionComponent>(ent.kalam);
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
            if (!GameCommands::execute(GameAction::MoveSouth, ctx)) {
                GameCommands::execute(GameAction::MoveEast, ctx);
            }
        }
    }

    GameCommands::execute(GameAction::AzathSeal, ctx);
    REQUIRE(state.storyline.current_act == StoryAct::Victory);
    CHECK(ctx.show_epilogue_modal);

    // 校验封印地形为不可破坏的 AzathRootNode
    auto& phoenix_map = world.get_sector(SectorId::PhoenixInnQuarter).map();
    CHECK(phoenix_map.get_cell({10, 6}, ElevationLevel::Street).terrain == TileTerrain::AzathRootNode);
    GameCommands::execute(GameAction::ThrowCusser, ctx);
    CHECK(phoenix_map.get_cell({10, 6}, ElevationLevel::Street).terrain == TileTerrain::AzathRootNode);
}

TEST_CASE("Game Over lock prevents QuickSave and movement until ReloadAutosave") {
    Registry reg;
    WorldManager world = WorldManager::create_darujhistan_world();
    WorldState state;

    BootstrapEntities ent = GameBootstrap::new_game(reg, world, state);
    std::vector<std::string> logs;
    REQUIRE(SaveLoadSystem::save_game("assets/saves/autosave.json", reg, world.active_map(), state, ent.kalam, logs, &world));

    GameContext ctx{
        .reg = reg, .world = &world, .fallback_map = &world.active_map(), .state = state,
        .kalam = ent.kalam, .quick_ben = ent.quick_ben, .claw = ent.claw_agent,
        .selected_target = NULL_ENTITY, .view_elevation = ElevationLevel::Rooftop,
        .show_game_over_modal = false, .show_epilogue_modal = false, .logs = {}
    };

    reg.get<ActorComponent>(ent.kalam).take_damage(999, DamageType::PhysicalSlash);
    GameCommands::execute(GameAction::Wait, ctx);
    REQUIRE(ctx.show_game_over_modal);

    Vec2i dead_pos = reg.get<PositionComponent>(ent.kalam).coord;
    CHECK_FALSE(GameCommands::execute(GameAction::MoveEast, ctx));
    CHECK_FALSE(GameCommands::execute(GameAction::QuickSave, ctx));
    CHECK(reg.get<PositionComponent>(ent.kalam).coord == dead_pos);

    CHECK(GameCommands::execute(GameAction::ReloadAutosave, ctx));
    CHECK_FALSE(ctx.show_game_over_modal);
    CHECK(reg.get<ActorComponent>(ent.kalam).is_alive);
}
