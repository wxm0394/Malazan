#version 450

layout(location = 0) in vec2 inUV;
layout(location = 0) out vec4 outColor;

layout(set = 0, binding = 0) uniform sampler2D uHdrScene;
layout(set = 0, binding = 1) uniform sampler2D uBloomTex;

layout(push_constant) uniform PostPush {
    float exposure;
    float bloom_strength;
    float threshold;
    int horizontal;
    float damage_vignette;
    float hit_marker;
    float hud_aspect;
    int crosshair_mode;
    float hp_ratio;
    float stamina_ratio;
    float mana_ratio;
    float parry_flash;
    int active_slot;
    float cast_flash;
    float blocking_alpha;
    float pad0;
} pc;

// AgX Filmic Tonemapping (Troy Sobotka / Blender 4.0 / modern next-gen standard)
vec3 agxDefaultContrastApprox(vec3 x) {
    vec3 x2 = x * x;
    vec3 x4 = x2 * x2;
    return + 15.5     * x4 * x2
           - 40.14    * x4 * x
           + 31.96    * x4
           - 6.868    * x2 * x
           + 0.4298   * x2
           + 0.1191   * x
           - 0.00232;
}

vec3 agxTonemap(vec3 val) {
    const mat3 agx_mat = mat3(
        0.842479062253094,  0.0423282422610123, 0.0423756549057051,
        0.0784335999999992, 0.878468636469772,  0.0784336,
        0.0792237451477643, 0.0791661274605434, 0.879142973793104
    );
    const mat3 agx_mat_inv = mat3(
         1.19687900512017,   -0.0528968517574562, -0.0529716355144438,
        -0.0980208811401368,  1.15190312990417,   -0.0980434501171241,
        -0.0990297440797205, -0.0989611768448433,  1.15107367264116
    );
    const float min_ev = -12.47393;
    const float max_ev = 4.026069;

    val = max(val, vec3(1e-6));
    val = agx_mat * val;
    val = clamp(log2(val), min_ev, max_ev);
    val = (val - min_ev) / (max_ev - min_ev);
    val = agxDefaultContrastApprox(val);
    val = agx_mat_inv * val;

    // Gritty dark-fantasy filmic contrast + subtle cool-shadow / warm-highlight split tone
    vec3 luma = vec3(dot(val, vec3(0.2126, 0.7152, 0.0722)));
    val = pow(max(val, vec3(0.0)), vec3(1.12));
    val = mix(luma, val, 1.04);
    float l = clamp(luma.x, 0.0, 1.0);
    vec3 splitTint = mix(vec3(0.95, 0.98, 1.04), vec3(1.03, 1.00, 0.96), smoothstep(0.18, 0.78, l));
    return clamp(val * splitTint, 0.0, 1.0);
}

vec3 slotAccentColor(int slot) {
    if (slot == 1) return vec3(0.68, 0.34, 1.00); // Meanas Shadow (violet)
    if (slot == 2) return vec3(1.00, 0.48, 0.14); // Moranth Bomb (molten orange)
    if (slot == 3) return vec3(0.18, 0.86, 1.00); // Blue Fire (cyan)
    return vec3(0.84, 0.90, 0.96);                // Darujhistan Blade (steel silver)
}

void drawHudBar(inout vec3 color, vec2 uv, vec2 bmin, vec2 bmax, float fillRatio, vec3 fillCol) {
    vec2 pad = vec2(0.0022, 0.0032);
    if (uv.x >= bmin.x - pad.x && uv.x <= bmax.x + pad.x &&
        uv.y >= bmin.y - pad.y && uv.y <= bmax.y + pad.y) {
        // Dark obsidian frame
        color = mix(color, vec3(0.04, 0.05, 0.07), 0.82);
        if (uv.x >= bmin.x && uv.x <= bmax.x && uv.y >= bmin.y && uv.y <= bmax.y) {
            float t = (uv.x - bmin.x) / max(bmax.x - bmin.x, 1e-4);
            if (t <= clamp(fillRatio, 0.0, 1.0)) {
                float grad = 0.82 + 0.28 * (1.0 - (uv.y - bmin.y) / max(bmax.y - bmin.y, 1e-4));
                color = mix(color, fillCol * grad, 0.92);
            } else {
                color = mix(color, vec3(0.10, 0.11, 0.14), 0.74);
            }
        }
    }
}

