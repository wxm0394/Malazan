#pragma once
#include "Core/ECS.hpp"
#include "Core/Types.hpp"
#include "Core/WorldState.hpp"
#include "Core/DataLoader.hpp"
#include "Components/Components.hpp"
#include "Components/InventoryComponent.hpp"
#include "World/WorldSector.hpp"
#include "World/HazardSystem.hpp"

namespace Malazan {

struct BootstrapEntities {
    Entity gas_lamp{NULL_ENTITY};
    Entity kalam{NULL_ENTITY};
    Entity quick_ben{NULL_ENTITY};
    Entity claw_agent{NULL_ENTITY};
    Entity kruppe{NULL_ENTITY};
    Entity crokus{NULL_ENTITY};
    Entity rake{NULL_ENTITY};
    Entity guard{NULL_ENTITY};
    Entity tlan_warrior{NULL_ENTITY};
};

// 正式游戏与端到端测试共用的唯一开局初始化入口，杜绝测试开局与实机开局偏离
class GameBootstrap {
public:
    static BootstrapEntities new_game(Registry& reg, WorldManager& world, WorldState& state) {
        (void)world;
        BootstrapEntities out;

        // 部署达鲁基斯坦蓝火路灯
        out.gas_lamp = reg.create_entity();
        reg.emplace<BlueFireNodeComponent>(out.gas_lamp, BlueFireNodeComponent{
            .coord = {10, 6},
            .gas_pressure = 100.0f,
            .is_lit = true,
            .is_leaking = true,
            .blast_yield = 75,
            .blast_radius = 3,
            .sector = SectorId::PhoenixInnQuarter,
            .elevation = ElevationLevel::Street
        });

        // 部署地下墓穴高压易爆瓦斯气云 (HazardSystem)
        HazardSystem::spawn_gas_leak(state, {10, 10}, ElevationLevel::Underground, 85.0f, SectorId::DarujhistanCatacombs);

        // 数据驱动核心角色实体生成
        out.kalam = DataLoader::spawn_actor_from_json(
            reg, "assets/data/actors.json", "kalam_mekhar", {6, 6}, ElevationLevel::Rooftop
        );
        out.quick_ben = DataLoader::spawn_actor_from_json(
            reg, "assets/data/actors.json", "quick_ben", {5, 5}, ElevationLevel::Rooftop
        );
        state.squad.kalam_entity = out.kalam;
        state.squad.quick_ben_entity = out.quick_ben;

        out.claw_agent = DataLoader::spawn_actor_from_json(
            reg, "assets/data/actors.json", "claw_assassin", {10, 6}, ElevationLevel::Street
        );

        // 达鲁基斯坦沙盒 NPC 生态
        out.kruppe = DataLoader::spawn_actor_from_json(
            reg, "assets/data/actors.json", "kruppe", {5, 5}, ElevationLevel::Street
        );
        out.crokus = DataLoader::spawn_actor_from_json(
            reg, "assets/data/actors.json", "crokus", {7, 6}, ElevationLevel::Rooftop
        );
        out.rake = DataLoader::spawn_actor_from_json(
            reg, "assets/data/actors.json", "anomander_rake", {14, 4}, ElevationLevel::Rooftop
        );
        out.guard = DataLoader::spawn_actor_from_json(
            reg, "assets/data/actors.json", "city_watch_guard", {2, 4}, ElevationLevel::Street
        );

        // 地下墓穴远古守望者 泰兰·伊玛斯 白骨战将
        out.tlan_warrior = DataLoader::spawn_actor_from_json(
            reg, "assets/data/actors.json", "tlan_imass_warrior", {10, 8}, ElevationLevel::Underground
        );
        if (reg.has<PositionComponent>(out.tlan_warrior)) {
            reg.get<PositionComponent>(out.tlan_warrior).sector = SectorId::DarujhistanCatacombs;
        }
        if (!reg.has<InventoryComponent>(out.tlan_warrior)) {
            reg.emplace<InventoryComponent>(out.tlan_warrior);
        }
        reg.get<InventoryComponent>(out.tlan_warrior).equip(ItemFactory::create_tlan_flint_sword());

        // 卡拉姆初始炼金材料配给（与主程序完全一致，不额外塞装备或多余卡瑟）
        if (reg.has<InventoryComponent>(out.kalam)) {
            auto& inv = reg.get<InventoryComponent>(out.kalam);
            inv.backpack.push_back(ItemFactory::create_moranth_chitin_casing(6));
            inv.backpack.push_back(ItemFactory::create_sulfur_crystal(6));
            inv.backpack.push_back(ItemFactory::create_blue_fire_residue(6));
            inv.backpack.push_back(ItemFactory::create_quick_alchemical_fuse(4));
        }

        return out;
    }
};

} // namespace Malazan
