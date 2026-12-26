#pragma once

#include <cstdint>
#include <vector>

namespace malazan3d {

struct TextureImageData {
    uint32_t width = 0;
    uint32_t height = 0;
    bool srgb = false;
    std::vector<uint8_t> rgba; // 4 bytes per pixel
};


inline constexpr uint32_t kMaxGltfTexSlots = 5;

struct GltfPbrTextureSlot {
    TextureImageData albedo;
    TextureImageData normal;
    TextureImageData mr;
};

struct EngineTexturePack {
    TextureImageData noise_atlas;       // 256x256 linear: R=FBM gas, G=Worley ridge, B=fine grain, A=puddle mask
    TextureImageData cobble_albedo_ao;  // 512x512 sRGB:   RGB=medieval wet cobble albedo, A=mortar AO
    TextureImageData cobble_normal_rgh; // 512x512 linear: RG=tangent normal XY, B=roughness, A=puddle mask
    TextureImageData stone_albedo_ao;   // 512x512 sRGB:   RGB=weathered Gothic limestone, A=crevice AO
    TextureImageData stone_normal_rgh;  // 512x512 linear: RG=tangent normal XY, B=roughness, A=wear
};

// Pre-bakes all tileable PBR & volumetric noise textures once at startup (~20ms on CPU, ~3MB VRAM).
// Replaces expensive per-pixel runtime FBM loops in fragment shaders with hardware-filtered mipmapped texture lookups.
EngineTexturePack build_procedural_texture_pack();

} // namespace malazan3d
