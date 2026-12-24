#include "assets/ProceduralTextures.hpp"

#include <algorithm>
#include <cmath>

namespace malazan3d {
namespace {

inline uint8_t to_u8(float v) {
    return static_cast<uint8_t>(std::clamp(v, 0.0f, 1.0f) * 255.0f + 0.5f);
}

inline float hash_int(int x, int y, int seed) {
    uint32_t h = static_cast<uint32_t>(x) * 374761393u +
                 static_cast<uint32_t>(y) * 668265263u +
                 static_cast<uint32_t>(seed) * 1442695041u;
    h = (h ^ (h >> 13u)) * 1274126177u;
    return static_cast<float>(h ^ (h >> 16u)) * (1.0f / 4294967295.0f);
}

inline int wrap_i(int v, int period) {
    int r = v % period;
    return r < 0 ? r + period : r;
}

// Seamless periodic 2D value noise with exact tile period
float tile_value_noise(float u, float v, int period, int seed) {
    const float fx = u * static_cast<float>(period);
    const float fy = v * static_cast<float>(period);
    const int x0 = static_cast<int>(std::floor(fx));
    const int y0 = static_cast<int>(std::floor(fy));
    float tx = fx - static_cast<float>(x0);
    float ty = fy - static_cast<float>(y0);
    tx = tx * tx * (3.0f - 2.0f * tx);
    ty = ty * ty * (3.0f - 2.0f * ty);

    const int ix0 = wrap_i(x0, period);
    const int ix1 = wrap_i(x0 + 1, period);
    const int iy0 = wrap_i(y0, period);
    const int iy1 = wrap_i(y0 + 1, period);

    const float n00 = hash_int(ix0, iy0, seed);
    const float n10 = hash_int(ix1, iy0, seed);
    const float n01 = hash_int(ix0, iy1, seed);
    const float n11 = hash_int(ix1, iy1, seed);

    const float nx0 = n00 + (n10 - n00) * tx;
    const float nx1 = n01 + (n11 - n01) * tx;
    return nx0 + (nx1 - nx0) * ty;
}

float tile_fbm(float u, float v, int base_period, int octaves, int seed) {
    float sum = 0.0f;
    float amp = 0.5f;
    float norm = 0.0f;
    int period = base_period;
    for (int i = 0; i < octaves; ++i) {
        sum += amp * tile_value_noise(u, v, period, seed + i * 31);
        norm += amp;
        amp *= 0.5f;
        period *= 2;
    }
    return sum / std::max(norm, 1e-4f);
}

// Seamless periodic Worley cellular distance (inverted for wispy plasma ridges)
float tile_worley(float u, float v, int cells, int seed) {
    const float fx = u * static_cast<float>(cells);
    const float fy = v * static_cast<float>(cells);
    const int cx = static_cast<int>(std::floor(fx));
    const int cy = static_cast<int>(std::floor(fy));

    float min_d2 = 4.0f;
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            const int nx = wrap_i(cx + dx, cells);
            const int ny = wrap_i(cy + dy, cells);
            const float px = static_cast<float>(cx + dx) + hash_int(nx, ny, seed);
            const float py = static_cast<float>(cy + dy) + hash_int(nx, ny, seed + 17);
            const float rx = px - fx;
            const float ry = py - fy;
            min_d2 = std::min(min_d2, rx * rx + ry * ry);
        }
    }
    return std::clamp(1.0f - std::sqrt(min_d2), 0.0f, 1.0f);
}

TextureImageData build_noise_atlas(uint32_t size) {
    TextureImageData img{size, size, false, std::vector<uint8_t>(size * size * 4)};
    for (uint32_t y = 0; y < size; ++y) {
        const float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(size);
        for (uint32_t x = 0; x < size; ++x) {
            const float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(size);
            const float fbm = tile_fbm(u, v, 4, 4, 101);
            const float worley = 0.65f * tile_worley(u, v, 6, 211) + 0.35f * tile_worley(u, v, 12, 307);
            const float detail = tile_fbm(u, v, 12, 3, 409);
            const float puddle = tile_fbm(u, v, 3, 3, 521);

            const size_t idx = (static_cast<size_t>(y) * size + x) * 4;
            img.rgba[idx + 0] = to_u8(fbm);
            img.rgba[idx + 1] = to_u8(worley);
            img.rgba[idx + 2] = to_u8(detail);
            img.rgba[idx + 3] = to_u8(puddle);
        }
    }
    return img;
}

