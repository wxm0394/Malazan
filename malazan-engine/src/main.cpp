#include "Core/ECS.hpp"
#include "Core/Types.hpp"
#include "Core/WorldState.hpp"
#include "Components/Components.hpp"
#include "Components/InventoryComponent.hpp"
#include "Components/OtataralComponent.hpp"
#include "Components/DragnipurComponent.hpp"
#include "Components/FactionReputationComponent.hpp"
#include "World/DarujhistanMap.hpp"
#include "Core/DataLoader.hpp"
#include "Systems/TurnSystem.hpp"
#include "Systems/DeckOfDragonsSystem.hpp"
#include "Systems/WarrenSystem.hpp"
#include "Systems/RooftopTacticsSystem.hpp"
#include "Systems/BlueFireGasSystem.hpp"
#include "Systems/FOVSystem.hpp"
#include "Systems/OtataralSystem.hpp"
#include "Systems/PathfindingSystem.hpp"
#include "Systems/DragnipurSystem.hpp"
#include "Systems/FactionSystem.hpp"
#include "Systems/InteractionSystem.hpp"
#include "Story/DialogueSystem.hpp"
#include "World/WorldSector.hpp"
#include "World/HazardSystem.hpp"
#include "Core/SaveLoadSystem.hpp"
#include "Render/ScreenEffects.hpp"
#include "Systems/WarrenRiftSystem.hpp"
#include "Systems/MoranthCraftingSystem.hpp"
#include "Systems/SquadTacticsSystem.hpp"
#ifndef MALAZAN_HEADLESS_ONLY
#include "Render/GameViewport.hpp"
#endif

#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>

using namespace Malazan;

namespace {

std::string safe_utf8_preview(std::string_view text, size_t max_bytes) {
    if (text.size() <= max_bytes) return std::string(text);
    size_t len = max_bytes;
    while (len > 0 && (static_cast<unsigned char>(text[len]) & 0xC0) == 0x80) {
        --len;
    }
    return std::string(text.substr(0, len));
}

void require(bool cond, const std::string& msg) {
    if (!cond) {
        std::cerr << "[FAIL] 断言失败: " << msg << "\n";
        std::exit(1);
    }
}

} // namespace

