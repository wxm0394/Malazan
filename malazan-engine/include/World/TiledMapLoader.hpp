#pragma once
#include "Core/AssetPaths.hpp"
#include "Core/Types.hpp"
#include "World/DarujhistanMap.hpp"
#include "Core/json.hpp"

#include <cstdint>
#include <fstream>
#include <string>
#include <vector>

namespace Malazan {

struct TiledPortalDef {
    Vec2i trigger_pos{0, 0};
    ElevationLevel trigger_elev{ElevationLevel::Street};
    SectorId dest_sector{SectorId::PhoenixInnQuarter};
    Vec2i dest_pos{0, 0};
    ElevationLevel dest_elev{ElevationLevel::Street};
    std::string portal_name;
};

// 标准 Tiled 1.10 JSON 地图 (.tmj) 加载器（零 SDL 依赖，无头测试与图形端共用）
class TiledMapLoader {
public:
    static constexpr uint32_t GID_MASK = 0x1FFFFFFFu; // 清除 Tiled 翻转标志位

    static TileTerrain gid_to_terrain(uint32_t raw_gid, TileTerrain fallback) {
        uint32_t gid = raw_gid & GID_MASK;
        switch (gid) {
            case 1:  return TileTerrain::OpenPaved;
            case 2:  return TileTerrain::NarrowAlley;
            case 3:  return TileTerrain::BuildingWall;
            case 4:  return TileTerrain::SlateRooftop;
            case 5:  return TileTerrain::FlatTerrace;
            case 6:  return TileTerrain::EmptyAir;
            case 7:  return TileTerrain::UndergroundPipe;
            case 8:  return TileTerrain::CatacombTunnel;
            case 9:  return TileTerrain::CatacombWall;
            case 10: return TileTerrain::AzathRootNode;
            case 11: return TileTerrain::SewerGrateStairs;
            case 12: return TileTerrain::DestroyedRubble;
            default: return fallback;
        }
    }

    static ElevationLevel parse_elevation(const std::string& s) {
        if (s == "Rooftop") return ElevationLevel::Rooftop;
        if (s == "Underground") return ElevationLevel::Underground;
        return ElevationLevel::Street;
    }

    static SectorId parse_sector(const std::string& s) {
        if (s == "DarujhistanCatacombs") return SectorId::DarujhistanCatacombs;
        if (s == "GadrobiHillsBarrow") return SectorId::GadrobiHillsBarrow;
        if (s == "MajestyHallEstate") return SectorId::MajestyHallEstate;
        if (s == "LakeAzurShore") return SectorId::LakeAzurShore;
        return SectorId::PhoenixInnQuarter;
    }

    static bool load_tmj_into_map(
        const std::string& relative_tmj_path,
        DarujhistanMap& out_map,
        std::vector<TiledPortalDef>* out_portals = nullptr
    ) {
        std::string resolved = resolve_asset_path(relative_tmj_path);
        std::ifstream ifs(resolved);
        if (!ifs.is_open()) return false;

        nlohmann::json j;
        try {
            ifs >> j;
        } catch (...) {
            return false;
        }

        int32_t w = j.value("width", 0);
        int32_t h = j.value("height", 0);
        if (w <= 0 || h <= 0 || w != out_map.width() || h != out_map.height()) {
            return false;
        }
        if (!j.contains("layers") || !j["layers"].is_array()) {
            return false;
        }

        bool loaded_any_tilelayer = false;
        for (const auto& layer : j["layers"]) {
            std::string ltype = layer.value("type", "");
            std::string lname = layer.value("name", "");

            if (ltype == "tilelayer" && layer.contains("data") && layer["data"].is_array()) {
                const auto& data = layer["data"];
                if (static_cast<int32_t>(data.size()) != w * h) continue;

                ElevationLevel elev = ElevationLevel::Street;
                TileTerrain default_t = TileTerrain::OpenPaved;
                if (lname == "underground") {
                    elev = ElevationLevel::Underground;
                    default_t = TileTerrain::CatacombWall;
                } else if (lname == "rooftop") {
                    elev = ElevationLevel::Rooftop;
                    default_t = TileTerrain::EmptyAir;
                } else if (lname == "street") {
                    elev = ElevationLevel::Street;
                    default_t = TileTerrain::OpenPaved;
                } else {
                    continue;
                }

                for (int32_t y = 0; y < h; ++y) {
                    for (int32_t x = 0; x < w; ++x) {
                        uint32_t raw_gid = data[static_cast<size_t>(y * w + x)].get<uint32_t>();
                        TileTerrain t = gid_to_terrain(raw_gid, default_t);
                        Cell& c = out_map.get_cell({x, y}, elev);
                        c = Cell{};
                        c.terrain = t;
                        apply_terrain_defaults(c, elev);
                    }
                }
                loaded_any_tilelayer = true;
            } else if (ltype == "objectgroup" && lname == "portals" && out_portals &&
                       layer.contains("objects") && layer["objects"].is_array()) {
                out_portals->clear();
                for (const auto& obj : layer["objects"]) {
                    TiledPortalDef p;
                    p.portal_name = obj.value("name", "Portal");
                    if (obj.contains("properties") && obj["properties"].is_array()) {
                        for (const auto& prop : obj["properties"]) {
                            std::string pname = prop.value("name", "");
                            if (pname == "grid_x") p.trigger_pos.x = prop.value("value", 0);
                            else if (pname == "grid_y") p.trigger_pos.y = prop.value("value", 0);
                            else if (pname == "trigger_elev") p.trigger_elev = parse_elevation(prop.value("value", std::string("Street")));
                            else if (pname == "dest_sector") p.dest_sector = parse_sector(prop.value("value", std::string("PhoenixInnQuarter")));
                            else if (pname == "dest_x") p.dest_pos.x = prop.value("value", 0);
                            else if (pname == "dest_y") p.dest_pos.y = prop.value("value", 0);
                            else if (pname == "dest_elev") p.dest_elev = parse_elevation(prop.value("value", std::string("Street")));
                            else if (pname == "portal_name") p.portal_name = prop.value("value", p.portal_name);
                        }
                    }
                    out_portals->push_back(std::move(p));
                }
            }
        }
        return loaded_any_tilelayer;
    }

private:
    static void apply_terrain_defaults(Cell& c, ElevationLevel elev) {
        if (elev == ElevationLevel::Street) {
            c.original_street_terrain = c.terrain;
            if (c.terrain == TileTerrain::BuildingWall) {
                c.blocks_movement = true;
                c.blocks_sight = true;
                c.cover_hp = 60;
                c.cover_destroyed = false;
            } else if (c.terrain == TileTerrain::AzathRootNode) {
                c.blocks_movement = true;
                c.blocks_sight = true;
            } else if (c.terrain == TileTerrain::DestroyedRubble) {
                c.blocks_movement = false;
                c.blocks_sight = false;
                c.cover_destroyed = true;
            } else {
                c.blocks_movement = false;
                c.blocks_sight = false;
            }
        } else if (elev == ElevationLevel::Rooftop) {
            c.original_roof_terrain = c.terrain;
            if (c.terrain == TileTerrain::EmptyAir) {
                c.blocks_movement = true;
                c.blocks_sight = false;
            } else {
                c.blocks_movement = false;
                c.blocks_sight = false;
            }
        } else {
            if (c.terrain == TileTerrain::CatacombWall) {
                c.blocks_movement = true;
                c.blocks_sight = true;
            } else {
                c.blocks_movement = false;
                c.blocks_sight = false;
            }
        }
    }
};

} // namespace Malazan
