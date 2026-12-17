#pragma once
#include "Core/ECS.hpp"
#include "Core/Types.hpp"
#include "Components/Components.hpp"
#include "Render/ScreenEffects.hpp"
#include "World/DarujhistanMap.hpp"
#include "World/TiledMapLoader.hpp"

#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace Malazan {

struct SectorPortal {
    Vec2i trigger_pos;
    ElevationLevel trigger_elev{ElevationLevel::Street};
    SectorId dest_sector{SectorId::PhoenixInnQuarter};
    Vec2i dest_pos{0, 0};
    ElevationLevel dest_elev{ElevationLevel::Street};
    std::string portal_name;
};

class WorldSector {
public:
    WorldSector(SectorId id, std::string name, std::string description, int32_t width = 20, int32_t height = 20)
        : m_id(id), m_name(std::move(name)), m_description(std::move(description)), m_map(width, height) {}

    [[nodiscard]] SectorId id() const { return m_id; }
    [[nodiscard]] const std::string& name() const { return m_name; }
    [[nodiscard]] const std::string& description() const { return m_description; }
    [[nodiscard]] DarujhistanMap& map() { return m_map; }
    [[nodiscard]] const DarujhistanMap& map() const { return m_map; }

    void add_portal(SectorPortal portal) {
        m_portals.push_back(std::move(portal));
    }

    [[nodiscard]] const std::vector<SectorPortal>& get_portals() const {
        return m_portals;
    }

    [[nodiscard]] bool loaded_from_tiled() const { return m_loaded_from_tiled; }

    // 尝试从标准 Tiled (.tmj) 文件加载三层地形与传送门；若文件缺失则返回 false 走内置保底布局
    bool try_load_tiled(const std::string& tmj_rel_path) {
        std::vector<TiledPortalDef> tportals;
        if (!TiledMapLoader::load_tmj_into_map(tmj_rel_path, m_map, &tportals)) {
            return false;
        }
        if (!tportals.empty()) {
            m_portals.clear();
            for (const auto& tp : tportals) {
                m_portals.push_back(SectorPortal{
                    .trigger_pos = tp.trigger_pos,
                    .trigger_elev = tp.trigger_elev,
                    .dest_sector = tp.dest_sector,
                    .dest_pos = tp.dest_pos,
                    .dest_elev = tp.dest_elev,
                    .portal_name = tp.portal_name
                });
            }
        }
        m_loaded_from_tiled = true;
        return true;
    }

private:
    SectorId m_id{SectorId::PhoenixInnQuarter};
    std::string m_name;
    std::string m_description;
    DarujhistanMap m_map;
    std::vector<SectorPortal> m_portals;
    bool m_loaded_from_tiled{false};
};

// 多区块大世界管理器：维护达鲁基斯坦三区块拓扑、传送门检测与小队无缝切图
class WorldManager {
public:
    WorldManager() = default;