void main() {
    vec3 hdr = texture(uHdrScene, inUV).rgb;
    vec3 bloom = texture(uBloomTex, inUV).rgb;
    vec3 combined = (hdr + bloom * pc.bloom_strength) * pc.exposure;

    vec3 mapped = agxTonemap(combined);

    // Dark-fantasy cinematic vignette + crimson damage flash + golden parry/block rim
    vec2 centered = inUV * 2.0 - 1.0;
    float r2 = dot(centered, centered);
    float vignette = 1.0 - r2 * 0.25;
    mapped *= clamp(vignette, 0.48, 1.0);

    if (pc.damage_vignette > 0.001) {
        float edge = smoothstep(0.22, 1.35, r2) * clamp(pc.damage_vignette, 0.0, 1.0);
        mapped = mix(mapped, vec3(0.86, 0.05, 0.05), edge * 0.72);
    }

    if (pc.parry_flash > 0.001) {
        float edge = smoothstep(0.18, 1.25, r2) * clamp(pc.parry_flash, 0.0, 1.0);
        mapped = mix(mapped, vec3(1.00, 0.84, 0.30), edge * 0.65);
    } else if (pc.blocking_alpha > 0.05) {
        // Subtle warm-gold ward glow along lower/side edges while actively holding RMB block
        float edge = smoothstep(0.55, 1.45, r2) * clamp(pc.blocking_alpha, 0.0, 1.0);
        mapped = mix(mapped, vec3(0.92, 0.76, 0.34), edge * 0.24);
    }

    if (pc.cast_flash > 0.001) {
        float edge = smoothstep(0.45, 1.40, r2) * clamp(pc.cast_flash, 0.0, 1.0);
        mapped = mix(mapped, slotAccentColor(pc.active_slot), edge * 0.32);
    }

    // Aspect-corrected screen-center crosshair, hitmarker & bottom FP-ARPG HUD (zero extra render pass)
    if (pc.crosshair_mode > 0) {
        vec2 p = inUV - vec2(0.5);
        p.x *= max(pc.hud_aspect, 0.5);
        vec2 ap = abs(p);
        float dist = length(p);

        float gap = (pc.crosshair_mode == 2) ? 0.0095 : 0.0055;
        float len = (pc.crosshair_mode == 3) ? 0.0185 : 0.0135;
        float thick = 0.0017;

        bool hbar = (ap.y < thick) && (ap.x > gap) && (ap.x < len);
        bool vbar = (ap.x < thick) && (ap.y > gap) && (ap.y < len);
        bool dot_c = (dist < 0.0020);
        // Subtle shield bracket arc when actively blocking (mode 2)
        bool block_ring = (pc.crosshair_mode == 2) && (abs(dist - 0.024) < 0.0018) && (ap.x > 0.012);

        if (hbar || vbar || dot_c || block_ring) {
            vec3 retCol = slotAccentColor(pc.active_slot);
            if (pc.crosshair_mode == 2) {
                retCol = vec3(1.00, 0.86, 0.32); // Blocking gold
            } else if (pc.crosshair_mode == 3) {
                retCol = vec3(1.00, 0.16, 0.16); // Enemy windup parry/dodge alert!
            }
            mapped = mix(mapped, retCol, 0.92);
        }

        // Diagonal X hitmarker on confirmed melee/spell impact
        if (pc.hit_marker > 0.01) {
            float d1 = abs(p.x - p.y) * 0.7071;
            float d2 = abs(p.x + p.y) * 0.7071;
            if ((d1 < 0.0019 || d2 < 0.0019) && dist > 0.007 && dist < 0.023) {
                mapped = mix(mapped, vec3(1.00, 0.94, 0.38), clamp(pc.hit_marker, 0.0, 1.0));
            }
        }

        // Bottom-left compact HP / Stamina / Mana bars (UV y=1 is bottom in Vulkan NDC)
        drawHudBar(mapped, inUV, vec2(0.035, 0.885), vec2(0.245, 0.903), pc.hp_ratio,      vec3(0.80, 0.14, 0.18));
        drawHudBar(mapped, inUV, vec2(0.035, 0.913), vec2(0.215, 0.926), pc.stamina_ratio, vec3(0.28, 0.74, 0.38));
        drawHudBar(mapped, inUV, vec2(0.035, 0.936), vec2(0.215, 0.949), pc.mana_ratio,    vec3(0.36, 0.50, 0.92));

        // Bottom-center 4 Weapon / Warren Slot pills (1=Blade, 2=Meanas, 3=Moranth, 4=BlueFire)
        for (int s = 0; s < 4; ++s) {
            float x0 = 0.415 + float(s) * 0.044;
            float x1 = x0 + 0.036;
            float y0 = 0.912;
            float y1 = 0.952;
            bool inside = (inUV.x >= x0 && inUV.x <= x1 && inUV.y >= y0 && inUV.y <= y1);
            if (inside) {
                vec3 sc = slotAccentColor(s);
                bool is_selected = (s == pc.active_slot);
                bool border = (inUV.x - x0 < 0.0025 || x1 - inUV.x < 0.0025 ||
                               inUV.y - y0 < 0.0038 || y1 - inUV.y < 0.0038);
                if (is_selected) {
                    mapped = mix(mapped, border ? vec3(1.0, 0.96, 0.82) : sc, border ? 0.96 : 0.72);
                } else {
                    mapped = mix(mapped, border ? sc * 0.55 : vec3(0.06, 0.07, 0.10), border ? 0.75 : 0.68);
                }
            }
        }
    }

    outColor = vec4(mapped, 1.0);
}
