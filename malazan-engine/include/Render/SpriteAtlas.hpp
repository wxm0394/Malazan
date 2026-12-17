#pragma once
#include <SDL3/SDL.h>
#include "Core/AssetPaths.hpp"
#include "Render/IsometricMath.hpp"
#include "Core/json.hpp"

#include <algorithm>
#include <cstdint>
#include <fstream>
#include <string>

namespace Malazan {

// 精灵图集切片索引（与 assets/sprites/atlas_manifest.json 对齐）
enum class TileSpriteId : int {
    CobbleA = 0,
    CobbleB = 1,
    Alley = 2,
    Rubble = 3,
    SewerGrate = 4,
    CatacombTunnel = 5,
    GasPipe = 6,
    CatacombWall = 7,
    BuildingSlate = 8,
    BuildingTerrace = 9,
    BuildingCollapsed = 10,
    AzathMonolith = 11,
    BlueGasLamp = 12,
    PortalPillar = 13,
    Unexplored = 14,
    SapperMine = 15
};

// SDL3 原生 GPU 精灵图集管理器（基于 SDL_LoadBMP 32-bit BGRA，零外部图像库依赖）
class SpriteAtlas {
public:
    struct Sheet {
        SDL_Texture* texture{nullptr};
        int cell_w{64};
        int cell_h{72};
        int cols{8};
        int rows{2};
        float anchor_x{32.0f};
        float anchor_y{57.0f};
        std::string loaded_path;
    };

    static bool init(SDL_Renderer* renderer) {
        if (!renderer) return false;
        shutdown();

        std::string tiles_rel = "assets/sprites/darujhistan_tiles.bmp";
        std::string actors_rel = "assets/sprites/darujhistan_actors.bmp";

        // 优先读取 atlas_manifest.json，允许美术替换不同尺寸/网格的图集而无需重编引擎
        std::string manifest_path = resolve_asset_path("assets/sprites/atlas_manifest.json");
        std::ifstream ifs(manifest_path);
        if (ifs.is_open()) {
            try {
                nlohmann::json j;
                ifs >> j;
                if (j.contains("tiles") && j["tiles"].is_object()) {
                    const auto& t = j["tiles"];
                    tiles_rel = t.value("sheet", tiles_rel);
                    s_tiles().cell_w = t.value("cell_w", 64);
                    s_tiles().cell_h = t.value("cell_h", 72);
                    s_tiles().cols = std::max(1, t.value("cols", 8));
                    s_tiles().rows = std::max(1, t.value("rows", 2));
                    s_tiles().anchor_x = t.value("anchor_x", 32.0f);
                    s_tiles().anchor_y = t.value("anchor_y", 57.0f);
                }
                if (j.contains("actors") && j["actors"].is_object()) {
                    const auto& a = j["actors"];
                    actors_rel = a.value("sheet", actors_rel);
                    s_actors().cell_w = a.value("cell_w", 48);
                    s_actors().cell_h = a.value("cell_h", 64);
                    s_actors().cols = std::max(1, a.value("cols", 6));
                    s_actors().rows = std::max(1, a.value("rows", 2));
                    s_actors().anchor_x = a.value("anchor_x", 24.0f);
                    s_actors().anchor_y = a.value("anchor_y", 55.0f);
                }
            } catch (...) {
                // 解析失败时沿用默认图集尺寸
            }
        }

        bool ok_tiles = load_sheet(renderer, tiles_rel, s_tiles());
        bool ok_actors = load_sheet(renderer, actors_rel, s_actors());
        s_ready() = (ok_tiles && ok_actors);
        return s_ready();
    }

    static void shutdown() {
        if (s_tiles().texture) {
            SDL_DestroyTexture(s_tiles().texture);
            s_tiles().texture = nullptr;
        }
        if (s_actors().texture) {
            SDL_DestroyTexture(s_actors().texture);
            s_actors().texture = nullptr;
        }
        s_ready() = false;
    }

    [[nodiscard]] static bool is_ready() { return s_ready(); }

    [[nodiscard]] static const std::string& tiles_path() { return s_tiles().loaded_path; }
    [[nodiscard]] static const std::string& actors_path() { return s_actors().loaded_path; }