int main(int argc, char* argv[]) {
    bool headless = false;
    for (int i = 1; i < argc; ++i) {
        if (std::string(argv[i]) == "--headless") {
            headless = true;
        }
    }

    std::cout << "========================================================================\n";
    std::cout << "  《玛拉赞落魄之书》：达鲁基斯坦 (Darujhistan) - 战术与沙盒引擎\n";
    std::cout << "  Phase 5 完整架构: 三区块无缝切图 | 原生中文 GUI | 全实体无损存档 | 零全局状态\n";
    std::cout << "========================================================================\n\n";

    Registry reg;
    WorldState world_state;
    WorldManager world = WorldManager::create_darujhistan_world();
    DarujhistanMap& city_map = world.active_map();

    // 1. 数据驱动加载：法术库与角色配置
    auto spells = DataLoader::load_spells("assets/data/spells.json");
    require(!spells.empty() && spells.contains("shadowfire_tempest"), "spells.json 加载失败或缺少 shadowfire_tempest");
    std::cout << "  * 已注册复合术式: 【" << spells["shadowfire_tempest"].name << "】\n";
    std::cout << "  * 已构建大世界三区块拓扑: " << world.active_sector().name() << " / 古墓 / 加德罗比丘陵\n";

    // 部署达鲁基斯坦蓝火路灯
    Entity gas_lamp = reg.create_entity();
    reg.emplace<BlueFireNodeComponent>(gas_lamp, BlueFireNodeComponent{
        .coord = {10, 6},
        .gas_pressure = 100.0f,
        .is_lit = true,
        .is_leaking = true,
        .blast_yield = 75,
        .blast_radius = 3
    });

    // 部署地下墓穴高压易爆瓦斯气云 (HazardSystem)
    HazardSystem::spawn_gas_leak(world_state, {10, 10}, ElevationLevel::Underground, 85.0f);

    // 3. 数据驱动实体生成
    Entity kalam = DataLoader::spawn_actor_from_json(
        reg, "assets/data/actors.json", "kalam_mekhar", {6, 6}, ElevationLevel::Rooftop
    );
    Entity quick_ben = DataLoader::spawn_actor_from_json(
        reg, "assets/data/actors.json", "quick_ben", {5, 5}, ElevationLevel::Rooftop
    );
    Entity claw_agent = DataLoader::spawn_actor_from_json(
        reg, "assets/data/actors.json", "claw_assassin", {10, 6}, ElevationLevel::Street
    );

    // Phase 2 活化沙盒 NPC 生态入场
    Entity kruppe = DataLoader::spawn_actor_from_json(
        reg, "assets/data/actors.json", "kruppe", {5, 5}, ElevationLevel::Street
    );
    Entity crokus = DataLoader::spawn_actor_from_json(
        reg, "assets/data/actors.json", "crokus", {7, 6}, ElevationLevel::Rooftop
    );
    Entity rake = DataLoader::spawn_actor_from_json(
        reg, "assets/data/actors.json", "anomander_rake", {14, 4}, ElevationLevel::Rooftop
    );
    Entity guard = DataLoader::spawn_actor_from_json(
        reg, "assets/data/actors.json", "city_watch_guard", {2, 4}, ElevationLevel::Street
    );

    // Phase 3 新增：地下墓穴远古守望者 泰兰·伊玛斯 白骨战将
    Entity tlan_warrior = DataLoader::spawn_actor_from_json(
        reg, "assets/data/actors.json", "tlan_imass_warrior", {10, 8}, ElevationLevel::Underground
    );
    if (reg.has<PositionComponent>(tlan_warrior)) {
        reg.get<PositionComponent>(tlan_warrior).sector = SectorId::DarujhistanCatacombs;
    }
    if (!reg.has<InventoryComponent>(tlan_warrior)) {
        reg.emplace<InventoryComponent>(tlan_warrior);
    }
    reg.get<InventoryComponent>(tlan_warrior).equip(ItemFactory::create_tlan_flint_sword());

    require(kalam != NULL_ENTITY && quick_ben != NULL_ENTITY && claw_agent != NULL_ENTITY, "核心角色实体生成失败");
    std::cout << "  * 破桥军小队、克鲁普、克罗库斯、城防守卫、雷克与地下墓穴【泰兰·伊玛斯】已全部就位。\n";

    if (reg.has<InventoryComponent>(kalam)) {
        auto& inv = reg.get<InventoryComponent>(kalam);
        inv.backpack.push_back(ItemFactory::create_moranth_chitin_casing(6));
        inv.backpack.push_back(ItemFactory::create_sulfur_crystal(6));
        inv.backpack.push_back(ItemFactory::create_blue_fire_residue(6));
        inv.backpack.push_back(ItemFactory::create_quick_alchemical_fuse(4));

        std::cout << "  * [装备验证] 卡拉姆主手已装备: 【"
                  << (inv.equipped_main_hand.has_value() ? inv.equipped_main_hand->name : "空") << "】\n";
        std::cout << "  * [军火配给] 卡拉姆已配发莫兰斯甲壳、高纯度硫磺晶体、蓝火残渣与速燃炼金引信。\n";
    }

    if (reg.has<DragnipurComponent>(rake)) {
        auto& drag = reg.get<DragnipurComponent>(rake);
        std::cout << "  * [神器验证] 雷克黑剑【德拉格尼普尔】已觉醒，当前拉车亡魂数: "
                  << drag.trapped_souls.size() << " | 纯暗大车自重: " << drag.wagon_weight << "\n";
    }

#ifndef MALAZAN_HEADLESS_ONLY
    if (!headless) {
        std::cout << "\n[视口启动] 正在唤醒 SDL3 战术图形视口窗口 (2.5D 等距立体高清 - Phase 5)...\n";
        GameViewport viewport(1440, 860);
        if (viewport.init()) {
            viewport.run(reg, world, world_state, kalam, quick_ben, claw_agent);
            return 0;
        } else {
            std::cout << "[降级处理] SDL3 初始化视口失败，切换至终端纯逻辑演算模式。\n";
        }
    }
#else
    (void)headless;
#endif

    // 无头自动化回归测试（带严格断言）
    std::cout << "\n[无头测试模式] 开始回归测试 Phase 1-5 核心模块...\n";

    // 1. NPC 交互与对话分支测试
    std::cout << "\n--- [测试 1: NPC 交互与深度剧情对话系统] --- \n";
    auto dlg_kruppe = DialogueSystem::get_dialogue_for(kruppe, kalam, reg);
    require(!dlg_kruppe.speaker_name.empty() && !dlg_kruppe.dialogue_text.empty(), "克鲁普对话为空");
    std::cout << "  说话者: " << dlg_kruppe.speaker_name << " (" << dlg_kruppe.speaker_title << ")\n";
    std::cout << "  开场白: " << safe_utf8_preview(dlg_kruppe.dialogue_text, 70) << "...\n";
    std::vector<std::string> choice_logs;
    DialogueSystem::apply_dialogue_choice(kruppe, kalam, 0, reg, world_state, choice_logs);
    require(!choice_logs.empty(), "克鲁普对话分支未产出效果日志");
    for (const auto& cl : choice_logs) std::cout << "    " << cl << "\n";

    int32_t jump_before = reg.get<PositionComponent>(kalam).rooftop_jump_range;
    choice_logs.clear();
    DialogueSystem::apply_dialogue_choice(crokus, kalam, 0, reg, world_state, choice_logs);
    require(reg.get<PositionComponent>(kalam).rooftop_jump_range == jump_before + 1, "克罗库斯对话未提升屋顶飞跃距离");
    for (const auto& cl : choice_logs) std::cout << "    " << cl << "\n";

    // 2. 德拉格尼普尔摄魂与纯暗大车推进测试
    std::cout << "\n--- [测试 2: 德拉格尼普尔 (Dragnipur) 锁链摄魂机制] --- \n";
    size_t souls_before = reg.get<DragnipurComponent>(rake).trapped_souls.size();
    Entity test_target = DataLoader::spawn_actor_from_json(
        reg, "assets/data/actors.json", "claw_assassin", {14, 5}, ElevationLevel::Rooftop
    );
    std::vector<std::string> drag_logs;
    DragnipurSystem::slay_and_trap(rake, test_target, reg, drag_logs);
    require(reg.get<DragnipurComponent>(rake).trapped_souls.size() == souls_before + 1, "德拉格尼普尔摄魂数量未增加");
    require(!reg.get<ActorComponent>(test_target).is_alive, "被摄魂目标应处于阵亡状态");
    for (const auto& dl : drag_logs) std::cout << "  " << dl << "\n";

    // 3. 阵营声望矩阵与仇恨演化测试
    std::cout << "\n--- [测试 3: 阵营外交声望动态反馈] --- \n";
    int32_t guild_before = reg.get<FactionReputationComponent>(kalam).get(Faction::CityAssassinsGuild);
    std::vector<std::string> rep_logs;
    FactionSystem::on_kill(kalam, claw_agent, reg, rep_logs);
    require(reg.get<FactionReputationComponent>(kalam).get(Faction::CityAssassinsGuild) > guild_before, "击杀爪牙后刺客公会声望未上升");
    for (const auto& rl : rep_logs) std::cout << "  " << rl << "\n";

    // 4. 主线三幕流程贯通回归测试
    std::cout << "\n--- [测试 4: 主线全剧幕贯通回归] --- \n";
    std::cout << ">>> 当前主线: 【" << StorylineSystem::get_act_title(world_state) << "】\n";
    reg.get<PositionComponent>(kalam).coord = {9, 6};
    reg.get<PositionComponent>(kalam).elevation = ElevationLevel::Rooftop;
    int32_t claw_hp_before = reg.get<ActorComponent>(claw_agent).hp;
    bool ambush_ok = RooftopTacticsSystem::execute_plunging_ambush(kalam, claw_agent, reg, city_map);
    require(ambush_ok, "高空俯冲暗杀应当在屋顶邻格成功触发");
    require(reg.get<ActorComponent>(claw_agent).hp < claw_hp_before, "俯冲暗杀未对目标造成伤害");
    reg.get<ActorComponent>(claw_agent).take_damage(500, DamageType::PhysicalSlash);
    require(!reg.get<ActorComponent>(claw_agent).is_alive, "爪牙目标应已阵亡");

    std::vector<std::string> story_logs;
    StorylineSystem::check_progression(reg, city_map, world_state, story_logs);
    require(world_state.storyline.current_act == StoryAct::Act2_TyrantAwakening, "未正确推进至第二幕");
    for (const auto& log : story_logs) std::cout << "  " << log << "\n";

    std::cout << "\n>>> 推进至: 【" << StorylineSystem::get_act_title(world_state) << "】\n";
    require(world_state.storyline.boss_raest_entity != NULL_ENTITY, "第二幕未生成暴君雷斯特");
    reg.get<PositionComponent>(world_state.storyline.boss_raest_entity).coord = {10, 6};
    reg.get<JaghutTyrantComponent>(world_state.storyline.boss_raest_entity).frost_armor = 0;
    story_logs.clear();
    StorylineSystem::check_progression(reg, city_map, world_state, story_logs);
    require(world_state.storyline.current_act == StoryAct::Act3_AzathConvergence, "破甲后未推进至第三幕");
    for (const auto& log : story_logs) std::cout << "  " << log << "\n";

    std::cout << "\n>>> 推进至: 【" << StorylineSystem::get_act_title(world_state) << "】\n";
    story_logs.clear();
    StorylineSystem::trigger_azath_sealing(reg, city_map, world_state, story_logs);
    require(world_state.storyline.current_act == StoryAct::Victory, "阿扎斯封印后未达成胜利状态");
    for (const auto& log : story_logs) std::cout << "  " << log << "\n";

    // 5. Phase 3：3D A* 地下墓穴与垂直下水道阶梯导航测试
    std::cout << "\n--- [测试 5: 3D A* 穿行地下墓穴与垂直下水道铁梯] --- \n";
    auto path_to_underground = PathfindingSystem::find_path_3d(
        city_map, {2, 3}, ElevationLevel::Street, {10, 8}, ElevationLevel::Underground
    );
    require(!path_to_underground.empty() && path_to_underground.back().elevation == ElevationLevel::Underground, "3D A* 未找到通往地下墓穴的路径");
    std::cout << "  3D 导航寻路结果: 成功生成 " << path_to_underground.size() << " 步立体移动路径\n";

    // 6. Phase 3：地下高压易燃瓦斯云爆与震荡连环引爆测试
    std::cout << "\n--- [测试 6: 地下高压易爆瓦斯云爆与连环毁伤 (HazardSystem)] --- \n";
    HazardSystem::spawn_gas_leak(world_state, {10, 6}, ElevationLevel::Street, 95.0f);
    std::vector<std::string> haz_logs;
    bool haz_detonated = HazardSystem::check_and_detonate_gas({10, 6}, ElevationLevel::Street, reg, city_map, world_state, haz_logs);
    require(haz_detonated, "高压瓦斯云爆未引爆");
    for (const auto& hl : haz_logs) std::cout << "    " << hl << "\n";

    // 7. Phase 3：JSON 状态持久化与无损读档校验（含背包/装备/屋顶/瓦斯）
    std::cout << "\n--- [测试 7: JSON 全局状态保存与无损加载 (SaveLoadSystem)] --- \n";
    int32_t saved_hp = reg.get<ActorComponent>(kalam).hp;
    size_t saved_backpack_count = reg.get<InventoryComponent>(kalam).backpack.size();
    uint64_t saved_tick = world_state.turn.global_tick_count;
    size_t saved_gas_count = world_state.hazards.active_gas_clouds.size();

    std::vector<std::string> save_logs;
    bool save_ok = SaveLoadSystem::save_game("assets/saves/quick_save.json", reg, city_map, world_state, kalam, save_logs);
    require(save_ok, "存档写入失败");

    reg.get<ActorComponent>(kalam).hp = 42;
    reg.get<InventoryComponent>(kalam).backpack.clear();
    city_map.collapse_rooftop({5, 5});
    world_state.hazards.active_gas_clouds.clear();
    world_state.turn.global_tick_count += 88;

    std::vector<std::string> load_logs;
    bool load_ok = SaveLoadSystem::load_game("assets/saves/quick_save.json", reg, city_map, world_state, kalam, load_logs);
    require(load_ok, "读档加载失败");
    require(reg.get<ActorComponent>(kalam).hp == saved_hp, "读档未恢复玩家 HP");
    require(world_state.turn.global_tick_count == saved_tick, "读档未恢复全局 Tick");
    require(reg.get<InventoryComponent>(kalam).backpack.size() == saved_backpack_count, "读档未无损恢复玩家背包");
    require(!city_map.get_cell({5, 5}, ElevationLevel::Rooftop).roof_collapsed, "读档未还原存档后新坍塌的屋顶");
    require(world_state.hazards.active_gas_clouds.size() == saved_gas_count, "读档未恢复瓦斯气云状态");
    std::cout << "  [无损还原校验通过] HP=" << reg.get<ActorComponent>(kalam).hp
              << " | Tick=" << world_state.turn.global_tick_count
              << " | Backpack=" << reg.get<InventoryComponent>(kalam).backpack.size() << "\n";

    // 8. Phase 5：三区块无缝切图、小队随行迁移与跨区块存档还原校验
    std::cout << "\n--- [测试 8: 多区块无缝切图与小队迁移 (WorldManager)] --- \n";
    {
        auto saved_kalam_pos = reg.get<PositionComponent>(kalam);
        auto saved_qb_pos = reg.get<PositionComponent>(quick_ben);
        std::vector<std::string> portal_logs;

        reg.get<PositionComponent>(kalam).coord = {2, 4};
        reg.get<PositionComponent>(kalam).elevation = ElevationLevel::Street;
        bool to_catacombs = world.try_transition(kalam, reg, portal_logs, {quick_ben}, &world_state.screen_fx);
        require(to_catacombs && world.active_sector_id() == SectorId::DarujhistanCatacombs, "切换至古墓区块失败");
        require(reg.get<PositionComponent>(kalam).sector == SectorId::DarujhistanCatacombs, "卡拉姆区块标识未更新");
        require(reg.get<PositionComponent>(kalam).elevation == ElevationLevel::Underground, "进入古墓后高程应为地下");
        require(reg.get<PositionComponent>(quick_ben).sector == SectorId::DarujhistanCatacombs, "随行快班未同步迁移至古墓");

        reg.get<PositionComponent>(kalam).coord = {16, 10};
        bool to_barrow = world.try_transition(kalam, reg, portal_logs, {quick_ben}, &world_state.screen_fx);
        require(to_barrow && world.active_sector_id() == SectorId::GadrobiHillsBarrow, "古墓切换至加德罗比丘陵失败");
        require(reg.get<PositionComponent>(kalam).coord == Vec2i{10, 14}, "丘陵墓冢落点坐标不符");

        std::vector<std::string> sec_save_logs, sec_load_logs;
        require(SaveLoadSystem::save_game("assets/saves/sector_save.json", reg, world.active_map(), world_state, kalam, sec_save_logs, &world), "跨区块存档失败");
        world.set_active_sector(SectorId::PhoenixInnQuarter);
        reg.get<PositionComponent>(kalam).sector = SectorId::PhoenixInnQuarter;
        require(SaveLoadSystem::load_game("assets/saves/sector_save.json", reg, world.active_map(), world_state, kalam, sec_load_logs, &world), "跨区块读档失败");
        require(world.active_sector_id() == SectorId::GadrobiHillsBarrow &&
                reg.get<PositionComponent>(kalam).sector == SectorId::GadrobiHillsBarrow, "读档未恢复所在大世界区块");

        reg.get<PositionComponent>(kalam).coord = {2, 10};
        reg.get<PositionComponent>(kalam).elevation = ElevationLevel::Street;
        bool back_phoenix = world.try_transition(kalam, reg, portal_logs, {quick_ben}, &world_state.screen_fx);
        require(back_phoenix && world.active_sector_id() == SectorId::PhoenixInnQuarter, "从丘陵返回凤凰客栈失败");
        for (const auto& pl : portal_logs) std::cout << "  " << pl << "\n";

        reg.get<PositionComponent>(kalam) = saved_kalam_pos;
        reg.get<PositionComponent>(quick_ben) = saved_qb_pos;
    }

    // 9. Phase 4：莫兰斯军火炼金配方制造测试
    std::cout << "\n--- [测试 9: 莫兰斯军火炼金锻造与配方合成机制 (MoranthCraftingSystem)] --- \n";
    bool can_mine = MoranthCraftingSystem::can_craft(kalam, MoranthRecipeType::DirectionalMine, reg);
    require(can_mine, "定向地雷材料校验应当充足");
    std::vector<std::string> craft_logs;
    bool crafted_mine = MoranthCraftingSystem::craft(kalam, MoranthRecipeType::DirectionalMine, reg, craft_logs);
    bool crafted_cusser = MoranthCraftingSystem::craft(kalam, MoranthRecipeType::Cusser, reg, craft_logs);
    require(crafted_mine && crafted_cusser, "莫兰斯地雷或卡瑟巨弹合成失败");

    // 10. Phase 4：动态次元裂隙、魔法撕裂与虚空恶魔入侵
    std::cout << "\n--- [测试 10: 动态次元裂隙、魔法撕裂与虚空恶魔入侵 (WarrenRiftSystem)] --- \n";
    WarrenRiftSystem::open_rift({12, 8}, ElevationLevel::Street, WarrenRiftType::ChaosDistortion, world_state, 75.0f);
    require(world_state.rifts.active_rifts.size() == 1, "混沌裂隙未能开启");

    std::vector<std::string> rift_logs;
    world_state.rifts.active_rifts[0].instability = 95.0f;
    WarrenRiftSystem::update_rifts(reg, city_map, world_state, rift_logs);
    for (const auto& rl : rift_logs) std::cout << "    " << rl << "\n";
    require(world_state.rifts.active_rifts.size() == 1 && world_state.rifts.active_rifts[0].demon_spawned,
            "高不稳定度混沌裂隙应当触发深渊恶魔入侵且尚未闭合");

    // 11. Phase 4：焚桥者工兵定向地雷布设与触发引爆
    std::cout << "\n--- [测试 11: 焚桥者工兵定向地雷布设与触发引爆 (SquadTacticsSystem)] --- \n";
    std::vector<std::string> mine_logs;
    bool deployed = SquadTacticsSystem::deploy_mine(kalam, {10, 7}, ElevationLevel::Street, reg, world_state, mine_logs);
    require(deployed && world_state.squad.deployed_mines.size() == 1, "定向地雷布设失败");

    Entity bait_claw = DataLoader::spawn_actor_from_json(
        reg, "assets/data/actors.json", "claw_assassin", {10, 7}, ElevationLevel::Street
    );
    std::vector<std::string> trigger_logs;
    SquadTacticsSystem::check_mine_triggers(reg, city_map, world_state, trigger_logs);
    require(!reg.get<ActorComponent>(bait_claw).is_alive && world_state.squad.deployed_mines.empty(),
            "敌对爪牙踩雷后应被炸死且地雷被消耗");

    // 12. Phase 4：焚桥者小队战术协同与全城多阵营混战
    std::cout << "\n--- [测试 12: 焚桥者小队协同火力与多阵营混战对抗 (SquadTacticsSystem)] --- \n";
    reg.get<PositionComponent>(kalam).coord = {14, 14};
    std::vector<std::string> squad_logs;
    bool cover_ok = SquadTacticsSystem::trigger_covering_fire(quick_ben, kalam, {10, 7}, reg, world_state, squad_logs);
    require(cover_ok, "快班火力掩护失败");

    if (reg.has<StealthComponent>(kalam)) {
        reg.get<StealthComponent>(kalam).in_stealth = false;
    }
    squad_logs.clear();
    bool veil_ok = SquadTacticsSystem::trigger_meanas_veil(quick_ben, kalam, reg, world_state, squad_logs);
    require(veil_ok && reg.has<StealthComponent>(kalam) && reg.get<StealthComponent>(kalam).in_stealth,
            "米纳斯幻象帷幕未使卡拉姆真正进入隐蔽状态");

    Entity demon_a = DataLoader::spawn_actor_from_json(
        reg, "assets/data/actors.json", "chaos_void_demon", {18, 18}, ElevationLevel::Street
    );
    Entity demon_b = DataLoader::spawn_actor_from_json(
        reg, "assets/data/actors.json", "chaos_void_demon", {18, 17}, ElevationLevel::Street
    );
    int32_t demon_a_hp = reg.get<ActorComponent>(demon_a).hp;
    int32_t demon_b_hp = reg.get<ActorComponent>(demon_b).hp;

    Entity skirm_claw = DataLoader::spawn_actor_from_json(
        reg, "assets/data/actors.json", "claw_assassin", {14, 8}, ElevationLevel::Street
    );
    Entity skirm_demon = DataLoader::spawn_actor_from_json(
        reg, "assets/data/actors.json", "chaos_void_demon", {15, 8}, ElevationLevel::Street
    );

    std::vector<std::string> skirm_logs;
    SquadTacticsSystem::update_cross_faction_skirmishes(reg, city_map, skirm_logs);
    require(reg.get<ActorComponent>(demon_a).hp == demon_a_hp && reg.get<ActorComponent>(demon_b).hp == demon_b_hp,
            "同阵营虚空恶魔发生了互相攻击");
    require(!skirm_logs.empty(), "异阵营爪牙与虚空恶魔应当爆发混战");

    // 13. 全实体级存档重建测试：从完全空的 Registry + 初始 WorldState 完整反序列化所有 NPC、敌人与 Boss
    std::cout << "\n--- [测试 13: 空 Registry 全实体级存档反序列化重建校验] --- \n";
    {
        DeckOfDragonsSystem::draw_next_card(world_state);
        world_state.turn.global_tick_count = 321;
        std::vector<std::string> full_save_logs, full_load_logs;
        require(SaveLoadSystem::save_game("assets/saves/full_entity_rebuild.json", reg, world.active_map(), world_state, kalam, full_save_logs, &world),
                "全实体存档写入失败");

        Registry fresh_reg;
        WorldState fresh_state;
        WorldManager fresh_world = WorldManager::create_darujhistan_world();
        Entity rebuilt_player = NULL_ENTITY;

        require(fresh_reg.entity_count() == 0, "初始空 Registry 实体数应为 0");
        require(SaveLoadSystem::load_game("assets/saves/full_entity_rebuild.json", fresh_reg, fresh_world.active_map(), fresh_state, rebuilt_player, full_load_logs, &fresh_world),
                "从空 Registry 反序列化全实体存档失败");

        require(fresh_reg.entity_count() == reg.entity_count(), "重建后实体总数与存档前不一致");
        require(rebuilt_player == kalam && fresh_reg.has<ActorComponent>(rebuilt_player), "玩家实体 ID 或组件未重建");
        require(fresh_reg.get<InventoryComponent>(rebuilt_player).backpack.size() == reg.get<InventoryComponent>(kalam).backpack.size(),
                "玩家背包重建数量不符");
        require(fresh_state.turn.global_tick_count == 321, "全局 Tick 未恢复");
        require(fresh_state.storyline.current_act == StoryAct::Victory, "主线剧幕未恢复");
        require(fresh_state.storyline.boss_raest_entity != NULL_ENTITY &&
                fresh_reg.has<JaghutTyrantComponent>(fresh_state.storyline.boss_raest_entity),
                "动态生成的 Boss 雷斯特未从空 Registry 重建");
        require(fresh_state.deck.active_card.title == world_state.deck.active_card.title, "龙之塔罗牌状态未恢复");
        require(fresh_state.rifts.active_rifts.size() == world_state.rifts.active_rifts.size(), "活跃沃伦裂隙未恢复");

        size_t rebuilt_demons = 0;
        size_t rebuilt_dragnipur = 0;
        size_t rebuilt_tlan = 0;
        size_t rebuilt_lamps = 0;
        for (auto [ent, actor] : fresh_reg.view<ActorComponent>()) {
            if (actor.faction == Faction::ChaosVoidDemons) rebuilt_demons++;
            if (fresh_reg.has<DragnipurComponent>(ent)) {
                rebuilt_dragnipur++;
                require(fresh_reg.get<DragnipurComponent>(ent).trapped_souls.size() ==
                        reg.get<DragnipurComponent>(rake).trapped_souls.size(), "德拉格尼普尔亡魂列表重建不符");
            }
            if (actor.faction == Faction::TlanImass) {
                rebuilt_tlan++;
                require(fresh_reg.get<PositionComponent>(ent).sector == SectorId::DarujhistanCatacombs, "泰兰·伊玛斯区块重建不符");
                require(fresh_reg.has<InventoryComponent>(ent) && fresh_reg.get<InventoryComponent>(ent).equipped_main_hand.has_value(), "泰兰·伊玛斯装备未重建");
            }
        }
        for (auto [ent, lamp] : fresh_reg.view<BlueFireNodeComponent>()) {
            (void)ent;
            (void)lamp;
            rebuilt_lamps++;
        }
        require(rebuilt_demons >= 4, "动态生成的虚空恶魔未全部重建");
        require(rebuilt_dragnipur == 1, "雷克德拉格尼普尔组件未重建");
        require(rebuilt_tlan == 1, "地下古墓泰兰·伊玛斯未重建");
        require(rebuilt_lamps == 1, "蓝火路灯环境节点未重建");

        Entity rebuilt_qb = NULL_ENTITY, rebuilt_claw = NULL_ENTITY;
        SaveLoadSystem::resolve_key_entities(fresh_reg, rebuilt_qb, rebuilt_claw);
        require(rebuilt_qb != NULL_ENTITY && rebuilt_claw != NULL_ENTITY, "核心同伴/敌人句柄解析失败");

        std::cout << "  [空 Registry 重建通过] 完整反序列化 " << fresh_reg.entity_count()
                  << " 个实体（含 Boss 雷斯特、" << rebuilt_demons << " 头虚空恶魔、雷克黑剑与跨区块 NPC）\n";
    }

    std::cout << "\n========================================================================\n";
    std::cout << "  全部 13 项无头回归测试与严格断言均已通过! (PASS)\n";
    std::cout << "========================================================================\n";
    (void)guard;
    (void)tlan_warrior;
    (void)skirm_claw;
    (void)skirm_demon;
    return 0;
}