    static WorldManager create_darujhistan_world() {
        WorldManager wm;

        // 1. 凤凰客栈城区 (Phoenix Inn Quarter)
        auto phoenix = std::make_unique<WorldSector>(
            SectorId::PhoenixInnQuarter,
            "凤凰客栈城区 (Phoenix Inn Quarter)",
            "达鲁基斯坦繁华市街、蓝火路灯与青石瓦顶",
            20, 20
        );
        phoenix->map().add_building({4, 4}, 6, 6, TileTerrain::SlateRooftop);
        phoenix->map().add_building({12, 4}, 5, 6, TileTerrain::FlatTerrace);
        phoenix->add_portal(SectorPortal{
            .trigger_pos = {2, 4},
            .trigger_elev = ElevationLevel::Street,
            .dest_sector = SectorId::DarujhistanCatacombs,
            .dest_pos = {2, 4},
            .dest_elev = ElevationLevel::Underground,
            .portal_name = "西区下水道深层墓穴入口 (To Catacombs)"
        });
        phoenix->add_portal(SectorPortal{
            .trigger_pos = {18, 2},
            .trigger_elev = ElevationLevel::Street,
            .dest_sector = SectorId::GadrobiHillsBarrow,
            .dest_pos = {2, 10},
            .dest_elev = ElevationLevel::Street,
            .portal_name = "北门大道 · 通往加德罗比丘陵 (To Gadrobi Hills)"
        });
        phoenix->add_portal(SectorPortal{
            .trigger_pos = {18, 12},
            .trigger_elev = ElevationLevel::Street,
            .dest_sector = SectorId::MajestyHallEstate,
            .dest_pos = {2, 10},
            .dest_elev = ElevationLevel::Street,
            .portal_name = "东区贵族拱门 · 通往西蒙迪庄园 (To Simtal Estate)"
        });
        phoenix->add_portal(SectorPortal{
            .trigger_pos = {10, 18},
            .trigger_elev = ElevationLevel::Street,
            .dest_sector = SectorId::LakeAzurShore,
            .dest_pos = {10, 2},
            .dest_elev = ElevationLevel::Street,
            .portal_name = "南岸码头阶梯 · 通往蓝湖畔 (To Lake Azur)"
        });
        phoenix->try_load_tiled("assets/maps/phoenix_inn.tmj");
        wm.register_sector(std::move(phoenix));

        // 2. 达鲁基斯坦远古地底墓穴 (Darujhistan Catacombs)
        auto catacombs = std::make_unique<WorldSector>(
            SectorId::DarujhistanCatacombs,
            "达鲁基斯坦古墓 (Darujhistan Catacombs)",
            "纵横交错的古代墓道、高压蓝火管网与阿扎斯沉眠根须",
            20, 20
        );
        catacombs->map().carve_tunnel({2, 4}, {16, 10});
        catacombs->map().carve_tunnel({10, 2}, {10, 17});
        catacombs->add_portal(SectorPortal{
            .trigger_pos = {2, 4},
            .trigger_elev = ElevationLevel::Underground,
            .dest_sector = SectorId::PhoenixInnQuarter,
            .dest_pos = {2, 4},
            .dest_elev = ElevationLevel::Street,
            .portal_name = "西区铁栅阶梯 · 返回凤凰客栈 (To Phoenix Inn)"
        });
        catacombs->add_portal(SectorPortal{
            .trigger_pos = {16, 10},
            .trigger_elev = ElevationLevel::Underground,
            .dest_sector = SectorId::GadrobiHillsBarrow,
            .dest_pos = {10, 14},
            .dest_elev = ElevationLevel::Underground,
            .portal_name = "太古地脉暗道 · 直通暴君墓冢地底 (To Barrow Depths)"
        });
        catacombs->add_portal(SectorPortal{
            .trigger_pos = {16, 4},
            .trigger_elev = ElevationLevel::Underground,
            .dest_sector = SectorId::MajestyHallEstate,
            .dest_pos = {14, 14},
            .dest_elev = ElevationLevel::Underground,
            .portal_name = "庄园酒窖暗门 · 潜入西蒙迪庄园 (To Estate Cellar)"
        });
        catacombs->try_load_tiled("assets/maps/catacombs.tmj");
        wm.register_sector(std::move(catacombs));

        // 3. 加德罗比丘陵上古墓冢 (Gadrobi Hills Barrow)
        auto barrow = std::make_unique<WorldSector>(
            SectorId::GadrobiHillsBarrow,
            "加德罗比丘陵墓冢 (Gadrobi Hills Barrow)",
            "贾格特暴君雷斯特破封荒原、远古石阵与地底封印墓室",
            20, 20
        );
        barrow->map().add_building({8, 6}, 5, 5, TileTerrain::FlatTerrace);
        barrow->map().add_building({3, 3}, 2, 2, TileTerrain::FlatTerrace);
        barrow->map().add_building({15, 12}, 2, 2, TileTerrain::FlatTerrace);
        barrow->map().carve_tunnel({10, 8}, {10, 14});
        barrow->add_portal(SectorPortal{
            .trigger_pos = {2, 10},
            .trigger_elev = ElevationLevel::Street,
            .dest_sector = SectorId::PhoenixInnQuarter,
            .dest_pos = {18, 2},
            .dest_elev = ElevationLevel::Street,
            .portal_name = "南返达鲁基斯坦北城门 (To Phoenix Inn)"
        });
        barrow->add_portal(SectorPortal{
            .trigger_pos = {10, 14},
            .trigger_elev = ElevationLevel::Underground,
            .dest_sector = SectorId::DarujhistanCatacombs,
            .dest_pos = {16, 10},
            .dest_elev = ElevationLevel::Underground,
            .portal_name = "太古地脉暗道 · 返回城市古墓 (To Catacombs)"
        });
        barrow->add_portal(SectorPortal{
            .trigger_pos = {18, 10},
            .trigger_elev = ElevationLevel::Street,
            .dest_sector = SectorId::LakeAzurShore,
            .dest_pos = {18, 10},
            .dest_elev = ElevationLevel::Street,
            .portal_name = "湖畔古道 · 前往蓝湖岸 (To Lake Azur)"
        });
        barrow->try_load_tiled("assets/maps/gadrobi_hills.tmj");
        wm.register_sector(std::move(barrow));

        // 4. 西蒙迪贵族庄园与市政议会区 (MajestyHallEstate / Simtal Estate)
        auto estate = std::make_unique<WorldSector>(
            SectorId::MajestyHallEstate,
            "西蒙迪贵族庄园 (Simtal Estate & Council)",
            "仲夏夜化装舞会华灯、巴鲁克炼金密室与帝国副官洛恩暗哨",
            20, 20
        );
        estate->map().add_building({4, 3}, 6, 5, TileTerrain::SlateRooftop);
        estate->map().add_building({11, 3}, 6, 5, TileTerrain::FlatTerrace);
        estate->map().add_building({5, 13}, 5, 4, TileTerrain::SlateRooftop);
        estate->map().carve_tunnel({10, 14}, {16, 14});
        estate->add_portal(SectorPortal{
            .trigger_pos = {2, 10},
            .trigger_elev = ElevationLevel::Street,
            .dest_sector = SectorId::PhoenixInnQuarter,
            .dest_pos = {18, 12},
            .dest_elev = ElevationLevel::Street,
            .portal_name = "庄园西门 · 返回凤凰客栈城区 (To Phoenix Inn)"
        });
        estate->add_portal(SectorPortal{
            .trigger_pos = {14, 14},
            .trigger_elev = ElevationLevel::Underground,
            .dest_sector = SectorId::DarujhistanCatacombs,
            .dest_pos = {16, 4},
            .dest_elev = ElevationLevel::Underground,
            .portal_name = "酒窖地窖密道 · 返回达鲁基斯坦古墓 (To Catacombs)"
        });
        estate->try_load_tiled("assets/maps/simtal_estate.tmj");
        wm.register_sector(std::move(estate));

        // 5. 蓝湖畔·漂浮城影与阿扎斯古园 (LakeAzurShore)
        auto lake = std::make_unique<WorldSector>(
            SectorId::LakeAzurShore,
            "蓝湖畔·漂浮城影 (Lake Azur Shore)",
            "漂浮城巨影投射的蓝湖码头、阿扎斯橡树古园与暗影猎犬游弋地",
            20, 20
        );
        lake->map().add_building({3, 4}, 4, 4, TileTerrain::FlatTerrace);
        lake->map().add_building({13, 4}, 4, 4, TileTerrain::SlateRooftop);
        lake->map().carve_tunnel({6, 12}, {15, 12});
        lake->add_portal(SectorPortal{
            .trigger_pos = {10, 2},
            .trigger_elev = ElevationLevel::Street,
            .dest_sector = SectorId::PhoenixInnQuarter,
            .dest_pos = {10, 18},
            .dest_elev = ElevationLevel::Street,
            .portal_name = "蓝湖石阶 · 返回凤凰客栈城区 (To Phoenix Inn)"
        });
        lake->add_portal(SectorPortal{
            .trigger_pos = {18, 10},
            .trigger_elev = ElevationLevel::Street,
            .dest_sector = SectorId::GadrobiHillsBarrow,
            .dest_pos = {18, 10},
            .dest_elev = ElevationLevel::Street,
            .portal_name = "北岸荒野道 · 通往加德罗比丘陵 (To Gadrobi Hills)"
        });
        lake->try_load_tiled("assets/maps/lake_azur.tmj");
        wm.register_sector(std::move(lake));

        wm.m_active_sector = SectorId::PhoenixInnQuarter;
        return wm;
    }