    static bool draw_tile(
        SDL_Renderer* renderer,
        TileSpriteId id,
        float screen_x,
        float screen_y,
        uint8_t shade = 255,
        uint8_t alpha = 255
    ) {
        const auto& sh = s_tiles();
        if (!sh.texture) return false;
        int idx = static_cast<int>(id);
        int col = idx % sh.cols;
        int row = idx / sh.cols;
        if (row >= sh.rows) return false;

        SDL_FRect src{
            static_cast<float>(col * sh.cell_w),
            static_cast<float>(row * sh.cell_h),
            static_cast<float>(sh.cell_w),
            static_cast<float>(sh.cell_h)
        };
        SDL_FRect dst{
            screen_x - sh.anchor_x,
            screen_y - sh.anchor_y,
            static_cast<float>(sh.cell_w),
            static_cast<float>(sh.cell_h)
        };
        SDL_SetTextureColorMod(sh.texture, shade, shade, shade);
        SDL_SetTextureAlphaMod(sh.texture, alpha);
        SDL_RenderTexture(renderer, sh.texture, &src, &dst);
        return true;
    }

    static int archetype_to_sprite_index(CharacterArchetype arch) {
        switch (arch) {
            case CharacterArchetype::KalamAssassin:  return 0;
            case CharacterArchetype::QuickBenMage:   return 1;
            case CharacterArchetype::FiddlerSapper:  return 2;
            case CharacterArchetype::ImperialClaw:   return 3;
            case CharacterArchetype::TyrantRaest:    return 4;
            case CharacterArchetype::AnomanderRake:  return 5;
            case CharacterArchetype::Kruppe:         return 6;
            case CharacterArchetype::CrokusThief:    return 7;
            case CharacterArchetype::CityGuard:      return 8;
            case CharacterArchetype::TlanImass:      return 9;
            case CharacterArchetype::ChaosDemon:     return 10;
            case CharacterArchetype::Generic:
            default:                                 return 8;
        }
    }

    static bool draw_actor(
        SDL_Renderer* renderer,
        CharacterArchetype arch,
        float screen_x,
        float screen_y,
        float scale = 1.0f,
        uint8_t alpha = 255
    ) {
        return draw_actor_index(renderer, archetype_to_sprite_index(arch), screen_x, screen_y, scale, alpha);
    }

    static bool draw_corpse(SDL_Renderer* renderer, float screen_x, float screen_y) {
        return draw_actor_index(renderer, 11, screen_x, screen_y, 1.0f, 210);
    }

private:
    static bool draw_actor_index(
        SDL_Renderer* renderer,
        int idx,
        float screen_x,
        float screen_y,
        float scale,
        uint8_t alpha
    ) {
        const auto& sh = s_actors();
        if (!sh.texture) return false;
        int col = idx % sh.cols;
        int row = idx / sh.cols;
        if (row >= sh.rows) return false;

        float dw = static_cast<float>(sh.cell_w) * scale;
        float dh = static_cast<float>(sh.cell_h) * scale;
        SDL_FRect src{
            static_cast<float>(col * sh.cell_w),
            static_cast<float>(row * sh.cell_h),
            static_cast<float>(sh.cell_w),
            static_cast<float>(sh.cell_h)
        };
        SDL_FRect dst{
            screen_x - sh.anchor_x * scale,
            screen_y - sh.anchor_y * scale,
            dw,
            dh
        };
        SDL_SetTextureColorMod(sh.texture, 255, 255, 255);
        SDL_SetTextureAlphaMod(sh.texture, alpha);
        SDL_RenderTexture(renderer, sh.texture, &src, &dst);
        return true;
    }

    static bool load_sheet(SDL_Renderer* renderer, const std::string& rel_path, Sheet& out_sheet) {
        std::string full = resolve_asset_path(rel_path);
        SDL_Surface* surf = SDL_LoadBMP(full.c_str());
        if (!surf) {
            return false;
        }
        SDL_Texture* tex = SDL_CreateTextureFromSurface(renderer, surf);
        SDL_DestroySurface(surf);
        if (!tex) {
            return false;
        }
        SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(tex, SDL_SCALEMODE_NEAREST);
        out_sheet.texture = tex;
        out_sheet.loaded_path = full;
        return true;
    }

    static Sheet& s_tiles() {
        static Sheet st{};
        return st;
    }
    static Sheet& s_actors() {
        static Sheet st{};
        return st;
    }
    static bool& s_ready() {
        static bool r = false;
        return r;
    }
};

} // namespace Malazan