void build_cobble_textures(uint32_t size, TextureImageData& albedo_ao, TextureImageData& normal_rgh) {
    albedo_ao = {size, size, true, std::vector<uint8_t>(size * size * 4)};
    normal_rgh = {size, size, false, std::vector<uint8_t>(size * size * 4)};

    std::vector<float> height(size * size, 0.0f);
    std::vector<float> mortar_buf(size * size, 0.0f);
    std::vector<float> stone_id_buf(size * size, 0.0f);

    const int cols = 6;
    const int rows = 8;

    for (uint32_t y = 0; y < size; ++y) {
        const float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(size);
        for (uint32_t x = 0; x < size; ++x) {
            const float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(size);
            const float wy = v * static_cast<float>(rows);
            const int row = static_cast<int>(std::floor(wy));
            const float wx = u * static_cast<float>(cols) + ((row & 1) ? 0.5f : 0.0f);
            const int col = static_cast<int>(std::floor(wx));

            const float fx = wx - static_cast<float>(col);
            const float fy = wy - static_cast<float>(row);
            const float sid = hash_int(wrap_i(col, cols), wrap_i(row, rows), 701);

            // Chipped medieval brick edge perturbation
            const float warp = (tile_fbm(u, v, 16, 2, 733) - 0.5f) * 0.14f;
            const float dx = std::min(fx + warp, 1.0f - fx - warp);
            const float dy = std::min(fy + warp, 1.0f - fy - warp);
            const float edge = std::min(dx, dy);
            const float mortar = std::clamp((edge - 0.045f) / 0.085f, 0.0f, 1.0f);

            const float cx = (fx - 0.5f) * 1.45f;
            const float cy = (fy - 0.5f) * 1.45f;
            const float dome = std::sqrt(std::clamp(1.0f - (cx * cx + cy * cy), 0.0f, 1.0f));
            const float micro = tile_fbm(u, v, 16, 3, 811);

            const size_t idx = static_cast<size_t>(y) * size + x;
            height[idx] = mortar * (0.42f + 0.38f * dome + 0.20f * micro);
            mortar_buf[idx] = mortar;
            stone_id_buf[idx] = sid;
        }
    }

    for (uint32_t y = 0; y < size; ++y) {
        const uint32_t ym = (y + size - 1) % size;
        const uint32_t yp = (y + 1) % size;
        const float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(size);
        for (uint32_t x = 0; x < size; ++x) {
            const uint32_t xm = (x + size - 1) % size;
            const uint32_t xp = (x + 1) % size;
            const float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(size);

            const size_t i = static_cast<size_t>(y) * size + x;
            const float dhx = (height[static_cast<size_t>(y) * size + xp] - height[static_cast<size_t>(y) * size + xm]) * 3.8f;
            const float dhy = (height[static_cast<size_t>(yp) * size + x] - height[static_cast<size_t>(ym) * size + x]) * 3.8f;
            const float inv_len = 1.0f / std::sqrt(dhx * dhx + dhy * dhy + 1.0f);
            const float nx = -dhx * inv_len;
            const float ny = -dhy * inv_len;

            const float m = mortar_buf[i];
            const float sid = stone_id_buf[i];
            const float grime = tile_fbm(u, v, 8, 3, 919);

            // Dark Darujhistan wet basalt/slate cobblestones (deepened for chiaroscuro contrast)
            const float r = (0.028f * (1.0f - m) + (0.095f + 0.062f * sid) * m) * (0.76f + 0.30f * grime);
            const float g = (0.032f * (1.0f - m) + (0.104f + 0.062f * sid) * m) * (0.76f + 0.30f * grime);
            const float b = (0.042f * (1.0f - m) + (0.125f + 0.068f * sid) * m) * (0.76f + 0.30f * grime);
            const float ao = 0.28f + 0.72f * m;
            const float rough = 0.90f * (1.0f - m) + (0.30f + 0.28f * grime) * m;

            const size_t px = i * 4;
            albedo_ao.rgba[px + 0] = to_u8(r);
            albedo_ao.rgba[px + 1] = to_u8(g);
            albedo_ao.rgba[px + 2] = to_u8(b);
            albedo_ao.rgba[px + 3] = to_u8(ao);

            normal_rgh.rgba[px + 0] = to_u8(nx * 0.5f + 0.5f);
            normal_rgh.rgba[px + 1] = to_u8(ny * 0.5f + 0.5f);
            normal_rgh.rgba[px + 2] = to_u8(rough);
            normal_rgh.rgba[px + 3] = to_u8(height[i]);
        }
    }
}