    void register_sector(std::unique_ptr<WorldSector> sector) {
        SectorId sid = sector->id();
        m_sectors[sid] = std::move(sector);
    }

    [[nodiscard]] SectorId active_sector_id() const { return m_active_sector; }

    [[nodiscard]] bool has_sector(SectorId id) const {
        return m_sectors.find(id) != m_sectors.end();
    }

    [[nodiscard]] WorldSector& get_sector(SectorId id) {
        return *m_sectors.at(id);
    }

    [[nodiscard]] const WorldSector& get_sector(SectorId id) const {
        return *m_sectors.at(id);
    }

    [[nodiscard]] WorldSector& active_sector() {
        return *m_sectors.at(m_active_sector);
    }

    [[nodiscard]] const WorldSector& active_sector() const {
        return *m_sectors.at(m_active_sector);
    }

    [[nodiscard]] DarujhistanMap& active_map() {
        return active_sector().map();
    }

    [[nodiscard]] const DarujhistanMap& active_map() const {
        return active_sector().map();
    }

    void set_active_sector(SectorId id) {
        if (has_sector(id)) {
            m_active_sector = id;
        }
    }

    // 查找玩家当前位置及邻格是否存在可交互的跨区块传送门
    [[nodiscard]] const SectorPortal* find_nearby_portal(Vec2i pos, ElevationLevel elev, int32_t max_dist = 1) const {
        if (!has_sector(m_active_sector)) return nullptr;
        const auto& portals = active_sector().get_portals();
        for (const auto& p : portals) {
            if (p.trigger_elev == elev && p.trigger_pos.manhattan_dist(pos) <= max_dist) {
                return &p;
            }
        }
        return nullptr;
    }

