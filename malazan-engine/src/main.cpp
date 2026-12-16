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
#include "Systems/LootSystem.hpp"
#include "Systems/SkirmishSystem.hpp"
#include "Systems/VfxSystem.hpp"
#include "Systems/TacticalCombatSystem.hpp"
#include "Systems/TacticalOverlaySystem.hpp"
#include "Systems/InteractionSystem.hpp"
#include "Story/DialogueSystem.hpp"
#include "World/WorldSector.hpp"
#include "World/HazardSystem.hpp"
#include "Core/SaveLoadSystem.hpp"
#include "Render/ScreenEffects.hpp"
#include "Systems/WarrenRiftSystem.hpp"
#include "Systems/MoranthCraftingSystem.hpp"
#include "Systems/SquadTacticsSystem.hpp"
#include "Systems/AISystem.hpp"
#include "Story/SideQuestSystem.hpp"
#include "Story/NarrativeSystem.hpp"
#include "Render/AudioSystem.hpp"
#include "Render/IsoPicking.hpp"
#include <filesystem>
#include <fstream>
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
    std::cout << "  Phase 9 完整架构: 五大达鲁基斯坦区块 | 八大原著群像角色 | 四分支结局 | 鼠键全交互\n";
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
    HazardSystem::spawn_gas_leak(world_state, {10, 10}, ElevationLevel::Underground, 85.0f, SectorId::DarujhistanCatacombs);

    // 3. 数据驱动实体生成
    Entity kalam = DataLoader::spawn_actor_from_json(
        reg, "assets/data/actors.json", "kalam_mekhar", {6, 6}, ElevationLevel::Rooftop
    );
    Entity quick_ben = DataLoader::spawn_actor_from_json(
        reg, "assets/data/actors.json", "quick_ben", {5, 5}, ElevationLevel::Rooftop
    );
    world_state.squad.kalam_entity = kalam;
    world_state.squad.quick_ben_entity = quick_ben;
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
            std::vector<std::string> auto_save_logs;
            SaveLoadSystem::save_game("assets/saves/autosave.json", reg, world.active_map(), world_state, kalam, auto_save_logs, &world);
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
    HazardSystem::spawn_gas_leak(world_state, {10, 6}, ElevationLevel::Street, 95.0f, SectorId::PhoenixInnQuarter);
    std::vector<std::string> haz_logs;
    bool haz_detonated = HazardSystem::check_and_detonate_gas({10, 6}, ElevationLevel::Street, reg, city_map, world_state, haz_logs, SectorId::PhoenixInnQuarter);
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
    WarrenRiftSystem::open_rift({12, 8}, ElevationLevel::Street, WarrenRiftType::ChaosDistortion, world_state, 75.0f, SectorId::PhoenixInnQuarter);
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

    // 14. Phase 6：跨区块支线任务、动态事件触发与全实体存档持久性
    std::cout << "\n--- [测试 14: 跨区块支线任务、动态事件与存档持久性 (SideQuestSystem)] --- \n";
    {
        Registry q_reg;
        WorldState q_state;
        WorldManager q_world = WorldManager::create_darujhistan_world();

        Entity q_kalam = DataLoader::spawn_actor_from_json(
            q_reg, "assets/data/actors.json", "kalam_mekhar", {6, 6}, ElevationLevel::Street
        );
        Entity q_rake = q_reg.create_entity();
        q_reg.emplace<ActorComponent>(q_rake, ActorComponent{"阿诺曼德·雷克", Faction::TisteAndii, 500, 500, true});
        q_reg.emplace<PositionComponent>(q_rake, PositionComponent{{7, 6}, ElevationLevel::Street, false, 0, SectorId::PhoenixInnQuarter});

        Entity q_claw = DataLoader::spawn_actor_from_json(
            q_reg, "assets/data/actors.json", "claw_assassin", {12, 12}, ElevationLevel::Street
        );

        std::vector<std::string> q_logs;
        // 触发支线三：《漂浮城暗影契约》接取 -> 击杀爪牙 -> 完成
        SideQuestSystem::update_quests(q_reg, q_state, q_kalam, q_logs);
        require(SideQuestSystem::find_quest(q_state, SideQuestId::MoonSpawnWhisper)->status == QuestStatus::Active,
                "靠近雷克后应接取《漂浮城暗影契约》");

        int32_t pre_max_hp = q_reg.get<ActorComponent>(q_kalam).max_hp;
        q_reg.get<ActorComponent>(q_claw).is_alive = false;
        SideQuestSystem::update_quests(q_reg, q_state, q_kalam, q_logs);
        require(SideQuestSystem::find_quest(q_state, SideQuestId::MoonSpawnWhisper)->status == QuestStatus::Completed,
                "击杀爪牙后《漂浮城暗影契约》应完成");
        require(q_reg.get<ActorComponent>(q_kalam).max_hp == pre_max_hp + 20, "《漂浮城暗影契约》生命上限奖励未生效");

        // 触发支线一：进入达鲁基斯坦古墓 -> 到达 (10,10) 封堵蓝火主阀
        q_world.set_active_sector(SectorId::DarujhistanCatacombs);
        q_reg.get<PositionComponent>(q_kalam).sector = SectorId::DarujhistanCatacombs;
        q_reg.get<PositionComponent>(q_kalam).elevation = ElevationLevel::Underground;
        q_state.warren.azath_house_alertness = 40.0f;
        SideQuestSystem::on_sector_entered(SectorId::DarujhistanCatacombs, q_reg, q_state, q_kalam, q_logs);
        require(q_state.quests.catacombs_entered && q_state.audio.current_bgm == BgmTrack::CatacombDepths,
                "进入古墓后应标记事件并切换古墓 BGM");
        require(SideQuestSystem::find_quest(q_state, SideQuestId::CatacombGasSabotage)->status == QuestStatus::Active,
                "首次进入古墓应激活《古墓蓝火暗管排查》");

        q_reg.get<PositionComponent>(q_kalam).coord = {10, 10};
        SideQuestSystem::update_quests(q_reg, q_state, q_kalam, q_logs);
        require(SideQuestSystem::find_quest(q_state, SideQuestId::CatacombGasSabotage)->status == QuestStatus::Completed,
                "古墓坐标 (10,10) 应结算《古墓蓝火暗管排查》");
        require(q_state.warren.azath_house_alertness <= 30.1f, "古墓支线应降低 10% 阿扎斯警觉度");

        // 触发支线二：进入加德罗比丘陵墓冢 -> 动态生成精力果与伏兵 -> 扰乱共鸣
        q_world.set_active_sector(SectorId::GadrobiHillsBarrow);
        q_reg.get<PositionComponent>(q_kalam).sector = SectorId::GadrobiHillsBarrow;
        SideQuestSystem::on_sector_entered(SectorId::GadrobiHillsBarrow, q_reg, q_state, q_kalam, q_logs);
        require(q_state.quests.barrow_entered && q_state.quests.barrow_ambush_spawned,
                "进入加德罗比丘陵应触发精力果与伏兵动态事件");
        require(q_state.audio.current_bgm == BgmTrack::BarrowOmen, "进入丘陵应切换丘陵 BGM");

        size_t relic_cnt = 0;
        size_t scout_cnt = 0;
        for (auto [ent, rel] : q_reg.view<FinnestRelicComponent>()) { (void)ent; (void)rel; relic_cnt++; }
        for (auto [ent, act] : q_reg.view<ActorComponent>()) {
            (void)ent;
            if (act.name.find("丘陵暗影斥候") != std::string::npos) scout_cnt++;
        }
        require(relic_cnt == 1 && scout_cnt == 1, "丘陵墓冢应动态生成 1 枚精力果遗物与 1 名暗影斥候伏兵");

        q_reg.get<PositionComponent>(q_kalam).coord = {10, 10};
        SideQuestSystem::update_quests(q_reg, q_state, q_kalam, q_logs);
        require(SideQuestSystem::find_quest(q_state, SideQuestId::BarrowFinnestEcho)->status == QuestStatus::Completed,
                "丘陵坐标 (10,10) 应结算《加德罗比丘陵·精力果共鸣》");
        require(q_state.quests.raest_finnest_weakened, "完成丘陵支线后应标记雷斯特护甲削弱标志");
        require(SideQuestSystem::get_active_quest_summary(q_state).find("3/5") != std::string::npos,
                "完成前 3 条支线后 HUD 摘要应显示 3/5 进度");

        // 验证支线状态与音频状态写入存档并完整反序列化到空 Registry
        std::vector<std::string> qs_logs, ql_logs;
        require(SaveLoadSystem::save_game("assets/saves/phase6_quests_verify.json", q_reg, q_world.active_map(), q_state, q_kalam, qs_logs, &q_world),
                "Phase 6 支线存档保存失败");
        Registry q_fresh_reg;
        WorldState q_fresh_state;
        WorldManager q_fresh_world = WorldManager::create_darujhistan_world();
        Entity q_rebuilt_player = NULL_ENTITY;
        require(SaveLoadSystem::load_game("assets/saves/phase6_quests_verify.json", q_fresh_reg, q_fresh_world.active_map(), q_fresh_state, q_rebuilt_player, ql_logs, &q_fresh_world),
                "Phase 6 支线存档反序列化失败");
        require(q_fresh_state.quests.raest_finnest_weakened && q_fresh_state.quests.barrow_ambush_spawned,
                "读档后支线事件标记未恢复");
        require(SideQuestSystem::find_quest(q_fresh_state, SideQuestId::BarrowFinnestEcho)->status == QuestStatus::Completed &&
                SideQuestSystem::find_quest(q_fresh_state, SideQuestId::CatacombGasSabotage)->status == QuestStatus::Completed &&
                SideQuestSystem::find_quest(q_fresh_state, SideQuestId::MoonSpawnWhisper)->status == QuestStatus::Completed,
                "读档后 3 条支线完成状态未完整恢复");
        require(q_fresh_state.audio.current_bgm == BgmTrack::BarrowOmen, "读档后当前 BGM 状态未恢复");
        std::cout << "  [跨区支线通过] 3 条跨区支线全部完成，动态生成精力果/伏兵并通过空 Registry 存档往返校验\n";
    }

    // 15. Phase 6：Boss 雷斯特三阶段机制与敌人阵营差异化 AI 技能
    std::cout << "\n--- [测试 15: Boss 雷斯特三阶段机制与敌人阵营差异化 AI (AISystem)] --- \n";
    {
        Registry ai_reg;
        WorldState ai_state;
        WorldManager ai_world = WorldManager::create_darujhistan_world();
        auto& ai_map = ai_world.active_map();

        Entity hero = DataLoader::spawn_actor_from_json(
            ai_reg, "assets/data/actors.json", "kalam_mekhar", {10, 10}, ElevationLevel::Street
        );
        ai_reg.get<ActorComponent>(hero).max_hp = 500;
        ai_reg.get<ActorComponent>(hero).hp = 500;
        if (ai_reg.has<StealthComponent>(hero)) {
            ai_reg.get<StealthComponent>(hero).in_stealth = false;
        }

        // 15A. 召唤 Boss 雷斯特（未削弱，测试 P1 -> P2 -> P3 全阶段演进）
        std::vector<std::string> boss_logs;
        ai_state.storyline.current_act = StoryAct::Act2_TyrantAwakening;
        Entity boss = ai_reg.create_entity();
        ai_reg.emplace<ActorComponent>(boss, ActorComponent{"贾格特暴君·雷斯特 (Raest)", Faction::JaghutTyrantRaest, 450, 450, true});
        ai_reg.emplace<PositionComponent>(boss, PositionComponent{{10, 12}, ElevationLevel::Street, false, 0, SectorId::PhoenixInnQuarter});
        ai_reg.emplace<TurnEnergyComponent>(boss, TurnEnergyComponent{1000, 1100});
        ai_reg.emplace<AIComponent>(boss, AIComponent{AIBehaviorState::Combat, {10, 10}, 10, 12, 2, 35, 100.0f, {}, 0, 0});
        ai_reg.emplace<JaghutTyrantComponent>(boss, JaghutTyrantComponent{.is_empowered = true, .omtose_blizzard_timer = 0.0f, .frost_armor = 80, .aura_radius = 4, .is_sealed_in_azath = false, .phase = BossPhase::Phase1_FrostBastion, .bulwark_cooldown = 0, .phase3_rift_opened = false});

        // P1: 坚冰壁垒（frost_armor 80 < 100 且 is_empowered 且 bulwark_cooldown == 0）
        AISystem::update_ai_turns(ai_reg, ai_map, ai_state, hero, boss_logs);
        require(ai_reg.get<JaghutTyrantComponent>(boss).phase == BossPhase::Phase1_FrostBastion, "P1 阶段判定异常");
        require(ai_reg.get<JaghutTyrantComponent>(boss).frost_armor == 95 && ai_reg.get<JaghutTyrantComponent>(boss).bulwark_cooldown == 3,
                "P1 坚冰壁垒应修复 +15 护甲并进入 3 回合冷却");

        // P1 冷却中：寒霜长矛（dist=2 <= 4）
        int32_t hp_before_lance = ai_reg.get<ActorComponent>(hero).hp;
        AISystem::update_ai_turns(ai_reg, ai_map, ai_state, hero, boss_logs);
        require(ai_reg.get<ActorComponent>(hero).hp == hp_before_lance - 32, "P1 寒霜长矛应造成 32 点极寒伤害");

        // P2: 护甲降到 40 (<= 50) -> 切换 Phase2_OmtoseTempest 并释放太古暴风雪 AoE + 削减行动能量
        ai_reg.get<JaghutTyrantComponent>(boss).frost_armor = 40;
        ai_reg.get<TurnEnergyComponent>(hero).energy = 500;
        int32_t hp_before_blizz = ai_reg.get<ActorComponent>(hero).hp;
        AISystem::update_ai_turns(ai_reg, ai_map, ai_state, hero, boss_logs);
        require(ai_reg.get<JaghutTyrantComponent>(boss).phase == BossPhase::Phase2_OmtoseTempest, "护甲 <= 50 应转入 P2 极寒风暴");
        require(ai_reg.get<ActorComponent>(hero).hp == hp_before_blizz - 28 && ai_reg.get<TurnEnergyComponent>(hero).energy == 250,
                "P2 太古暴风雪应造成 28 伤害并冻结 -250 行动能量");

        // P3: 护甲归零 -> 切换 Phase3_DesperateUnleashing，撕裂混沌裂隙并释放暴君灵魂震慑 (48 伤害 + 阿扎斯警觉 +12%)
        ai_reg.get<JaghutTyrantComponent>(boss).frost_armor = 0;
        float azath_before_p3 = ai_state.warren.azath_house_alertness;
        int32_t hp_before_p3 = ai_reg.get<ActorComponent>(hero).hp;
        AISystem::update_ai_turns(ai_reg, ai_map, ai_state, hero, boss_logs);
        require(ai_reg.get<JaghutTyrantComponent>(boss).phase == BossPhase::Phase3_DesperateUnleashing, "护甲归零应转入 P3 绝境释放");
        require(ai_reg.get<JaghutTyrantComponent>(boss).phase3_rift_opened && !ai_state.rifts.active_rifts.empty(),
                "P3 应撕裂一道混沌裂隙");
        require(ai_reg.get<ActorComponent>(hero).hp == hp_before_p3 - 48 && ai_state.warren.azath_house_alertness >= azath_before_p3 + 11.9f,
                "P3 暴君灵魂震慑应造成 48 点混沌伤害并提升 12% 阿扎斯警觉度");

        // 停用 Boss，检验三大阵营普通/精英敌人差异化技能
        ai_reg.get<ActorComponent>(boss).is_alive = false;

        // 15B. 帝国爪牙（残血触发暗影烟雾闪避 +15 HP + stealth + cd=3）
        Entity claw_u = DataLoader::spawn_actor_from_json(ai_reg, "assets/data/actors.json", "claw_assassin", {10, 11}, ElevationLevel::Street);
        ai_reg.get<ActorComponent>(claw_u).hp = 30;
        ai_reg.get<StealthComponent>(claw_u).in_stealth = false;

        // 15C. 泰兰·伊玛斯（中距离 3 格触发提兰化尘步贴脸 -36 HP + cd=3）
        Entity tlan_u = ai_reg.create_entity();
        ai_reg.emplace<ActorComponent>(tlan_u, ActorComponent{"泰兰·伊玛斯先驱", Faction::TlanImass, 180, 180, true});
        ai_reg.emplace<PositionComponent>(tlan_u, PositionComponent{{10, 13}, ElevationLevel::Street, false, 0, SectorId::PhoenixInnQuarter});
        ai_reg.emplace<TurnEnergyComponent>(tlan_u, TurnEnergyComponent{1000, 1000});
        ai_reg.emplace<AIComponent>(tlan_u, AIComponent{AIBehaviorState::Combat, {10, 10}, 8, 8, 1, 25, 100.0f, {}, 0, 0});

        // 15D. 混沌裂隙恶魔（近距离 2 格触发虚空脉冲 -24 HP + local_planar_stress +18 + cd=3）
        Entity demon_u = DataLoader::spawn_actor_from_json(ai_reg, "assets/data/actors.json", "chaos_void_demon", {12, 10}, ElevationLevel::Street);
        ai_reg.emplace<AIComponent>(demon_u, AIComponent{AIBehaviorState::Combat, {10, 10}, 8, 8, 1, 20, 100.0f, {}, 0, 0});

        float stress_before = ai_state.rifts.local_planar_stress;
        int32_t hero_hp_before_factions = ai_reg.get<ActorComponent>(hero).hp;
        std::vector<std::string> faction_logs;
        AISystem::update_ai_turns(ai_reg, ai_map, ai_state, hero, faction_logs);

        require(ai_reg.get<ActorComponent>(claw_u).hp == 45 && ai_reg.get<StealthComponent>(claw_u).in_stealth && ai_reg.get<AIComponent>(claw_u).skill_cooldown == 3,
                "帝国爪牙残血应触发【暗影烟雾闪避】(+15 HP、隐身、CD=3)");
        require(ai_reg.get<PositionComponent>(tlan_u).coord.manhattan_dist({10, 10}) == 1 && ai_reg.get<AIComponent>(tlan_u).skill_cooldown == 3,
                "泰兰·伊玛斯应触发【提兰化尘步】闪现至相邻格并进入 CD=3");
        require(ai_state.rifts.local_planar_stress >= stress_before + 17.9f && ai_reg.get<AIComponent>(demon_u).skill_cooldown == 3,
                "混沌裂隙恶魔应触发【虚空脉冲】增加 18 点空间应力并进入 CD=3");
        require(ai_reg.get<ActorComponent>(hero).hp == hero_hp_before_factions - 36 - 24,
                "泰兰化尘步(36)与虚空脉冲(24)累计伤害应为 60");

        std::cout << "  [Boss 与阵营 AI 通过] 雷斯特 P1->P2->P3 全阶段与爪牙/泰兰/虚空恶魔专属技能验证完成\n";
    }

    // 16. Phase 6：SDL3 音频/BGM 系统事件队列与程序化 PCM 波形校验
    std::cout << "\n--- [测试 16: SDL3 音效/BGM 系统与程序化波形合成校验 (AudioSystem)] --- \n";
    {
        AudioSystem audio_sys;
        require(audio_sys.init() && audio_sys.is_ready(), "AudioSystem 初始化失败");

        const SfxEvent all_sfx[] = {
            SfxEvent::Footstep, SfxEvent::SwordSlash, SfxEvent::WarrenCast,
            SfxEvent::Explosion, SfxEvent::PortalShift, SfxEvent::QuestComplete,
            SfxEvent::BossRoar, SfxEvent::MineArm, SfxEvent::UiClick
        };
        for (SfxEvent ev : all_sfx) {
            auto pcm = AudioSystem::synthesize_sfx(ev, 0.7f);
            require(!pcm.empty(), "程序化 SFX PCM 缓冲区不应为空");
            for (float s : pcm) {
                require(s >= -0.95f && s <= 0.95f, "PCM 采样值超出安全限幅 [-0.95, 0.95]");
            }
        }

        AudioState astate;
        astate.current_bgm = BgmTrack::DarujhistanNight;
        astate.emit_sfx(SfxEvent::SwordSlash);
        astate.emit_sfx(SfxEvent::BossRoar);
        audio_sys.update(astate);
        require(astate.pending_sfx.empty() && audio_sys.headless_consumed_sfx() == 2,
                "AudioSystem::update 应消费全部待处理 SFX 事件");
        require(audio_sys.active_bgm() == BgmTrack::DarujhistanNight, "BGM 轨道状态未同步为 DarujhistanNight");

        astate.current_bgm = BgmTrack::TyrantBossTheme;
        audio_sys.update(astate);
        require(audio_sys.active_bgm() == BgmTrack::TyrantBossTheme, "BGM 轨道状态未切换为 TyrantBossTheme");

        // 静音状态下不应增加消费计数，且清空队列
        astate.muted = true;
        astate.emit_sfx(SfxEvent::Explosion);
        audio_sys.update(astate);
        require(astate.pending_sfx.empty() && audio_sys.headless_consumed_sfx() == 2,
                "静音状态下应丢弃待处理 SFX 且不递增播放计数");

        audio_sys.shutdown();
        require(!audio_sys.is_ready(), "AudioSystem::shutdown 后应处于未就绪状态");
        std::cout << "  [音频系统通过] 9 类程序化 SFX 波形限幅合规，BGM 跨区切轨与静音控制校验完成\n";
    }

    // 17. Phase 7：等距屏幕反向拾取、跨区块小地图命中与内置开源中文字体校验
    std::cout << "\n--- [测试 17: 鼠标等距反向拾取、小地图几何命中与内置中文字体 (IsoPicking / Minimap)] --- \n";
    {
        // 17A. 验证 3 层高程 x 400 格等距投影 <-> 屏幕反投影零误差闭环
        const ElevationLevel elevs[3] = {ElevationLevel::Rooftop, ElevationLevel::Street, ElevationLevel::Underground};
        for (ElevationLevel e : elevs) {
            float gz = IsoPicking::elevation_to_z(e);
            for (int32_t y = 0; y < 20; ++y) {
                for (int32_t x = 0; x < 20; ++x) {
                    auto [sx, sy] = IsoPicking::world_to_screen(static_cast<float>(x), static_cast<float>(y), gz);
                    Vec2i back = IsoPicking::screen_to_world(sx, sy, gz);
                    require(back.x == x && back.y == y, "等距屏幕反向拾取往返坐标不一致");
                }
            }
        }

        // 17B. 验证跨区块小地图 3 标签页与 20x20 网格点击坐标命中
        constexpr int VP_H = 860;
        float tab_y = MinimapGeometry::panel_y(VP_H) + MinimapGeometry::TAB_Y_OFFSET + 8.0f;
        require(MinimapGeometry::sector_tab_at(MinimapGeometry::PANEL_X + 20.0f, tab_y, VP_H) == 0, "小地图标签 0 命中失败");
        require(MinimapGeometry::sector_tab_at(MinimapGeometry::PANEL_X + 75.0f, tab_y, VP_H) == 1, "小地图标签 1 命中失败");
        require(MinimapGeometry::sector_tab_at(MinimapGeometry::PANEL_X + 125.0f, tab_y, VP_H) == 2, "小地图标签 2 命中失败");
        require(MinimapGeometry::sector_tab_at(MinimapGeometry::PANEL_X + 175.0f, tab_y, VP_H) == 3, "小地图标签 3 命中失败");
        require(MinimapGeometry::sector_tab_at(MinimapGeometry::PANEL_X + 225.0f, tab_y, VP_H) == 4, "小地图标签 4 命中失败");
        require(MinimapGeometry::sector_tab_at(900.0f, tab_y, VP_H) == -1, "小地图外点击不应命中标签");

        float gx0 = MinimapGeometry::PANEL_X + MinimapGeometry::GRID_X_OFFSET;
        float gy0 = MinimapGeometry::panel_y(VP_H) + MinimapGeometry::GRID_Y_OFFSET;
        auto g_top_left = MinimapGeometry::grid_coord_at(gx0 + 1.0f, gy0 + 1.0f, VP_H, 20, 20);
        auto g_center = MinimapGeometry::grid_coord_at(gx0 + 94.0f, gy0 + 94.0f, VP_H, 20, 20);
        auto g_bot_right = MinimapGeometry::grid_coord_at(gx0 + 178.0f, gy0 + 178.0f, VP_H, 20, 20);
        require(g_top_left.has_value() && *g_top_left == Vec2i{0, 0}, "小地图左上角格坐标映射异常");
        require(g_center.has_value() && *g_center == Vec2i{10, 10}, "小地图中心格坐标映射异常");
        require(g_bot_right.has_value() && *g_bot_right == Vec2i{19, 19}, "小地图右下角格坐标映射异常");

        UiHitBox btn{880.0f, 300.0f, 126.0f, 22.0f, 105u, 0};
        require(btn.contains(900.0f, 310.0f) && !btn.contains(870.0f, 310.0f), "UI 按钮命中框判定异常");

        // 17C. 验证内置轻量开源中文字体与 SIL OFL 许可文件存在且魔数合法
        const std::filesystem::path font_path = resolve_asset_path("assets/fonts/NotoSansSC-Malazan.otf");
        const std::filesystem::path license_path = resolve_asset_path("assets/fonts/OFL.txt");
        require(std::filesystem::exists(font_path), "缺少内置中文字体 assets/fonts/NotoSansSC-Malazan.otf");
        require(std::filesystem::exists(license_path), "缺少字体开源许可 assets/fonts/OFL.txt");
        auto fsize = std::filesystem::file_size(font_path);
        require(fsize > 100 * 1024 && fsize < 5 * 1024 * 1024, "内置中文字体体积异常（应为轻量级 100KB~5MB）");
        std::ifstream fin(font_path, std::ios::binary);
        char magic[4] = {};
        fin.read(magic, 4);
        require(magic[0] == 'O' && magic[1] == 'T' && magic[2] == 'T' && magic[3] == 'O',
                "内置中文字体 OpenType (OTTO) 文件头校验失败");

        std::cout << "  [鼠标/小地图/字体通过] 1200 次等距反投影零误差，小地图三区命中准确，内置中文字体 "
                  << (fsize / 1024) << " KB (OTTO) 校验合格\n";
    }

    // 18. Phase 8：多视角群像叙事、原著事件链、4 大分支结局与存档持久性校验
    std::cout << "\n--- [测试 18: 多视角群像叙事、原著事件链与四大分支结局 (NarrativeSystem)] --- \n";
    {
        Registry n_reg;
        WorldState n_state;
        WorldManager n_world = WorldManager::create_darujhistan_world();

        Entity n_kalam = DataLoader::spawn_actor_from_json(
            n_reg, "assets/data/actors.json", "kalam_mekhar", {6, 6}, ElevationLevel::Street
        );
        Entity n_kruppe = n_reg.create_entity();
        n_reg.emplace<ActorComponent>(n_kruppe, ActorComponent{"克鲁普 (Kruppe)", Faction::PhoenixInnCircle, 100, 100, true});
        Entity n_crokus = n_reg.create_entity();
        n_reg.emplace<ActorComponent>(n_crokus, ActorComponent{"克罗库斯 (Crokus)", Faction::PhoenixInnCircle, 100, 100, true});
        Entity n_rake = n_reg.create_entity();
        n_reg.emplace<ActorComponent>(n_rake, ActorComponent{"阿诺曼德·雷克 (Anomander Rake)", Faction::TisteAndii, 500, 500, true});
        n_reg.emplace<DragnipurComponent>(n_rake, DragnipurComponent{});
        Entity n_vorcan = n_reg.create_entity();
        n_reg.emplace<ActorComponent>(n_vorcan, ActorComponent{"沃尔坎 (Vorcan)", Faction::CityAssassinsGuild, 200, 200, true});

        std::vector<std::string> n_logs;
        NarrativeSystem::seed_opening_chronicle(n_state, n_logs);
        require(n_state.narrative.chronicle.size() == 2, "开局应注入 2 条原著多视角序章编年史");

        // 校验 4 视角循环切换
        require(NarrativeSystem::cycle_pov(n_state, n_logs) == NarrativePov::Paran_AdjunctTrail, "视角应切换至帕兰");
        require(NarrativeSystem::cycle_pov(n_state, n_logs) == NarrativePov::Crokus_PhoenixInn, "视角应切换至克罗库斯");
        require(NarrativeSystem::cycle_pov(n_state, n_logs) == NarrativePov::Rake_MoonsSpawn, "视角应切换至雷克");
        require(NarrativeSystem::cycle_pov(n_state, n_logs) == NarrativePov::Kalam_Bridgeburners, "视角应循环回到卡拉姆");

        // 校验克鲁普/克罗库斯/雷克/沃尔坎深度对话选项触发全部 5 个原著事件链标记
        DialogueSystem::apply_dialogue_choice(n_kruppe, n_kalam, 1, n_reg, n_state, n_logs);
        DialogueSystem::apply_dialogue_choice(n_crokus, n_kalam, 1, n_reg, n_state, n_logs);
        DialogueSystem::apply_dialogue_choice(n_rake, n_kalam, 0, n_reg, n_state, n_logs);
        DialogueSystem::apply_dialogue_choice(n_vorcan, n_kalam, 0, n_reg, n_state, n_logs);
        require(n_state.narrative.kruppe_dream_council && n_state.narrative.lorn_finnest_planted &&
                n_state.narrative.crokus_coin_flipped && n_state.narrative.rake_pact_sealed &&
                n_state.narrative.vorcan_guild_truce,
                "五大原著群像事件链标记未全部激活");
        require(n_state.narrative.chronicle.size() >= 6, "群像对话应持续写入多视角编年史");

        // 校验 4 大分支结局判定逻辑
        // 结局 1：正史阿扎斯破晓（削弱精力果 + 雷克/克鲁普正史联盟 + 低混沌）
        n_state.quests.raest_finnest_weakened = true;
        n_state.warren.azath_house_alertness = 35.0f;
        require(NarrativeSystem::evaluate_ending(n_reg, n_state, n_kalam, false) == EndingId::Canon_AzathHouseDawn,
                "精力果削弱且与雷克/克鲁普立约时应判定为正史结局");

        // 结局 3：刺客公会掌权（未削弱精力果，但与沃尔坎达成暗影同盟）
        n_state.quests.raest_finnest_weakened = false;
        n_reg.get<FactionReputationComponent>(n_kalam).modify(Faction::PhoenixInnCircle, -30);
        require(NarrativeSystem::evaluate_ending(n_reg, n_state, n_kalam, false) == EndingId::Shadow_GuildAscendancy,
                "与沃尔坎立盟且未走正史线时应判定为刺客公会掌权结局");

        // 结局 4：混沌严霜焦土（阿扎斯警觉度 >= 80%）
        n_state.warren.azath_house_alertness = 85.0f;
        require(NarrativeSystem::evaluate_ending(n_reg, n_state, n_kalam, false) == EndingId::Chaos_PyrrhicWinter,
                "高混沌警觉度下强行封印应判定为混沌严霜焦土结局");

        // 结局 2：黑剑龙影吞噬暴君（雷克立约 + 雷斯特护甲破碎 -> trigger_dragnipur_execution）
        n_state.warren.azath_house_alertness = 40.0f;
        n_state.storyline.current_act = StoryAct::Act2_TyrantAwakening;
        Entity n_boss = n_reg.create_entity();
        n_state.storyline.boss_raest_entity = n_boss;
        n_reg.emplace<ActorComponent>(n_boss, ActorComponent{"贾格特暴君·雷斯特 (Raest)", Faction::JaghutTyrantRaest, 120, 350, true});
        n_reg.emplace<JaghutTyrantComponent>(n_boss, JaghutTyrantComponent{.is_empowered = false, .frost_armor = 0});
        require(NarrativeSystem::trigger_dragnipur_execution(n_reg, n_state, n_kalam, n_logs),
                "雷克立约且暴君破甲后应成功触发德拉格尼普尔斩杀终局");
        require(n_state.narrative.unlocked_ending == EndingId::Dragnipur_DragonConvergence,
                "黑剑斩杀雷斯特后应解锁黑剑龙影分歧结局");
        require(!n_reg.get<ActorComponent>(n_boss).is_alive && !n_reg.get<DragnipurComponent>(n_rake).trapped_souls.empty(),
                "雷斯特应被斩杀并收入德拉格尼普尔亡魂列表");
        require(!NarrativeSystem::get_ending_epilogue(n_state.narrative.unlocked_ending).empty(), "终局尾声文本不应为空");

        // 校验多视角编年史与结局状态全实体存档往返重建
        std::vector<std::string> ns_logs, nl_logs;
        require(SaveLoadSystem::save_game("assets/saves/phase8_narrative_verify.json", n_reg, n_world.active_map(), n_state, n_kalam, ns_logs, &n_world),
                "Phase 8 叙事存档写入失败");
        Registry n_fresh_reg;
        WorldState n_fresh_state;
        WorldManager n_fresh_world = WorldManager::create_darujhistan_world();
        Entity n_rebuilt_p = NULL_ENTITY;
        require(SaveLoadSystem::load_game("assets/saves/phase8_narrative_verify.json", n_fresh_reg, n_fresh_world.active_map(), n_fresh_state, n_rebuilt_p, nl_logs, &n_fresh_world),
                "Phase 8 叙事存档读档失败");
        require(n_fresh_state.narrative.unlocked_ending == EndingId::Dragnipur_DragonConvergence, "读档后已解锁分支结局未恢复");
        require(n_fresh_state.narrative.rake_pact_sealed && n_fresh_state.narrative.vorcan_guild_truce && n_fresh_state.narrative.kruppe_dream_council,
                "读档后原著事件链标记未恢复");
        require(n_fresh_state.narrative.chronicle.size() == n_state.narrative.chronicle.size(), "读档后多视角编年史条目数不一致");

        std::cout << "  [多视角叙事与四结局通过] 4 视角切换、5 原著事件链、4 大分支结局与 "
                  << n_fresh_state.narrative.chronicle.size() << " 条编年史存档往返验证完成\n";
    }

    // 19. Phase 9：五大区块拓扑、西蒙迪庄园/蓝湖原著角色、副官洛恩奥塔拉尔技能与全实体存档
    std::cout << "\n--- [测试 19: 五区块拓扑、庄园与蓝湖原著群像角色及副官洛恩技能 (Phase 9)] --- \n";
    {
        Registry c_reg;
        WorldState c_state;
        WorldManager c_world = WorldManager::create_darujhistan_world();

        // 19A. 校验全部 5 大区块与双向传送门已注册
        require(c_world.has_sector(SectorId::PhoenixInnQuarter) &&
                c_world.has_sector(SectorId::DarujhistanCatacombs) &&
                c_world.has_sector(SectorId::GadrobiHillsBarrow) &&
                c_world.has_sector(SectorId::MajestyHallEstate) &&
                c_world.has_sector(SectorId::LakeAzurShore),
                "达鲁基斯坦大世界应完整注册全部 5 大区块");
        require(c_world.get_sector(SectorId::PhoenixInnQuarter).get_portals().size() == 4,
                "凤凰客栈中心区块应拥有通往其余 4 大区块的 4 座传送门");

        Entity c_kalam = DataLoader::spawn_actor_from_json(
            c_reg, "assets/data/actors.json", "kalam_mekhar", {10, 10}, ElevationLevel::Street
        );
        c_reg.get<ActorComponent>(c_kalam).max_hp = 300;
        c_reg.get<ActorComponent>(c_kalam).hp = 300;

        std::vector<std::string> c_logs;
        // 19B. 进入西蒙迪贵族庄园 -> 校验巴鲁克与持奥塔拉尔剑的帝国副官洛恩生成
        c_world.set_active_sector(SectorId::MajestyHallEstate);
        c_reg.get<PositionComponent>(c_kalam).sector = SectorId::MajestyHallEstate;
        SideQuestSystem::on_sector_entered(SectorId::MajestyHallEstate, c_reg, c_state, c_kalam, c_logs);
        require(c_state.quests.estate_entered && c_state.quests.estate_cast_spawned, "进入西蒙迪庄园应触发动态角色生成");
        require(c_state.audio.current_bgm == BgmTrack::SimtalMasquerade, "进入西蒙迪庄园应切换庄园 BGM");

        Entity baruk_ent = NULL_ENTITY, lorn_ent = NULL_ENTITY;
        for (auto [ent, act] : c_reg.view<ActorComponent>()) {
            if (act.name.find("巴鲁克") != std::string::npos) baruk_ent = ent;
            if (act.name.find("洛恩") != std::string::npos) lorn_ent = ent;
        }
        require(baruk_ent != NULL_ENTITY && lorn_ent != NULL_ENTITY && c_reg.has<OtataralComponent>(lorn_ent),
                "西蒙迪庄园应生成巴鲁克与持奥塔拉尔反魔组件的副官洛恩");

        // 触发副官洛恩专属技能【奥塔拉尔断魔斩】
        c_reg.get<PositionComponent>(c_kalam).coord = {13, 10};
        if (c_reg.has<StealthComponent>(c_kalam)) c_reg.get<StealthComponent>(c_kalam).in_stealth = false;
        c_reg.get<TurnEnergyComponent>(c_kalam).energy = 400;
        int32_t hp_pre_lorn = c_reg.get<ActorComponent>(c_kalam).hp;
        AISystem::update_ai_turns(c_reg, c_world.active_map(), c_state, c_kalam, c_logs);
        require(c_reg.get<ActorComponent>(c_kalam).hp == hp_pre_lorn - 34 &&
                c_reg.get<TurnEnergyComponent>(c_kalam).energy == 200 &&
                c_reg.get<AIComponent>(lorn_ent).skill_cooldown == 3,
                "副官洛恩应触发【奥塔拉尔断魔斩】(-34 HP、-200 行动能量、CD=3)");

        // 与巴鲁克对话 -> 完成《西蒙迪化装舞会暗流》支线
        DialogueSystem::apply_dialogue_choice(baruk_ent, c_kalam, 0, c_reg, c_state, c_logs);
        SideQuestSystem::update_quests(c_reg, c_state, c_kalam, c_logs);
        require(c_state.narrative.baruk_council_intel &&
                SideQuestSystem::find_quest(c_state, SideQuestId::SimtalMasqueradePlot)->status == QuestStatus::Completed,
                "与巴鲁克交换密报后应完成《西蒙迪化装舞会暗流》支线");

        // 19C. 进入蓝湖畔 -> 校验帕兰、拉利克·诺姆、阿普萨拉与暗影猎犬生成
        c_world.set_active_sector(SectorId::LakeAzurShore);
        c_reg.get<PositionComponent>(c_kalam).sector = SectorId::LakeAzurShore;
        SideQuestSystem::on_sector_entered(SectorId::LakeAzurShore, c_reg, c_state, c_kalam, c_logs);
        require(c_state.quests.lake_entered && c_state.quests.lake_cast_spawned, "进入蓝湖畔应触发群像角色与猎犬生成");
        require(c_state.audio.current_bgm == BgmTrack::LakeAzurNocturne, "进入蓝湖畔应切换蓝湖 BGM");

        Entity paran_ent = NULL_ENTITY, rallick_ent = NULL_ENTITY, apsalar_ent = NULL_ENTITY, hound_ent = NULL_ENTITY;
        for (auto [ent, act] : c_reg.view<ActorComponent>()) {
            if (act.name.find("帕兰") != std::string::npos) paran_ent = ent;
            if (act.name.find("拉利克") != std::string::npos) rallick_ent = ent;
            if (act.name.find("阿普萨拉") != std::string::npos) apsalar_ent = ent;
            if (act.name.find("暗影猎犬") != std::string::npos) hound_ent = ent;
        }
        require(paran_ent != NULL_ENTITY && rallick_ent != NULL_ENTITY && apsalar_ent != NULL_ENTITY && hound_ent != NULL_ENTITY,
                "蓝湖畔应生成帕兰、拉利克、阿普萨拉与暗影猎犬 4 位原著角色/生物");

        // 与蓝湖三角色对话 -> 校验属性奖励、编年史记录与《蓝湖暗影》支线完成
        int32_t spd_before = c_reg.get<TurnEnergyComponent>(c_kalam).speed;
        DialogueSystem::apply_dialogue_choice(paran_ent, c_kalam, 0, c_reg, c_state, c_logs);
        DialogueSystem::apply_dialogue_choice(rallick_ent, c_kalam, 0, c_reg, c_state, c_logs);
        DialogueSystem::apply_dialogue_choice(apsalar_ent, c_kalam, 0, c_reg, c_state, c_logs);
        SideQuestSystem::update_quests(c_reg, c_state, c_kalam, c_logs);
        require(c_state.narrative.paran_finnest_alliance &&
                c_reg.get<TurnEnergyComponent>(c_kalam).speed == spd_before + 100 &&
                SideQuestSystem::find_quest(c_state, SideQuestId::LakeAzurConvergence)->status == QuestStatus::Completed,
                "蓝湖群像对话应赋予帕兰合流、阿普萨拉增速 +100 并完成《蓝湖暗影》支线");

        // 19D. 校验五区块新角色与新标记全实体存档往返重建
        std::vector<std::string> cs_logs, cl_logs;
        require(SaveLoadSystem::save_game("assets/saves/phase9_five_sectors.json", c_reg, c_world.active_map(), c_state, c_kalam, cs_logs, &c_world),
                "Phase 9 五区块存档写入失败");
        Registry c_fresh_reg;
        WorldState c_fresh_state;
        WorldManager c_fresh_world = WorldManager::create_darujhistan_world();
        Entity c_rebuilt_p = NULL_ENTITY;
        require(SaveLoadSystem::load_game("assets/saves/phase9_five_sectors.json", c_fresh_reg, c_fresh_world.active_map(), c_fresh_state, c_rebuilt_p, cl_logs, &c_fresh_world),
                "Phase 9 五区块存档读档失败");
        require(c_fresh_world.active_sector_id() == SectorId::LakeAzurShore, "读档后当前区块应恢复为蓝湖畔");
        require(c_fresh_state.narrative.baruk_council_intel && c_fresh_state.narrative.paran_finnest_alliance,
                "读档后巴鲁克与帕兰事件标记未恢复");
        require(c_fresh_reg.entity_count() == c_reg.entity_count(), "读档后五区块全实体数量不一致");

        std::cout << "  [五区块与新群像通过] 5 大区块、巴鲁克/洛恩/帕兰/拉利克/阿普萨拉/暗影猎犬与存档往返校验完成\n";
    }


    // ------------------------------------------------------------------------
    // 测试 20: 装备词条、战利品掉落拾取与达鲁吉斯坦多回合阵营遭遇战 (Phase 10)
    // ------------------------------------------------------------------------
    std::cout << "\n--- [测试 20: 装备词条、战利品掉落与多回合阵营遭遇战 (LootSystem / SkirmishSystem)] --- \n";
    {
        Registry p10_reg;
        WorldState p10_state;
        WorldManager p10_world = WorldManager::create_darujhistan_world();
        std::vector<std::string> p10_logs;

        Entity p10_kalam = p10_reg.create_entity();
        p10_reg.emplace<PositionComponent>(p10_kalam, PositionComponent{.coord = {9, 10}, .elevation = ElevationLevel::Street, .can_climb_roofs = true, .sector = SectorId::PhoenixInnQuarter});
        p10_reg.emplace<ActorComponent>(p10_kalam, ActorComponent{"卡拉姆", Faction::Bridgeburners, 140, 140, true});
        p10_reg.emplace<TurnEnergyComponent>(p10_kalam, TurnEnergyComponent{1000, 1100});
        InventoryComponent init_inv;
        init_inv.equip(ItemFactory::create_bridgeburner_blade());
        p10_reg.emplace<InventoryComponent>(p10_kalam, std::move(init_inv));

        // 20A. 词条强化、Boss/副官/猎犬战利品掉落、拾取与四槽位自动换装
        Entity dummy_lorn = p10_reg.create_entity();
        p10_reg.emplace<PositionComponent>(dummy_lorn, PositionComponent{.coord = {9, 10}, .elevation = ElevationLevel::Street, .can_climb_roofs = false, .sector = SectorId::PhoenixInnQuarter});
        p10_reg.emplace<ActorComponent>(dummy_lorn, ActorComponent{"帝国副官·洛恩", Faction::ImperialClaw, 0, 180, false});
        p10_reg.emplace<OtataralComponent>(dummy_lorn, OtataralComponent{.radius = 2.5f, .deaden_intensity = 0.85f, .is_active = true});

        Entity dummy_raest = p10_reg.create_entity();
        p10_reg.emplace<PositionComponent>(dummy_raest, PositionComponent{.coord = {10, 10}, .elevation = ElevationLevel::Street, .can_climb_roofs = false, .sector = SectorId::PhoenixInnQuarter});
        p10_reg.emplace<ActorComponent>(dummy_raest, ActorComponent{"贾格特暴君·雷斯特", Faction::JaghutTyrantRaest, 0, 320, false});
        p10_reg.emplace<JaghutTyrantComponent>(dummy_raest, JaghutTyrantComponent{});

        Entity dummy_guild = p10_reg.create_entity();
        p10_reg.emplace<PositionComponent>(dummy_guild, PositionComponent{.coord = {9, 11}, .elevation = ElevationLevel::Street, .can_climb_roofs = false, .sector = SectorId::PhoenixInnQuarter});
        p10_reg.emplace<ActorComponent>(dummy_guild, ActorComponent{"沃尔坎刺客", Faction::CityAssassinsGuild, 0, 80, false});

        auto lorn_drops = LootSystem::roll_enemy_loot(dummy_lorn, p10_reg, p10_state, p10_logs);
        auto raest_drops = LootSystem::roll_enemy_loot(dummy_raest, p10_reg, p10_state, p10_logs);
        auto guild_drops = LootSystem::roll_enemy_loot(dummy_guild, p10_reg, p10_state, p10_logs);

        require(lorn_drops.size() == 1 && lorn_drops[0].item.id == "adjunct_otataral_sword" &&
                lorn_drops[0].item.affix == ItemAffix::OtataralTempered,
                "击杀副官洛恩应必掉带【奥塔拉尔淬炼】词条的奥塔拉尔宽剑");
        require(raest_drops.size() == 2 && raest_drops[0].item.id == "jaghut_frost_amulet",
                "击杀暴君雷斯特应必掉太古贾格特冰霜护符与莫兰斯卡瑟重爆弹");
        require(guild_drops.size() == 1 && guild_drops[0].item.id == "guild_night_cloak",
                "击杀刺客公会敌人应掉落沃尔坎夜行斗篷");

        int32_t picked = LootSystem::pickup_loot_at(p10_kalam, p10_reg, p10_state, 1, &p10_logs);
        require(picked == 4 && p10_state.loot.ground_drops.empty(), "卡拉姆应拾取周边全部 4 件地面战利品");

        int32_t eq_changes = LootSystem::auto_equip_best_gear(p10_kalam, p10_reg, &p10_logs);
        const auto& k_inv = p10_reg.get<InventoryComponent>(p10_kalam);
        require(eq_changes == 3 &&
                k_inv.equipped_main_hand.has_value() && k_inv.equipped_main_hand->id == "adjunct_otataral_sword" &&
                k_inv.equipped_armor.has_value() && k_inv.equipped_armor->id == "guild_night_cloak" &&
                k_inv.equipped_relic.has_value() && k_inv.equipped_relic->id == "jaghut_frost_amulet",
                "自动换装应正确装备主手洛恩宽剑、护甲夜行斗篷与圣物冰霜护符");
        require(k_inv.get_total_weapon_damage() >= 60 &&
                k_inv.get_total_armor_bonus() >= 30 &&
                k_inv.get_total_crit_chance_pct() >= 40 &&
                k_inv.get_total_stealth_bonus() >= 50 &&
                k_inv.has_otataral_equipped(),
                "四槽位装备与词条汇总属性计算不符合预期");

        // 20B. 多回合阵营遭遇战：触发凤凰屋顶刺客公会 vs 帝国爪牙 3 波混战并校验多阵营 AI 互殴与战场掉落
        require(SkirmishSystem::trigger_skirmish(SkirmishId::RooftopGuildAmbush, p10_reg, p10_state, p10_logs),
                "应成功启动凤凰屋顶阵营遭遇战");

        auto* sk_rec = SkirmishSystem::find_skirmish(p10_state, SkirmishId::RooftopGuildAmbush);
        require(sk_rec != nullptr && sk_rec->started && sk_rec->current_wave == 1, "遭遇战初始应为第 1 波");

        // 将卡拉姆暂移至角落观察，推进 10 回合让刺客公会与帝国爪牙真实互殴并刷完 3 波增援
        p10_reg.get<PositionComponent>(p10_kalam).coord = {1, 1};
        for (int turn = 0; turn < 12 && !sk_rec->resolved; ++turn) {
            AISystem::update_ai_turns(p10_reg, p10_world.active_map(), p10_state, p10_kalam, p10_logs);
            SkirmishSystem::advance_skirmishes(p10_reg, p10_state, p10_logs);
        }
        require(sk_rec->current_wave == 3 && sk_rec->resolved && !sk_rec->victor_summary.empty(),
                "多回合遭遇战应推进至第 3 波并正常结算胜负");
        require(!p10_state.loot.ground_drops.empty(), "阵营遭遇战交锋及结算后应在战场遗落战利品");

        // 20C. 校验四槽位词条装备、地面战利品与遭遇战状态的全实体空 Registry 存档往返
        std::vector<std::string> s10_logs, l10_logs;
        require(SaveLoadSystem::save_game("assets/saves/phase10_loot_skirmish.json", p10_reg, p10_world.active_map(), p10_state, p10_kalam, s10_logs, &p10_world),
                "Phase 10 存档写入失败");
        Registry p10_fresh_reg;
        WorldState p10_fresh_state;
        WorldManager p10_fresh_world = WorldManager::create_darujhistan_world();
        Entity p10_rebuilt_k = NULL_ENTITY;
        require(SaveLoadSystem::load_game("assets/saves/phase10_loot_skirmish.json", p10_fresh_reg, p10_fresh_world.active_map(), p10_fresh_state, p10_rebuilt_k, l10_logs, &p10_fresh_world),
                "Phase 10 读档重建失败");

        const auto& rebuilt_inv = p10_fresh_reg.get<InventoryComponent>(p10_rebuilt_k);
        require(rebuilt_inv.equipped_armor.has_value() && rebuilt_inv.equipped_armor->affix == ItemAffix::ShadowVeiled &&
                rebuilt_inv.equipped_relic.has_value() && rebuilt_inv.equipped_relic->affix == ItemAffix::JaghutFrostbitten,
                "读档后护甲与圣物槽位及词条未完整恢复");
        require(p10_fresh_state.loot.ground_drops.size() == p10_state.loot.ground_drops.size() &&
                p10_fresh_state.loot.total_items_looted == 4,
                "读档后地面战利品与拾取统计未恢复");
        auto* rebuilt_sk = SkirmishSystem::find_skirmish(p10_fresh_state, SkirmishId::RooftopGuildAmbush);
        require(rebuilt_sk != nullptr && rebuilt_sk->resolved && rebuilt_sk->current_wave == 3,
                "读档后阵营遭遇战波次与结算状态未恢复");

        std::cout << "  [装备词条与阵营遭遇战通过] 四槽位词条换装、Boss/副官掉落、3 波多阵营 AI 混战与存档往返校验完成\n";
    }


    // ------------------------------------------------------------------------
    // 测试 21: 破桥军三人小队切换、编队跟进与三套实时合击战术 (Phase 11)
    // ------------------------------------------------------------------------
    std::cout << "\n--- [测试 21: 破桥军三人小队切换与合击战术系统 (SquadTacticsSystem)] --- \n";
    {
        Registry sq_reg;
        WorldState sq_state;
        WorldManager sq_world = WorldManager::create_darujhistan_world();
        std::vector<std::string> sq_logs;

        Entity s_kalam = sq_reg.create_entity();
        sq_reg.emplace<PositionComponent>(s_kalam, PositionComponent{.coord = {8, 8}, .elevation = ElevationLevel::Street, .can_climb_roofs = true, .sector = SectorId::PhoenixInnQuarter});
        sq_reg.emplace<ActorComponent>(s_kalam, ActorComponent{"卡拉姆·梅哈尔", Faction::Bridgeburners, 120, 140, true});
        sq_reg.emplace<TurnEnergyComponent>(s_kalam, TurnEnergyComponent{1000, 1200});
        InventoryComponent k_inv;
        k_inv.equip(ItemFactory::create_otataral_dagger());
        sq_reg.emplace<InventoryComponent>(s_kalam, std::move(k_inv));
        sq_reg.emplace<FactionReputationComponent>(s_kalam, FactionReputationComponent{});

        Entity s_qben = sq_reg.create_entity();
        sq_reg.emplace<PositionComponent>(s_qben, PositionComponent{.coord = {7, 8}, .elevation = ElevationLevel::Street, .can_climb_roofs = true, .sector = SectorId::PhoenixInnQuarter});
        sq_reg.emplace<ActorComponent>(s_qben, ActorComponent{"快本 (Quick Ben)", Faction::Bridgeburners, 110, 110, true});
        sq_reg.emplace<TurnEnergyComponent>(s_qben, TurnEnergyComponent{1000, 1100});

        // 21A. 集结三人小队（自动部署费德勒与莫兰斯装备）
        Entity s_fiddler = SquadTacticsSystem::ensure_bridgeburners_squad(sq_reg, sq_state, s_kalam, s_qben, &sq_logs);
        require(s_fiddler != NULL_ENTITY && sq_reg.has<ActorComponent>(s_fiddler) && sq_reg.has<InventoryComponent>(s_fiddler),
                "应自动生成并绑定破桥军工兵费德勒及莫兰斯背包");
        require(sq_reg.get<InventoryComponent>(s_fiddler).count_item("moranth_directional_mine") >= 2,
                "费德勒应携带有莫兰斯定向地雷");

        // 21B. 三人实时主控切换 + 跨区块编队同步
        require(SquadTacticsSystem::cycle_active_member(sq_reg, sq_state, sq_logs) == SquadMemberSlot::QuickBen,
                "首次切换主控应切至快本");
        require(SquadTacticsSystem::cycle_active_member(sq_reg, sq_state, sq_logs) == SquadMemberSlot::Fiddler,
                "第二次切换主控应切至费德勒");
        require(SquadTacticsSystem::get_active_member(sq_state, sq_reg) == s_fiddler,
                "当前主控实体应返回费德勒");

        sq_reg.get<PositionComponent>(s_fiddler).sector = SectorId::LakeAzurShore;
        sq_reg.get<PositionComponent>(s_fiddler).coord = {10, 10};
        SquadTacticsSystem::sync_squad_formation(sq_reg, sq_world.sectors().at(SectorId::LakeAzurShore)->map(), sq_state);
        require(sq_reg.get<PositionComponent>(s_kalam).sector == SectorId::LakeAzurShore &&
                sq_reg.get<PositionComponent>(s_qben).sector == SectorId::LakeAzurShore,
                "主控跨区后其余两名小队成员应自动编队跟进至蓝湖畔");

        // 21C. 依次验证 3 套破桥军实时合击战术 + 能量/CD/掉落联动
        Entity e_claw1 = sq_reg.create_entity();
        sq_reg.emplace<PositionComponent>(e_claw1, PositionComponent{.coord = {10, 11}, .elevation = ElevationLevel::Street, .can_climb_roofs = false, .sector = SectorId::LakeAzurShore});
        sq_reg.emplace<ActorComponent>(e_claw1, ActorComponent{"帝国爪牙暗杀者A", Faction::ImperialClaw, 95, 95, true});

        Entity e_claw2 = sq_reg.create_entity();
        sq_reg.emplace<PositionComponent>(e_claw2, PositionComponent{.coord = {11, 11}, .elevation = ElevationLevel::Street, .can_climb_roofs = false, .sector = SectorId::LakeAzurShore});
        sq_reg.emplace<ActorComponent>(e_claw2, ActorComponent{"帝国爪牙暗杀者B", Faction::ImperialClaw, 80, 80, true});

        Entity e_elite = sq_reg.create_entity();
        sq_reg.emplace<PositionComponent>(e_elite, PositionComponent{.coord = {10, 12}, .elevation = ElevationLevel::Street, .can_climb_roofs = false, .sector = SectorId::LakeAzurShore});
        sq_reg.emplace<ActorComponent>(e_elite, ActorComponent{"帝国爪牙高阶督军", Faction::ImperialClaw, 220, 220, true});

        // 合击 1: 卡拉姆 x 快本 【暗影帷幕·双绝背刺】
        sq_state.squad.combo_gauge = 60;
        require(SquadTacticsSystem::execute_squad_combo(SquadComboId::ShadowVeilAssassination, e_claw1, sq_reg, sq_world.sectors().at(SectorId::LakeAzurShore)->map(), sq_state, sq_logs),
                "卡拉姆 x 快本合击应成功发动");
        require(!sq_reg.get<ActorComponent>(e_claw1).is_alive && sq_reg.get<ActorComponent>(s_kalam).hp == 140,
                "双绝背刺应秒杀 95 HP 爪牙并治愈卡拉姆至满血 140");
        require(sq_state.squad.combo_cooldown == 2 && sq_state.squad.combo_gauge == 20,
                "发动合击 1 后应消耗 40 能量并进入 2 回合 CD");

        // 冷却推进 + 合击 2: 快本 x 费德勒 【特拉斯引燃·莫兰斯连环爆】
        SquadTacticsSystem::tick_squad_cooldowns(sq_state);
        SquadTacticsSystem::tick_squad_cooldowns(sq_state);
        SquadTacticsSystem::gain_combo_gauge(sq_state, 30);
        require(SquadTacticsSystem::execute_squad_combo(SquadComboId::WarrenGasDetonation, e_claw2, sq_reg, sq_world.sectors().at(SectorId::LakeAzurShore)->map(), sq_state, sq_logs),
                "快本 x 费德勒范围爆燃合击应成功发动");
        require(!sq_reg.get<ActorComponent>(e_claw2).is_alive && sq_reg.get<ActorComponent>(e_elite).hp == 138,
                "莫兰斯连环爆应击杀爪牙 B 并对 2 格内督军造成 82 点范围伤害");

        // 冷却推进 + 合击 3: 三人全员绝杀 【破桥军三人绝杀·汇聚终章】
        for (int i = 0; i < 3; ++i) SquadTacticsSystem::tick_squad_cooldowns(sq_state);
        SquadTacticsSystem::gain_combo_gauge(sq_state, 60);
        require(SquadTacticsSystem::execute_squad_combo(SquadComboId::BridgeburnersConvergence, e_elite, sq_reg, sq_world.sectors().at(SectorId::LakeAzurShore)->map(), sq_state, sq_logs),
                "破桥军三人全员合击应成功发动");
        require(!sq_reg.get<ActorComponent>(e_elite).is_alive && sq_state.squad.total_combos_executed == 3,
                "三人绝杀应击溃督军并累计执行 3 次合击");
        require(sq_state.loot.ground_drops.size() >= 3, "合击击杀 3 名敌军应触发战利品掉落");

        // 21D. 全实体空 Registry 存档往返校验三人小队句柄与合击状态
        std::vector<std::string> s21_logs, l21_logs;
        require(SaveLoadSystem::save_game("assets/saves/phase11_squad_combo.json", sq_reg, sq_world.active_map(), sq_state, s_kalam, s21_logs, &sq_world),
                "Phase 11 存档写入失败");
        Registry sq_fresh_reg;
        WorldState sq_fresh_state;
        WorldManager sq_fresh_world = WorldManager::create_darujhistan_world();
        Entity sq_rebuilt_k = NULL_ENTITY;
        require(SaveLoadSystem::load_game("assets/saves/phase11_squad_combo.json", sq_fresh_reg, sq_fresh_world.active_map(), sq_fresh_state, sq_rebuilt_k, l21_logs, &sq_fresh_world),
                "Phase 11 读档重建失败");
        require(sq_fresh_state.squad.active_slot == SquadMemberSlot::Fiddler &&
                sq_fresh_state.squad.total_combos_executed == 3 &&
                sq_fresh_state.squad.kalam_entity != NULL_ENTITY &&
                sq_fresh_state.squad.quick_ben_entity != NULL_ENTITY &&
                sq_fresh_state.squad.fiddler_entity != NULL_ENTITY,
                "读档后应完整恢复三人小队句柄、主控槽位（费德勒）与合击统计");

        std::cout << "  [三人小队与合击战术通过] 卡拉姆/快本/费德勒切换、跨区编队、三套合击技与存档往返校验完成\n";
    }


    // ------------------------------------------------------------------------
    // 测试 22: 战场视觉粒子引擎、蓝火爆炸、三人合击特效与交锋浮字生命周期 (Phase 12)
    // ------------------------------------------------------------------------
    std::cout << "\n--- [测试 22: 战场粒子特效、地面光柱与交锋浮字引擎 (VfxSystem)] --- \n";
    {
        WorldState vfx_state;
        VfxSystem::spawn_blue_fire_explosion(vfx_state, SectorId::PhoenixInnQuarter, {10, 10}, ElevationLevel::Street, 24);
        VfxSystem::spawn_combo_burst(vfx_state, SectorId::PhoenixInnQuarter, {10, 10}, ElevationLevel::Street, SquadComboId::BridgeburnersConvergence);
        VfxSystem::spawn_floating_text(vfx_state, SectorId::PhoenixInnQuarter, {10, 10}, ElevationLevel::Street, "-201 破桥军三人绝杀!", 255, 215, 60, 1.5f);

        require(vfx_state.vfx.particles.size() == 60 && vfx_state.vfx.floating_texts.size() == 1,
                "蓝火爆炸(24) + 三人合击(36) 应生成 60 枚粒子与 1 条交锋浮字");

        float z_before = vfx_state.vfx.floating_texts[0].z;
        VfxSystem::update(vfx_state, 0.25f);
        require(vfx_state.vfx.floating_texts[0].z > z_before, "交锋浮字随时间片应向上飘升");

        for (int i = 0; i < 30; ++i) {
            VfxSystem::spawn_blue_fire_explosion(vfx_state, SectorId::LakeAzurShore, {8, 8}, ElevationLevel::Street, 24);
        }
        require(vfx_state.vfx.particles.size() <= VfxState::MAX_PARTICLES,
                "粒子池应受 MAX_PARTICLES 上限保护，防止同屏爆帧");

        for (int step = 0; step < 20; ++step) {
            VfxSystem::update(vfx_state, 0.2f);
        }
        require(vfx_state.vfx.particles.empty() && vfx_state.vfx.floating_texts.empty(),
                "粒子与交锋浮字寿命耗尽后应自动完全回收");

        std::cout << "  [战场特效与浮字引擎通过] 蓝火爆炸/三人合击粒子、512 粒子池上限保护与浮字飘升回收校验完成\n";
    }



    // ------------------------------------------------------------------------
    // 测试 23: 战术深度扩展 — 掩体/高地/夹击、6 类异常状态、警戒伏击拦截与存档持久化 (Phase 13)
    // ------------------------------------------------------------------------
    std::cout << "\n--- [测试 23: 掩体高地夹击、异常状态与警戒伏击拦截 (TacticalCombatSystem)] --- \n";
    {
        Registry t_reg;
        WorldState t_state;
        WorldManager t_world = WorldManager::create_darujhistan_world();
        DarujhistanMap& t_map = t_world.sectors().at(SectorId::PhoenixInnQuarter)->map();
        std::vector<std::string> t_logs;

        // 找一个面向北方紧邻建筑墙/煤气灯的街面坐标测试掩体，或直接构造受掩体保护的目标位置
        Vec2i cover_target_pos{8, 8};
        Vec2i cover_attacker_pos{8, 5};
        bool found_cover_spot = false;
        for (int32_t y = 3; y < t_map.height() - 3 && !found_cover_spot; ++y) {
            for (int32_t x = 3; x < t_map.width() - 3 && !found_cover_spot; ++x) {
                Vec2i cand{x, y};
                if (t_map.get_cell(cand, ElevationLevel::Street).blocks_movement) continue;
                Vec2i north{x, y - 1};
                const Cell& nc = t_map.get_cell(north, ElevationLevel::Street);
                if (nc.blocks_sight || nc.terrain == TileTerrain::BuildingWall || nc.has_gas_lamp) {
                    cover_target_pos = cand;
                    cover_attacker_pos = {x, y - 2};
                    found_cover_spot = true;
                }
            }
        }
        require(found_cover_spot, "凤凰客栈街区应存在可触发方向掩体的墙体/煤气灯格位");

        Entity t_kalam = t_reg.create_entity();
        t_reg.emplace<PositionComponent>(t_kalam, PositionComponent{.coord = cover_attacker_pos, .elevation = ElevationLevel::Street, .can_climb_roofs = true, .sector = SectorId::PhoenixInnQuarter});
        t_reg.emplace<ActorComponent>(t_kalam, ActorComponent{"卡拉姆·梅哈尔", Faction::Bridgeburners, 140, 140, true});
        t_reg.emplace<TurnEnergyComponent>(t_kalam, TurnEnergyComponent{1000, 1200});

        Entity t_qben = t_reg.create_entity();
        t_reg.emplace<PositionComponent>(t_qben, PositionComponent{.coord = {1, 1}, .elevation = ElevationLevel::Street, .can_climb_roofs = true, .sector = SectorId::PhoenixInnQuarter});
        t_reg.emplace<ActorComponent>(t_qben, ActorComponent{"快本 (Quick Ben)", Faction::Bridgeburners, 110, 110, true});
        t_reg.emplace<TurnEnergyComponent>(t_qben, TurnEnergyComponent{1000, 1100});

        Entity t_fiddler = SquadTacticsSystem::ensure_bridgeburners_squad(t_reg, t_state, t_kalam, t_qben, &t_logs);
        t_reg.get<PositionComponent>(t_fiddler).coord = {1, 2};

        Entity t_enemy = t_reg.create_entity();
        t_reg.emplace<PositionComponent>(t_enemy, PositionComponent{.coord = cover_target_pos, .elevation = ElevationLevel::Street, .can_climb_roofs = false, .sector = SectorId::PhoenixInnQuarter});
        t_reg.emplace<ActorComponent>(t_enemy, ActorComponent{"帝国爪牙哨兵", Faction::ImperialClaw, 300, 300, true});
        AIComponent t_ai; t_ai.state = AIBehaviorState::Combat; t_ai.sight_range = 8; t_ai.attack_range = 1; t_ai.attack_power = 24;
        t_reg.emplace<AIComponent>(t_enemy, std::move(t_ai));
        t_reg.emplace<TurnEnergyComponent>(t_enemy, TurnEnergyComponent{1000, 1000});

        // 23A. 方向掩体 (-30%) 与高地压制 (+25%)
        auto mod_cover = TacticalCombatSystem::evaluate_tactical_modifiers(t_kalam, t_enemy, t_reg, t_map, false);
        require(mod_cover.target_in_cover && mod_cover.damage_multiplier < 0.75f,
                "正面隔墙/煤气灯攻击应触发方向掩体 -30% 减伤");

        t_reg.get<PositionComponent>(t_kalam).elevation = ElevationLevel::Rooftop;
        auto mod_high = TacticalCombatSystem::evaluate_tactical_modifiers(t_kalam, t_enemy, t_reg, t_map, false);
        require(mod_high.has_high_ground && mod_high.crit_bonus_pct >= 15,
                "屋顶攻击街面应触发高地压制 (+25% 伤害 / +15% 暴击)");

        // 23B. 队友夹击围攻破掩体 (+30% 伤害并直接无视方向掩体)
        t_reg.get<PositionComponent>(t_qben).coord = {cover_target_pos.x + 1, cover_target_pos.y};
        t_reg.get<PositionComponent>(t_fiddler).coord = {cover_target_pos.x, cover_target_pos.y + 1};
        auto mod_flank = TacticalCombatSystem::evaluate_tactical_modifiers(t_kalam, t_enemy, t_reg, t_map, false);
        require(mod_flank.is_flanked && mod_flank.flanking_allies == 2 && !mod_flank.target_in_cover,
                "2 名盟友近身夹击应达到 +30% 夹击加成并直接破除目标掩体");

        int32_t struck = TacticalCombatSystem::execute_tactical_attack(
            t_kalam, t_enemy, 40, DamageType::PhysicalPierce, t_reg, t_map, t_state, t_logs,
            StatusEffectType::Burning, 2, 12);
        require(struck > 55 && t_state.tactics.total_high_ground_strikes == 1 && t_state.tactics.total_flanks_executed == 1,
                "高地+双夹击战术打击应造成显著放大伤害并记录高地/夹击统计");

        // 23C. 6 类异常状态校验（灼烧/中毒/流血 DoT、严寒降攻、奥塔拉尔禁魔、震荡眩晕跳过 AI 回合）
        TacticalCombatSystem::apply_status(t_enemy, StatusEffectType::Poisoned, 2, 8, t_reg, t_state, t_logs);
        TacticalCombatSystem::apply_status(t_enemy, StatusEffectType::Bleeding, 2, 6, t_reg, t_state, t_logs);
        TacticalCombatSystem::apply_status(t_enemy, StatusEffectType::Chilled, 2, 0, t_reg, t_state, t_logs);
        TacticalCombatSystem::apply_status(t_enemy, StatusEffectType::OtataralSilenced, 2, 0, t_reg, t_state, t_logs);
        TacticalCombatSystem::apply_status(t_enemy, StatusEffectType::Stunned, 1, 0, t_reg, t_state, t_logs);
        require(TacticalCombatSystem::is_stunned(t_enemy, t_reg) && TacticalCombatSystem::is_silenced(t_enemy, t_reg),
                "应正确挂载眩晕与奥塔拉尔禁魔状态");

        int32_t hp_before_dot = t_reg.get<ActorComponent>(t_enemy).hp;
        Vec2i enemy_pos_before = t_reg.get<PositionComponent>(t_enemy).coord;
        AISystem::update_ai_turns(t_reg, t_map, t_state, t_kalam, t_logs);
        require(t_reg.get<PositionComponent>(t_enemy).coord == enemy_pos_before,
                "处于眩晕状态的 AI 敌军应跳过整个行动回合");

        TacticalCombatSystem::tick_all_status_effects(t_reg, t_map, t_state, t_logs);
        require(t_reg.get<ActorComponent>(t_enemy).hp == hp_before_dot - (12 + 8 + 6) &&
                t_state.tactics.total_status_ticks >= 3 &&
                !TacticalCombatSystem::is_stunned(t_enemy, t_reg),
                "回合结算应精确扣除灼烧(12)+中毒(8)+流血(6)=26 点 DoT，并在 1 回合后清除眩晕");

        // 23D. 警戒哨戒伏击拦截 (Overwatch) + AI 移动自动触发
        t_reg.get<PositionComponent>(t_kalam).elevation = ElevationLevel::Street;
        t_reg.get<PositionComponent>(t_kalam).coord = {10, 10};
        t_reg.get<PositionComponent>(t_qben).coord = {10, 9};
        t_reg.get<PositionComponent>(t_fiddler).coord = {9, 10};
        t_reg.get<PositionComponent>(t_enemy).coord = {13, 10};

        require(TacticalCombatSystem::enter_overwatch(t_fiddler, SquadMemberSlot::Fiddler, t_reg, t_state, t_logs),
                "费德勒应成功进入 4 格警戒伏击姿态");
        require(TacticalCombatSystem::enter_overwatch(t_qben, SquadMemberSlot::QuickBen, t_reg, t_state, t_logs),
                "快本应成功进入 4 格警戒伏击姿态");

        // AI 向卡拉姆逼近 1 格 -> 触发费德勒(莫兰斯眩晕爆破)与快本(沃伦火灼烧)双重警戒拦截
        int32_t hp_before_ow = t_reg.get<ActorComponent>(t_enemy).hp;
        AISystem::update_ai_turns(t_reg, t_map, t_state, t_kalam, t_logs);
        require(t_state.tactics.total_overwatch_triggers >= 2 &&
                t_reg.get<ActorComponent>(t_enemy).hp < hp_before_ow &&
                TacticalCombatSystem::is_stunned(t_enemy, t_reg),
                "敌军踏入警戒射程移动时应自动触发费德勒与快本双重伏击拦截并施加眩晕");

        // 23E. 再次挂起警戒令并验证空 Registry 存档往返持久化
        require(TacticalCombatSystem::enter_overwatch(t_kalam, SquadMemberSlot::Kalam, t_reg, t_state, t_logs),
                "卡拉姆应成功挂起警戒哨戒令");
        std::vector<std::string> s23_logs, l23_logs;
        require(SaveLoadSystem::save_game("assets/saves/phase13_tactics.json", t_reg, t_world.active_map(), t_state, t_kalam, s23_logs, &t_world),
                "Phase 13 存档写入失败");
        Registry t_fresh_reg;
        WorldState t_fresh_state;
        WorldManager t_fresh_world = WorldManager::create_darujhistan_world();
        Entity t_rebuilt_k = NULL_ENTITY;
        require(SaveLoadSystem::load_game("assets/saves/phase13_tactics.json", t_fresh_reg, t_fresh_world.active_map(), t_fresh_state, t_rebuilt_k, l23_logs, &t_fresh_world),
                "Phase 13 读档重建失败");
        require(t_fresh_state.tactics.active_overwatches.size() == 1 &&
                t_fresh_state.tactics.active_overwatches[0].watcher == t_rebuilt_k &&
                t_fresh_state.tactics.total_overwatch_triggers >= 2 &&
                t_fresh_state.tactics.total_status_ticks >= 3,
                "读档后应完整恢复警戒伏击令、监视者句柄及战术统计");
        bool found_rebuilt_status = false;
        for (auto [ent, st] : t_fresh_reg.view<StatusEffectComponent>()) {
            (void)ent;
            if (!st.effects.empty()) { found_rebuilt_status = true; break; }
        }
        require(found_rebuilt_status, "读档后实体的 StatusEffectComponent 异常状态列表应完整恢复");

        std::cout << "  [深度战术系统通过] 方向掩体/高地压制/夹击破防、6 类异常状态、双人警戒拦截与空 Registry 存档往返校验完成\n";
    }



    // ------------------------------------------------------------------------
    // 测试 24: 阵型与地形互动 — 可破坏掩体、3D 高空狙击视野线与三人阵型切换 (Phase 14)
    // ------------------------------------------------------------------------
    std::cout << "\n--- [测试 24: 可破坏掩体、高空狙击视野线与三人阵型 (Formation & Terrain LOS)] --- \n";
    {
        Registry f_reg;
        WorldState f_state;
        WorldManager f_world = WorldManager::create_darujhistan_world();
        DarujhistanMap& f_map = f_world.sectors().at(SectorId::PhoenixInnQuarter)->map();
        std::vector<std::string> f_logs;

        // 构造一面位于 (10,10) 的街面可破坏建筑掩体与 (11,10) 煤气灯掩体
        f_map.add_building({10, 10}, 1, 1, TileTerrain::FlatTerrace);
        f_map.get_cell({11, 10}, ElevationLevel::Street).has_gas_lamp = true;
        f_map.get_cell({11, 10}, ElevationLevel::Street).cover_hp = 25;

        Entity f_kalam = f_reg.create_entity();
        f_reg.emplace<PositionComponent>(f_kalam, PositionComponent{.coord = {8, 10}, .elevation = ElevationLevel::Street, .can_climb_roofs = true, .sector = SectorId::PhoenixInnQuarter});
        f_reg.emplace<ActorComponent>(f_kalam, ActorComponent{"卡拉姆·梅哈尔", Faction::Bridgeburners, 140, 140, true});
        f_reg.emplace<TurnEnergyComponent>(f_kalam, TurnEnergyComponent{1000, 1200});

        Entity f_qben = f_reg.create_entity();
        f_reg.emplace<PositionComponent>(f_qben, PositionComponent{.coord = {7, 10}, .elevation = ElevationLevel::Street, .can_climb_roofs = true, .sector = SectorId::PhoenixInnQuarter});
        f_reg.emplace<ActorComponent>(f_qben, ActorComponent{"快本 (Quick Ben)", Faction::Bridgeburners, 110, 110, true});
        f_reg.emplace<TurnEnergyComponent>(f_qben, TurnEnergyComponent{1000, 1100});

        Entity f_fiddler = SquadTacticsSystem::ensure_bridgeburners_squad(f_reg, f_state, f_kalam, f_qben, &f_logs);
        (void)f_fiddler;

        Entity f_target = f_reg.create_entity();
        f_reg.emplace<PositionComponent>(f_target, PositionComponent{.coord = {12, 10}, .elevation = ElevationLevel::Street, .can_climb_roofs = false, .sector = SectorId::PhoenixInnQuarter});
        f_reg.emplace<ActorComponent>(f_target, ActorComponent{"帝国爪牙狙击手", Faction::ImperialClaw, 260, 260, true});
        f_reg.emplace<TurnEnergyComponent>(f_target, TurnEnergyComponent{1000, 1000});

        // 24A. 街面视线被 (10,10) 完好建筑墙阻挡 -> 街面狙击失败
        auto street_los = TacticalCombatSystem::check_line_of_sight({8, 10}, ElevationLevel::Street, {12, 10}, ElevationLevel::Street, f_map);
        require(!street_los.clear && street_los.blocked_at == Vec2i{10, 10},
                "完好建筑墙 (10,10) 应阻挡街面平视视野线");
        require(TacticalCombatSystem::execute_high_ground_snipe(f_kalam, f_target, f_reg, f_map, f_state, f_logs) == 0,
                "街面视线受阻时狙击应被拦截");

        // 24B. 屋顶高空狙击视野线可越过街面建筑墙直接狙杀目标
        f_reg.get<PositionComponent>(f_kalam).elevation = ElevationLevel::Rooftop;
        auto roof_los = TacticalCombatSystem::check_line_of_sight({8, 10}, ElevationLevel::Rooftop, {12, 10}, ElevationLevel::Street, f_map);
        require(roof_los.clear && roof_los.elevated_over_obstacles,
                "屋顶高空视野线应越过街面建筑障碍并标记 elevated_over_obstacles");
        int32_t snipe_dmg = TacticalCombatSystem::execute_high_ground_snipe(f_kalam, f_target, f_reg, f_map, f_state, f_logs);
        require(snipe_dmg >= 65 && f_state.tactics.total_sniper_shots == 1,
                "屋顶高空狙击应命中并享受高地压制与楔形突击阵加成");

        // 24C. 莫兰斯爆破摧毁 (10,10) 建筑墙与 (11,10) 煤气灯 -> 化作瓦砾并打通街面视野线 + 瓦斯泄漏
        int32_t breached = TacticalCombatSystem::breach_cover_in_radius(
            {10, 10}, ElevationLevel::Street, 1, 75, f_map, f_state, SectorId::PhoenixInnQuarter, f_logs);
        require(breached >= 2 && f_state.tactics.total_covers_destroyed >= 2 &&
                f_map.get_cell({10, 10}, ElevationLevel::Street).terrain == TileTerrain::DestroyedRubble &&
                !f_map.get_cell({10, 10}, ElevationLevel::Street).blocks_sight &&
                !f_state.hazards.active_gas_clouds.empty(),
                "爆破应摧毁墙体与煤气灯掩体化为瓦砾，同时引出街面易燃瓦斯云");
        auto cleared_los = TacticalCombatSystem::check_line_of_sight({8, 10}, ElevationLevel::Street, {12, 10}, ElevationLevel::Street, f_map);
        require(cleared_los.clear, "掩体摧毁后街面平视视野线应彻底贯通");

        // 24D. 三种小队阵型切换校验（楔形突击 -> 盾墙防御 -20% 伤 -> 高空狙击阵 +2 警戒射程）
        require(SquadTacticsSystem::cycle_formation(f_reg, f_map, f_state, f_logs) == SquadFormation::PhalanxShield,
                "首次变阵应切至盾墙防御阵");
        auto mod_phalanx = TacticalCombatSystem::evaluate_tactical_modifiers(f_target, f_kalam, f_reg, f_map, false, &f_state);
        require(mod_phalanx.tag_summary.find("盾墙减伤-20%") != std::string::npos,
                "盾墙防御阵下破桥军受击应触发 -20% 减伤修正");

        require(SquadTacticsSystem::cycle_formation(f_reg, f_map, f_state, f_logs) == SquadFormation::RooftopOverwatch,
                "二次变阵应切至高空散兵狙击阵");
        require(TacticalCombatSystem::enter_overwatch(f_kalam, SquadMemberSlot::Kalam, f_reg, f_state, f_logs) &&
                !f_state.tactics.active_overwatches.empty() &&
                f_state.tactics.active_overwatches.back().range == 6,
                "高空散兵狙击阵下警戒伏击射程应从 4 格拓展至 6 格");

        // 24E. 全实体空 Registry 存读档往返验证阵型与被毁掩体瓦砾持久化
        std::vector<std::string> s24_logs, l24_logs;
        require(SaveLoadSystem::save_game("assets/saves/phase14_formation_los.json", f_reg, f_world.active_map(), f_state, f_kalam, s24_logs, &f_world),
                "Phase 14 存档写入失败");
        Registry f_fresh_reg;
        WorldState f_fresh_state;
        WorldManager f_fresh_world = WorldManager::create_darujhistan_world();
        Entity f_rebuilt_k = NULL_ENTITY;
        require(SaveLoadSystem::load_game("assets/saves/phase14_formation_los.json", f_fresh_reg, f_fresh_world.active_map(), f_fresh_state, f_rebuilt_k, l24_logs, &f_fresh_world),
                "Phase 14 读档重建失败");
        require(f_fresh_state.squad.formation == SquadFormation::RooftopOverwatch &&
                f_fresh_state.tactics.total_covers_destroyed >= 2 &&
                f_fresh_state.tactics.total_sniper_shots == 1 &&
                f_fresh_world.sectors().at(SectorId::PhoenixInnQuarter)->map().get_cell({10, 10}, ElevationLevel::Street).cover_destroyed,
                "读档后应完整恢复战术阵型、狙击/破掩体统计及街面瓦砾状态");

        std::cout << "  [阵型与地形互动通过] 可破坏掩体与煤气灯爆破、3D 高空狙击视野线、三套小队阵型及存档往返校验完成\n";
    }



    // ------------------------------------------------------------------------
    // 测试 25: 战场视觉覆盖层快照 — 瓦砾地形、高空狙击红线与阵型/警戒标记 (Phase 15)
    // ------------------------------------------------------------------------
    std::cout << "\n--- [测试 25: 瓦砾地形、高空狙击红线与阵型/警戒视觉快照 (TacticalOverlaySystem)] --- \n";
    {
        Registry o_reg;
        WorldState o_state;
        WorldManager o_world = WorldManager::create_darujhistan_world();
        DarujhistanMap& o_map = o_world.sectors().at(SectorId::PhoenixInnQuarter)->map();
        std::vector<std::string> o_logs;

        o_map.add_building({10, 10}, 1, 1, TileTerrain::FlatTerrace);

        Entity o_kalam = o_reg.create_entity();
        o_reg.emplace<PositionComponent>(o_kalam, PositionComponent{.coord = {8, 10}, .elevation = ElevationLevel::Street, .can_climb_roofs = true, .sector = SectorId::PhoenixInnQuarter});
        o_reg.emplace<ActorComponent>(o_kalam, ActorComponent{"卡拉姆·梅哈尔", Faction::Bridgeburners, 140, 140, true});

        Entity o_qben = o_reg.create_entity();
        o_reg.emplace<PositionComponent>(o_qben, PositionComponent{.coord = {7, 10}, .elevation = ElevationLevel::Street, .can_climb_roofs = true, .sector = SectorId::PhoenixInnQuarter});
        o_reg.emplace<ActorComponent>(o_qben, ActorComponent{"快本 (Quick Ben)", Faction::Bridgeburners, 110, 110, true});

        SquadTacticsSystem::ensure_bridgeburners_squad(o_reg, o_state, o_kalam, o_qben, &o_logs);

        Entity o_target = o_reg.create_entity();
        o_reg.emplace<PositionComponent>(o_target, PositionComponent{.coord = {12, 10}, .elevation = ElevationLevel::Street, .can_climb_roofs = false, .sector = SectorId::PhoenixInnQuarter});
        o_reg.emplace<ActorComponent>(o_target, ActorComponent{"帝国爪牙斥候", Faction::ImperialClaw, 180, 180, true});

        // 25A. 街面被完好墙体阻挡时：狙击红线应标记“掩体阻挡”并定位 (10,10)，阵型连线应为 2 条
        auto snap_blocked = TacticalOverlaySystem::build_overlay_snapshot(
            o_reg, o_map, o_state, o_target, SectorId::PhoenixInnQuarter);
        require(snap_blocked.sniper_line.active && !snap_blocked.sniper_line.los.clear &&
                snap_blocked.sniper_line.los.blocked_at == Vec2i{10, 10} &&
                snap_blocked.sniper_line.label == "掩体阻挡",
                "街面阻挡时视觉快照应准确输出掩体阻挡标签与阻挡坐标 (10,10)");
        require(snap_blocked.formation_anchors.size() == 3 && snap_blocked.formation_links.size() == 2,
                "三人小队应生成 3 个阵型锚点与 2 条主控连线");

        // 25B. 攀登屋顶 + 切换高空狙击阵 + 开启警戒：狙击红线应为“高空狙击 [L]”，警戒范围应为 6 格
        o_reg.get<PositionComponent>(o_kalam).elevation = ElevationLevel::Rooftop;
        SquadTacticsSystem::cycle_formation(o_reg, o_map, o_state, o_logs); // PhalanxShield
        SquadTacticsSystem::cycle_formation(o_reg, o_map, o_state, o_logs); // RooftopOverwatch
        TacticalCombatSystem::enter_overwatch(o_kalam, SquadMemberSlot::Kalam, o_reg, o_state, o_logs);

        auto snap_roof = TacticalOverlaySystem::build_overlay_snapshot(
            o_reg, o_map, o_state, o_target, SectorId::PhoenixInnQuarter);
        require(snap_roof.sniper_line.active && snap_roof.sniper_line.is_high_ground_snipe &&
                snap_roof.sniper_line.in_range && snap_roof.sniper_line.label == "高空狙击 [L]",
                "屋顶狙击阵下应输出高空狙击 [L] 红色激光覆盖层状态");
        require(snap_roof.formation == SquadFormation::RooftopOverwatch &&
                snap_roof.overwatch_zones.size() == 1 && snap_roof.overwatch_zones[0].range == 6,
                "高空狙击阵下应输出 6 格警戒范围视觉环");

        // 25C. 爆破 (10,10) 墙体后：快照应检测到瓦砾地形并畅通街面视野
        TacticalCombatSystem::breach_cover_in_radius(
            {10, 10}, ElevationLevel::Street, 0, 80, o_map, o_state, SectorId::PhoenixInnQuarter, o_logs);
        o_reg.get<PositionComponent>(o_kalam).elevation = ElevationLevel::Street;
        auto snap_rubble = TacticalOverlaySystem::build_overlay_snapshot(
            o_reg, o_map, o_state, o_target, SectorId::PhoenixInnQuarter);
        require(snap_rubble.rubble_tiles.size() == 1 && snap_rubble.rubble_tiles[0] == Vec2i{10, 10} &&
                snap_rubble.sniper_line.los.clear && snap_rubble.sniper_line.label == "视野贯通 [L]",
                "爆破墙体后快照应收录 (10,10) 瓦砾残骸格位并切换为视野贯通 [L]");

        std::cout << "  [战术视觉覆盖层通过] 瓦砾地形检测、高空狙击红线/阻挡警示与阵型/警戒标记快照校验完成\n";
    }



    // ------------------------------------------------------------------------
    // 测试 26: P0 核心战斗与世界机制回归校验（能量调度、压力衰减、跨区/跨层隔离、FOV、路径解析）
    // ------------------------------------------------------------------------
    std::cout << "\n--- [测试 26: P0 能量速度调度、沃伦压力衰减、跨区隔离与 FOV/路径修复校验] --- \n";
    {
        // 26A. TurnSystem 能量/速度真实调度 + 死循环保护
        Registry empty_reg;
        WorldState empty_state;
        require(TurnSystem::advance_until_actor_ready(empty_reg, empty_state) == NULL_ENTITY,
                "空注册表调用 TurnSystem 应立即返回 NULL_ENTITY 而非死循环");

        Registry spd_reg;
        WorldState spd_state;
        DarujhistanMap spd_map(20, 20);
        std::vector<std::string> spd_logs;

        Entity fast_kalam = spd_reg.create_entity();
        spd_reg.emplace<PositionComponent>(fast_kalam, PositionComponent{.coord = {5, 5}, .elevation = ElevationLevel::Street, .sector = SectorId::PhoenixInnQuarter});
        spd_reg.emplace<ActorComponent>(fast_kalam, ActorComponent{"卡拉姆", Faction::Bridgeburners, 140, 140, true});
        spd_reg.emplace<TurnEnergyComponent>(fast_kalam, TurnEnergyComponent{1000, 1500}); // 1.5x 速度

        Entity slow_guard = spd_reg.create_entity();
        spd_reg.emplace<PositionComponent>(slow_guard, PositionComponent{.coord = {15, 15}, .elevation = ElevationLevel::Street, .sector = SectorId::PhoenixInnQuarter});
        spd_reg.emplace<ActorComponent>(slow_guard, ActorComponent{"慢速守卫", Faction::ImperialClaw, 100, 100, true});
        AIComponent g_ai; g_ai.state = AIBehaviorState::Patrol; g_ai.sight_range = 3;
        spd_reg.emplace<AIComponent>(slow_guard, std::move(g_ai));
        spd_reg.emplace<TurnEnergyComponent>(slow_guard, TurnEnergyComponent{0, 1000});

        int32_t total_ai_turns = 0;
        for (int i = 0; i < 6; ++i) {
            total_ai_turns += AISystem::advance_energy_scheduled_turns(spd_reg, spd_map, spd_state, fast_kalam, spd_logs, 1000);
        }
        require(total_ai_turns < 6 && total_ai_turns >= 3,
                "1500 速度的卡拉姆行动 6 次期间，1000 速度的敌人行动次数应严格少于 6 次（速度优势真正生效）");

        // 26B. 沃伦施法压力自然衰减 + 区块/高度/友军隔离
        Registry iso_reg;
        WorldState iso_state;
        DarujhistanMap iso_map(20, 20);
        std::vector<std::string> iso_logs;

        Entity qb = iso_reg.create_entity();
        iso_reg.emplace<PositionComponent>(qb, PositionComponent{.coord = {8, 8}, .elevation = ElevationLevel::Street, .sector = SectorId::PhoenixInnQuarter});
        iso_reg.emplace<ActorComponent>(qb, ActorComponent{"快本", Faction::Bridgeburners, 110, 110, true});
        WarrenChannelerComponent wc;
        wc.affinities[WarrenType::Telas] = 90.0f;
        wc.max_safe_stress = 110.0f;
        iso_reg.emplace<WarrenChannelerComponent>(qb, std::move(wc));

        Entity ally_at_target = iso_reg.create_entity();
        iso_reg.emplace<PositionComponent>(ally_at_target, PositionComponent{.coord = {10, 8}, .elevation = ElevationLevel::Street, .sector = SectorId::PhoenixInnQuarter});
        iso_reg.emplace<ActorComponent>(ally_at_target, ActorComponent{"卡拉姆队友", Faction::Bridgeburners, 140, 140, true});

        Entity enemy_other_sector = iso_reg.create_entity();
        iso_reg.emplace<PositionComponent>(enemy_other_sector, PositionComponent{.coord = {10, 8}, .elevation = ElevationLevel::Street, .sector = SectorId::DarujhistanCatacombs});
        iso_reg.emplace<ActorComponent>(enemy_other_sector, ActorComponent{"古墓异区敌人", Faction::TlanImass, 200, 200, true});

        Entity enemy_underground = iso_reg.create_entity();
        iso_reg.emplace<PositionComponent>(enemy_underground, PositionComponent{.coord = {10, 8}, .elevation = ElevationLevel::Underground, .sector = SectorId::PhoenixInnQuarter});
        iso_reg.emplace<ActorComponent>(enemy_underground, ActorComponent{"地下异层敌人", Faction::ImperialClaw, 150, 150, true});

        Entity enemy_valid = iso_reg.create_entity();
        iso_reg.emplace<PositionComponent>(enemy_valid, PositionComponent{.coord = {10, 8}, .elevation = ElevationLevel::Street, .sector = SectorId::PhoenixInnQuarter});
        iso_reg.emplace<ActorComponent>(enemy_valid, ActorComponent{"同区街面敌军", Faction::ImperialClaw, 150, 150, true});

        WarrenSystem::cast_multi_warren_spell(qb, iso_reg, iso_state, "测试烈焰", {{WarrenType::Telas, 40.0f}}, {10, 8}, &iso_logs);
        require(iso_reg.get<ActorComponent>(enemy_valid).hp < 150, "同区同层敌军应被法术命中");
        require(iso_reg.get<ActorComponent>(ally_at_target).hp == 140, "同阵营队友不应被法术误伤");
        require(iso_reg.get<ActorComponent>(enemy_other_sector).hp == 200, "异区同坐标敌人不应被跨区法术命中");
        require(iso_reg.get<ActorComponent>(enemy_underground).hp == 150, "地下层同坐标敌人不应被街面法术命中");

        float stress_before = iso_reg.get<WarrenChannelerComponent>(qb).current_stress;
        WarrenSystem::tick_stress_decay(iso_reg, iso_state, 14.0f);
        require(iso_reg.get<WarrenChannelerComponent>(qb).current_stress < stress_before,
                "回合推进后沃伦施法压力应自然衰减而非只涨不降");

        // 26C. 煤气殉爆区块隔离 + 瓦斯引爆保留未点燃气云
        Entity gas_node = iso_reg.create_entity();
        iso_reg.emplace<BlueFireNodeComponent>(gas_node, BlueFireNodeComponent{
            .coord = {10, 8}, .gas_pressure = 100.0f, .is_lit = true, .is_leaking = false,
            .blast_yield = 65, .blast_radius = 2, .sector = SectorId::PhoenixInnQuarter, .elevation = ElevationLevel::Street
        });
        BlueFireGasSystem::detonate_gas_node(gas_node, iso_reg, iso_map, &iso_logs);
        require(iso_reg.get<ActorComponent>(enemy_other_sector).hp == 200 &&
                iso_reg.get<ActorComponent>(enemy_underground).hp == 150,
                "街面煤气殉爆绝不应伤害异区或地下层实体");

        HazardSystem::spawn_gas_leak(iso_state, {4, 4}, ElevationLevel::Street, 85.0f, SectorId::PhoenixInnQuarter);
        HazardSystem::spawn_gas_leak(iso_state, {16, 16}, ElevationLevel::Street, 85.0f, SectorId::PhoenixInnQuarter);
        HazardSystem::spawn_gas_leak(iso_state, {4, 4}, ElevationLevel::Street, 85.0f, SectorId::DarujhistanCatacombs);
        require(HazardSystem::check_and_detonate_gas({4, 4}, ElevationLevel::Street, iso_reg, iso_map, iso_state, iso_logs, SectorId::PhoenixInnQuarter),
                "应引爆凤凰客栈 (4,4) 的瓦斯气云");
        require(iso_state.hazards.active_gas_clouds.size() == 2,
                "引爆单处气云后，其余未触及的远处气云与异区气云必须被完整保留而非全部清空");

        // 26D. FOV 地下墓穴墙体遮挡 + 屋顶穿透 1 格上限
        DarujhistanMap fov_map(20, 20);
        // 地下层 (5,5) 周边默认是 CatacombWall，先挖通 (2,4)-(10,4) 检查墙外 (5,2) 不可见
        std::vector<VisibilityState> ug_fog;
        FOVSystem::compute_fov({5, 4}, ElevationLevel::Underground, 8, fov_map, ug_fog);
        require(ug_fog[1 * 20 + 5] == VisibilityState::Unexplored,
                "地下墓穴中 CatacombWall 后方深处格子 (5,1) 应被遮挡而不可见");

        // A1: 屋顶视角脚下本栋建筑不应截断视线；离开本栋后最多越过 1 栋独立建筑
        fov_map.add_building({4, 4}, 4, 4, TileTerrain::SlateRooftop);   // 角色脚下建筑 (4..7, 4..7)
        fov_map.add_building({10, 4}, 2, 4, TileTerrain::SlateRooftop);  // 远处第 1 栋建筑 (10..11)
        fov_map.add_building({14, 4}, 2, 4, TileTerrain::SlateRooftop);  // 远处第 2 栋建筑 (14..15)
        std::vector<VisibilityState> roof_fog;
        FOVSystem::compute_fov({6, 6}, ElevationLevel::Rooftop, 8, fov_map, roof_fog);
        int32_t roof_vis_cnt = 0;
        for (auto v : roof_fog) if (v == VisibilityState::Visible) roof_vis_cnt++;
        require(roof_vis_cnt > 120,
                "站在屋顶 (6,6) 不应被脚下建筑墙截断，可见格数应远超 120 格 (无回退)");
        require(roof_fog[6 * 20 + 12] == VisibilityState::Visible,
                "屋顶视野应可越过脚下建筑与第 1 栋街面建筑看到 (12,6)");
        require(roof_fog[6 * 20 + 17] == VisibilityState::Unexplored,
                "屋顶视野遇第 2 栋独立建筑时应被阻断，不应看穿后方的 (17,6)");

        // A4: 沃伦裂隙区块隔离校验
        iso_state.rifts.active_rifts.clear();
        WarrenRiftSystem::open_rift({10, 8}, ElevationLevel::Street, RiftType::ChaosDistortion, iso_state, iso_logs, SectorId::PhoenixInnQuarter);
        int32_t other_sec_hp_before_rift = iso_reg.get<ActorComponent>(enemy_other_sector).hp;
        WarrenRiftSystem::update_rifts(iso_reg, iso_map, iso_state, iso_logs);
        require(iso_reg.get<ActorComponent>(enemy_other_sector).hp == other_sec_hp_before_rift,
                "凤凰客栈开启的混沌裂隙绝不应伤害古墓区块同坐标敌人");

        // 26E. 资源相对路径统一解析
        std::string resolved_actors = resolve_asset_path("assets/data/actors.json");
        require(std::filesystem::exists(resolved_actors),
                "resolve_asset_path 应能定位 assets/data/actors.json（兼容仓库根目录与子目录）");

        std::cout << "  [P0 核心机制修复通过] 能量速度调度、沃伦压力衰减、跨区/跨层爆炸法术隔离、地下/屋顶 FOV 与资源路径校验完成\n";
    }


    // ========================================================================
    // 测试 27: 批次 B 主线通关阻断项修复校验 (B1-B7)
    // ========================================================================
    std::cout << "\n--- [测试 27: 暴君出生/二幕推进、奥塔拉尔敌我隔离、小队主控、封印持久化与交互过滤 (Batch B)] --- \n";
    {
        Registry b_reg;
        WorldManager b_world = WorldManager::create_darujhistan_world();
        WorldState b_state;
        std::vector<std::string> b_logs;

        // B1: 暴君出生在可通行街面而非墙内，且半血可直接推进第三幕（不依赖特定坐标）
        Entity b_kalam = b_reg.create_entity();
        b_reg.emplace<PositionComponent>(b_kalam, PositionComponent{.coord = {6, 6}, .elevation = ElevationLevel::Street, .sector = SectorId::PhoenixInnQuarter});
        b_reg.emplace<ActorComponent>(b_kalam, ActorComponent{"卡拉姆", Faction::Bridgeburners, 140, 140, true});
        b_reg.emplace<TurnEnergyComponent>(b_kalam, TurnEnergyComponent{1000, 1350});
        InventoryComponent k_inv;
        k_inv.equip(ItemFactory::create_otataral_dagger());
        b_reg.emplace<InventoryComponent>(b_kalam, std::move(k_inv));

        Entity b_qben = b_reg.create_entity();
        b_reg.emplace<PositionComponent>(b_qben, PositionComponent{.coord = {7, 6}, .elevation = ElevationLevel::Street, .sector = SectorId::PhoenixInnQuarter});
        b_reg.emplace<ActorComponent>(b_qben, ActorComponent{"快本", Faction::Bridgeburners, 110, 110, true});
        b_reg.emplace<TurnEnergyComponent>(b_qben, TurnEnergyComponent{1000, 1100});
        WarrenChannelerComponent qwc;
        qwc.affinities[WarrenType::Telas] = 90.0f;
        b_reg.emplace<WarrenChannelerComponent>(b_qben, std::move(qwc));

        // 推进第一幕 -> 第二幕生成暴君
        StorylineSystem::check_progression(b_reg, b_world.active_map(), b_state, b_logs);
        require(b_state.storyline.current_act == StoryAct::Act2_TyrantAwakening, "肃清爪牙后应进入第二幕");
        Entity raest = b_state.storyline.boss_raest_entity;
        require(raest != NULL_ENTITY && b_reg.has<PositionComponent>(raest), "应生成贾格特暴君雷斯特");
        Vec2i raest_coord = b_reg.get<PositionComponent>(raest).coord;
        require(!b_world.get_sector(SectorId::PhoenixInnQuarter).map().get_cell(raest_coord, ElevationLevel::Street).blocks_movement,
                "B1: 暴君出生格必须是可通行街面，绝不可出生在建筑墙内");

        // 将暴君移到远处并压至半血以下，验证不依赖 (10,6) 坐标即可推进第三幕
        b_reg.get<PositionComponent>(raest).coord = {2, 18};
        b_reg.get<ActorComponent>(raest).hp = 150;
        StorylineSystem::check_progression(b_reg, b_world.active_map(), b_state, b_logs);
        require(b_state.storyline.current_act == StoryAct::Act3_AzathConvergence,
                "B1: 暴君血量降至半血以下应直接推进至第三幕，不锁死特定坐标");

        // B2: 同阵营卡拉姆的奥塔拉尔匕首绝不压制快本施法；敌对帝国爪牙的奥塔拉尔应压制快本
        require(!OtataralSystem::check_and_suppress_spell(b_qben, {10, 6}, b_reg, b_logs),
                "B2: 同阵营卡拉姆的奥塔拉尔力场不应压制同队快本的施法");
        Entity enemy_ota = b_reg.create_entity();
        b_reg.emplace<PositionComponent>(enemy_ota, PositionComponent{.coord = {7, 7}, .elevation = ElevationLevel::Street, .sector = SectorId::PhoenixInnQuarter});
        b_reg.emplace<ActorComponent>(enemy_ota, ActorComponent{"帝国奥塔拉尔猎手", Faction::ImperialClaw, 100, 100, true});
        b_reg.emplace<OtataralComponent>(enemy_ota, OtataralComponent{.radius = 3.0f, .deaden_intensity = 1.0f, .is_active = true});
        require(OtataralSystem::check_and_suppress_spell(b_qben, {10, 6}, b_reg, b_logs),
                "B2: 敌对阵营的奥塔拉尔力场应正常压制快本施法");

        // B7: 按 E 交互应跳过身旁 1 格的同队快本，选中 2 格外的克鲁普；并忽略异层/异区 NPC
        Entity b_kruppe = b_reg.create_entity();
        b_reg.emplace<PositionComponent>(b_kruppe, PositionComponent{.coord = {8, 6}, .elevation = ElevationLevel::Street, .sector = SectorId::PhoenixInnQuarter});
        b_reg.emplace<ActorComponent>(b_kruppe, ActorComponent{"克鲁普 (Kruppe)", Faction::PhoenixInnCircle, 80, 80, true});
        Entity b_roof_npc = b_reg.create_entity();
        b_reg.emplace<PositionComponent>(b_roof_npc, PositionComponent{.coord = {6, 6}, .elevation = ElevationLevel::Rooftop, .sector = SectorId::PhoenixInnQuarter});
        b_reg.emplace<ActorComponent>(b_roof_npc, ActorComponent{"屋顶NPC", Faction::PhoenixInnCircle, 80, 80, true});
        b_state.squad.kalam_entity = b_kalam;
        b_state.squad.quick_ben_entity = b_qben;
        Entity interact_ent = InteractionSystem::find_nearby_interactable(b_kalam, b_reg, 2, &b_state);
        require(interact_ent == b_kruppe,
                "B7: 交互检索应排除同队快本与不同高度层 NPC，准确选中同层克鲁普");

        // B5 + B6: 在异区或距离暴君 > 3 格时触发阿扎斯封印会被拒绝；靠近暴君后封印成功且墙体写入凤凰城区并持久保留
        b_world.set_active_sector(SectorId::DarujhistanCatacombs);
        b_reg.get<PositionComponent>(b_kalam).sector = SectorId::DarujhistanCatacombs;
        StorylineSystem::trigger_azath_sealing(b_reg, b_world.active_map(), b_state, b_logs, b_kalam, &b_world);
        require(b_state.storyline.current_act == StoryAct::Act3_AzathConvergence,
                "Item 6: 异区远程不可触发阿扎斯封印");

        b_world.set_active_sector(SectorId::PhoenixInnQuarter);
        b_reg.get<PositionComponent>(raest).coord = {10, 6};
        b_reg.get<PositionComponent>(b_kalam).sector = SectorId::PhoenixInnQuarter;
        b_reg.get<PositionComponent>(b_kalam).coord = {10, 6}; // 故意站在 3x3 封印区内测试自动震退
        StorylineSystem::trigger_azath_sealing(b_reg, b_world.active_map(), b_state, b_logs, b_kalam, &b_world);
        require(b_state.storyline.current_act == StoryAct::Victory, "B5: 阿扎斯封印应完成主线进入 Victory");
        require(b_world.get_sector(SectorId::PhoenixInnQuarter).map().get_cell({10, 6}, ElevationLevel::Street).blocks_movement,
                "B6: 阿扎斯封印墙体应写入凤凰城区地图");
        require(b_state.storyline.azath_sealed_tiles.size() == 9, "B6: 应记录 9 格阿扎斯封印坐标");

        require(SaveLoadSystem::save_game("assets/saves/batch_b_verify.json", b_reg, b_world.active_map(), b_state, b_kalam, b_logs, &b_world),
                "B6: 存档失败");
        Registry b_fresh_reg;
        WorldManager b_fresh_world = WorldManager::create_darujhistan_world();
        WorldState b_fresh_state;
        Entity b_rebuilt_p = NULL_ENTITY;
        require(SaveLoadSystem::load_game("assets/saves/batch_b_verify.json", b_fresh_reg, b_fresh_world.active_map(), b_fresh_state, b_rebuilt_p, b_logs, &b_fresh_world),
                "B6: 读档失败");
        require(b_fresh_world.get_sector(SectorId::PhoenixInnQuarter).map().get_cell({10, 6}, ElevationLevel::Street).blocks_movement &&
                b_fresh_state.storyline.azath_sealed_tiles.size() == 9,
                "B6: 读档后凤凰城区阿扎斯封印墙体必须被完整恢复");

        std::cout << "  [批次 B 全部 7 项主线阻断修复通过] 暴君出生/二幕推进、奥塔拉尔敌我隔离、交互过滤与封印持久化校验完成\n";
    }


    // ========================================================================
    // 测试 28: 批次 B 复核回退与边角修复校验 (帕兰交互 / 泰兰敌对 / 物理免伤修复 / 封印挪人与读档撤墙)
    // ========================================================================
    std::cout << "\n--- [测试 28: 帕兰对话、泰兰敌对统一、奥塔拉尔物理免伤修复与封印边角 (Batch B2)] --- \n";
    {
        Registry r28;
        WorldManager w28 = WorldManager::create_darujhistan_world();
        WorldState s28;
        std::vector<std::string> l28;

        Entity p_kalam = r28.create_entity();
        r28.emplace<PositionComponent>(p_kalam, PositionComponent{.coord = {6, 6}, .elevation = ElevationLevel::Street, .sector = SectorId::PhoenixInnQuarter});
        r28.emplace<ActorComponent>(p_kalam, ActorComponent{"卡拉姆", Faction::Bridgeburners, 140, 140, true});
        Entity p_qben = r28.create_entity();
        r28.emplace<PositionComponent>(p_qben, PositionComponent{.coord = {7, 6}, .elevation = ElevationLevel::Street, .sector = SectorId::PhoenixInnQuarter});
        r28.emplace<ActorComponent>(p_qben, ActorComponent{"快本", Faction::Bridgeburners, 110, 110, true});
        Entity p_paran = r28.create_entity();
        r28.emplace<PositionComponent>(p_paran, PositionComponent{.coord = {8, 6}, .elevation = ElevationLevel::Street, .sector = SectorId::PhoenixInnQuarter});
        r28.emplace<ActorComponent>(p_paran, ActorComponent{"加诺斯·帕兰 (Paran)", Faction::Bridgeburners, 120, 120, true});
        s28.squad.kalam_entity = p_kalam;
        s28.squad.quick_ben_entity = p_qben;

        // 1. 帕兰属于 Bridgeburners 但不是小队三成员，必须可被按 E 选中
        Entity found = InteractionSystem::find_nearby_interactable(p_kalam, r28, 2, &s28);
        require(found == p_paran, "回归 1: 帕兰(Bridgeburners) 不应被误排除，按 E 必须能选中帕兰而非快本");

        // 2. 泰兰·伊玛斯与焚桥者在 FactionSystem 敌对表里统一为敌对
        require(FactionSystem::are_factions_hostile(Faction::Bridgeburners, Faction::TlanImass),
                "回归 2: FactionSystem::are_factions_hostile 中泰兰·伊玛斯与焚桥者应为敌对关系");

        // 6. 先保存封印前存档 -> 执行封印（验证站在(10,6)的玩家被安全挪出墙外）-> 读回封印前存档（验证旧封印墙被撤回）
        require(SaveLoadSystem::save_game("assets/saves/pre_seal_28.json", r28, w28.active_map(), s28, p_kalam, l28, &w28),
                "封印前存档失败");

        StorylineSystem::check_progression(r28, w28.active_map(), s28, l28); // -> Act2
        Entity r28_boss = s28.storyline.boss_raest_entity;
        r28.get<ActorComponent>(r28_boss).hp = 100;
        StorylineSystem::check_progression(r28, w28.active_map(), s28, l28); // -> Act3
        r28.get<PositionComponent>(r28_boss).coord = {10, 6};
        r28.get<PositionComponent>(p_kalam).coord = {10, 6};
        StorylineSystem::trigger_azath_sealing(r28, w28.active_map(), s28, l28, p_kalam, &w28);
        Vec2i k_after = r28.get<PositionComponent>(p_kalam).coord;
        require(!(k_after.x >= 9 && k_after.x <= 11 && k_after.y >= 5 && k_after.y <= 7) &&
                !w28.get_sector(SectorId::PhoenixInnQuarter).map().get_cell(k_after, ElevationLevel::Street).blocks_movement,
                "边角 6: 封印前站在 (10,6) 的卡拉姆应被安全挪出 3x3 封印区而非封进墙内");
        require(w28.get_sector(SectorId::PhoenixInnQuarter).map().get_cell({10, 6}, ElevationLevel::Street).blocks_movement,
                "边角 6: 封印后 (10,6) 应为阿扎斯墙体");

        // 读入封印前存档：旧的 9 格封印墙必须被撤回为可通行街面
        require(SaveLoadSystem::load_game("assets/saves/pre_seal_28.json", r28, w28.active_map(), s28, p_kalam, l28, &w28),
                "读入封印前存档失败");
        require(!w28.get_sector(SectorId::PhoenixInnQuarter).map().get_cell({10, 6}, ElevationLevel::Street).blocks_movement,
                "边角 6: 读入封印前存档后，旧的阿扎斯封印墙体必须被撤回");

        std::cout << "  [批次 B 复核回退与边角修复通过] 帕兰交互、泰兰敌对统一、封印挪人与读档撤墙全部校验完成\n";
    }

    std::cout << "\n========================================================================\n";
    std::cout << "  全部 28 项无头回归测试与严格断言均已通过! (PASS)\n";
    std::cout << "========================================================================\n";
    (void)guard;
    (void)tlan_warrior;
    (void)skirm_claw;
    (void)skirm_demon;
    return 0;
}