void build_stone_textures(uint32_t size, TextureImageData& albedo_ao, TextureImageData& normal_rgh) {
    albedo_ao = {size, size, true, std::vector<uint8_t>(size * size * 4)};
    normal_rgh = {size, size, false, std::vector<uint8_t>(size * size * 4)};

    std::vector<float> height(size * size, 0.0f);
    for (uint32_t y = 0; y < size; ++y) {
        const float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(size);
        for (uint32_t x = 0; x < size; ++x) {
            const float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(size);
            const float base = tile_fbm(u, v, 6, 4, 1103);
            const float pit = tile_worley(u, v, 10, 1217);
            // Subtle ashlar masonry horizontal seams
            const float seam_y = std::abs(std::fmod(v * 4.0f, 1.0f) - 0.5f) * 2.0f;
            const float seam = std::clamp((1.0f - seam_y) * 18.0f, 0.0f, 1.0f);
            height[static_cast<size_t>(y) * size + x] = (base * 0.72f + pit * 0.28f) * (0.65f + 0.35f * seam);
        }
    }

    for (uint32_t y = 0; y < size; ++y) {
        const uint32_t ym = (y + size - 1) % size;
        const uint32_t yp = (y + 1) % size;
        for (uint32_t x = 0; x < size; ++x) {
            const uint32_t xm = (x + size - 1) % size;
            const uint32_t xp = (x + 1) % size;

            const size_t i = static_cast<size_t>(y) * size + x;
            const float dhx = (height[static_cast<size_t>(y) * size + xp] - height[static_cast<size_t>(y) * size + xm]) * 2.6f;
            const float dhy = (height[static_cast<size_t>(yp) * size + x] - height[static_cast<size_t>(ym) * size + x]) * 2.6f;
            const float inv_len = 1.0f / std::sqrt(dhx * dhx + dhy * dhy + 1.0f);
            const float nx = -dhx * inv_len;
            const float ny = -dhy * inv_len;

            const float h = height[i];
            const size_t px = i * 4;
            albedo_ao.rgba[px + 0] = to_u8(0.12f + 0.12f * h);
            albedo_ao.rgba[px + 1] = to_u8(0.125f + 0.115f * h);
            albedo_ao.rgba[px + 2] = to_u8(0.145f + 0.12f * h);
            albedo_ao.rgba[px + 3] = to_u8(0.42f + 0.58f * h);

            normal_rgh.rgba[px + 0] = to_u8(nx * 0.5f + 0.5f);
            normal_rgh.rgba[px + 1] = to_u8(ny * 0.5f + 0.5f);
            normal_rgh.rgba[px + 2] = to_u8(0.52f + 0.32f * (1.0f - h));
            normal_rgh.rgba[px + 3] = to_u8(h);
        }
    }
}

} // namespace

EngineTexturePack build_procedural_texture_pack() {
    EngineTexturePack pack;
    pack.noise_atlas = build_noise_atlas(256);
    build_cobble_textures(512, pack.cobble_albedo_ao, pack.cobble_normal_rgh);
    build_stone_textures(512, pack.stone_albedo_ao, pack.stone_normal_rgh);
    return pack;
}

} // namespace malazan3d