    // 无缝跨区块切换：同步迁移玩家与随行小队成员（如快本）至目标区块和落点
    bool try_transition(
        Entity player,
        Registry& reg,
        std::vector<std::string>& out_logs,
        const std::vector<Entity>& companions = {},
        ScreenEffectsState* screen_fx = nullptr,
        int32_t max_dist = 1
    ) {
        if (!reg.has<PositionComponent>(player)) return false;
        const auto& p_pos = reg.get<PositionComponent>(player);
        const SectorPortal* portal = find_nearby_portal(p_pos.coord, p_pos.elevation, max_dist);
        if (!portal) {
            out_logs.push_back("[区块传送] 周围没有可通行的跨区块网关（请靠近金色光柱传送门按 [P]）。");
            return false;
        }
        return switch_sector(portal->dest_sector, portal->dest_pos, portal->dest_elev, portal->portal_name, player, reg, out_logs, companions, screen_fx);
    }

    bool switch_sector(
        SectorId target_sector,
        Vec2i dest_pos,
        ElevationLevel dest_elev,
        const std::string& via_portal_name,
        Entity player,
        Registry& reg,
        std::vector<std::string>& out_logs,
        const std::vector<Entity>& companions = {},
        ScreenEffectsState* screen_fx = nullptr
    ) {
        if (!has_sector(target_sector) || !reg.has<PositionComponent>(player)) {
            return false;
        }

        std::string from_name = active_sector().name();
        m_active_sector = target_sector;
        std::string to_name = active_sector().name();

        auto& p_pos = reg.get<PositionComponent>(player);
        p_pos.coord = dest_pos;
        p_pos.elevation = dest_elev;
        p_pos.sector = target_sector;

        // 随行小队成员同步切图，保持在玩家邻近有效格
        const auto& dest_map = active_map();
        const Vec2i offsets[] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {0, 0}};
        size_t offset_idx = 0;
        for (Entity comp : companions) {
            if (comp == NULL_ENTITY || comp == player || !reg.has<PositionComponent>(comp)) continue;
            auto& c_pos = reg.get<PositionComponent>(comp);
            Vec2i chosen = dest_pos;
            for (size_t k = 0; k < 5; ++k) {
                Vec2i cand = dest_pos + offsets[(offset_idx + k) % 5];
                if (dest_map.in_bounds(cand) && !dest_map.get_cell(cand, dest_elev).blocks_movement) {
                    chosen = cand;
                    break;
                }
            }
            ++offset_idx;
            c_pos.coord = chosen;
            c_pos.elevation = dest_elev;
            c_pos.sector = target_sector;
        }

        if (screen_fx) {
            ScreenEffects::trigger_distortion_wave(*screen_fx, 0.45f);
        }
        out_logs.push_back("=================================================================");
        out_logs.push_back("【区块无缝切换】经由 [" + via_portal_name + "]");
        out_logs.push_back("  " + from_name + "  -->  " + to_name);
        out_logs.push_back("  落点坐标: (" + std::to_string(dest_pos.x) + ", " + std::to_string(dest_pos.y)
                           + ") | 层级: " + std::string(elevation_to_string(dest_elev)));
        out_logs.push_back("=================================================================");
        return true;
    }

    [[nodiscard]] const std::unordered_map<SectorId, std::unique_ptr<WorldSector>>& sectors() const {
        return m_sectors;
    }

    [[nodiscard]] std::unordered_map<SectorId, std::unique_ptr<WorldSector>>& sectors() {
        return m_sectors;
    }

private:
    SectorId m_active_sector{SectorId::PhoenixInnQuarter};
    std::unordered_map<SectorId, std::unique_ptr<WorldSector>> m_sectors;
};

} // namespace Malazan
