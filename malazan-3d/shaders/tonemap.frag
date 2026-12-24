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
} pc;

// AgX Filmic Tonemapping (Troy Sobotka / Blender 4.0 / modern next-gen standard)
// Preserves vivid blue-fire, violet, and molten-orange hue saturation under extreme HDR luminance instead of clipping to flat white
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

    // Punchy dark-fantasy look (subtle contrast + saturation retention)
    vec3 luma = vec3(dot(val, vec3(0.2126, 0.7152, 0.0722)));
    val = pow(max(val, vec3(0.0)), vec3(1.06));
    val = mix(luma, val, 1.12);
    return clamp(val, 0.0, 1.0);
}

void main() {
    vec3 hdr = texture(uHdrScene, inUV).rgb;
    vec3 bloom = texture(uBloomTex, inUV).rgb;
    vec3 combined = (hdr + bloom * pc.bloom_strength) * pc.exposure;

    vec3 mapped = agxTonemap(combined);

    // Subtle dark-fantasy vignette + crimson damage flash around screen borders
    vec2 centered = inUV * 2.0 - 1.0;
    float r2 = dot(centered, centered);
    float vignette = 1.0 - r2 * 0.18;
    mapped *= clamp(vignette, 0.62, 1.0);

    if (pc.damage_vignette > 0.001) {
        float edge = smoothstep(0.22, 1.35, r2) * clamp(pc.damage_vignette, 0.0, 1.0);
        mapped = mix(mapped, vec3(0.86, 0.05, 0.05), edge * 0.72);
    }

    // Aspect-corrected screen-center crosshair & hitmarker (zero extra render pass)
    if (pc.crosshair_mode > 0) {
        vec2 p = inUV - vec2(0.5);
        p.x *= max(pc.hud_aspect, 0.5);
        vec2 ap = abs(p);

        float gap = (pc.crosshair_mode == 2) ? 0.0085 : 0.0055;
        float len = (pc.crosshair_mode == 3) ? 0.0175 : 0.0135;
        float thick = 0.0016;

        bool hbar = (ap.y < thick) && (ap.x > gap) && (ap.x < len);
        bool vbar = (ap.x < thick) && (ap.y > gap) && (ap.y < len);
        bool dot_c = (length(p) < 0.0020);

        if (hbar || vbar || dot_c) {
            vec3 retCol = vec3(0.82, 0.96, 1.00);
            if (pc.crosshair_mode == 2) {
                retCol = vec3(1.00, 0.84, 0.28); // Blocking gold
            } else if (pc.crosshair_mode == 3) {
                retCol = vec3(1.00, 0.18, 0.18); // Enemy windup parry/dodge alert!
            }
            mapped = mix(mapped, retCol, 0.92);
        }

        // Diagonal X hitmarker on confirmed melee/spell impact
        if (pc.hit_marker > 0.01) {
            float d1 = abs(p.x - p.y) * 0.7071;
            float d2 = abs(p.x + p.y) * 0.7071;
            float dist = length(p);
            if ((d1 < 0.0018 || d2 < 0.0018) && dist > 0.007 && dist < 0.022) {
                mapped = mix(mapped, vec3(1.00, 0.92, 0.35), clamp(pc.hit_marker, 0.0, 1.0));
            }
        }
    }

    outColor = vec4(mapped, 1.0);
}
