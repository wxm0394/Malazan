#version 450

layout(location = 0) in vec2 inQuadUV;
layout(location = 1) in vec4 inColorLife;
layout(location = 2) in vec4 inMeta; // x = kind (0=volumetric gas, 1=spark), y = seed, z = time, w = speed

layout(location = 0) out vec4 outFragColor;

float hash21(vec2 p) {
    p = fract(p * vec2(127.1, 311.7));
    p += dot(p, p + 34.5);
    return fract(p.x * p.y);
}

float noise2(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(
        mix(hash21(i), hash21(i + vec2(1.0, 0.0)), f.x),
        mix(hash21(i + vec2(0.0, 1.0)), hash21(i + vec2(1.0, 1.0)), f.x),
        f.y
    );
}

float fbmGas(vec2 p) {
    float v = 0.0;
    float a = 0.52;
    mat2 rot = mat2(0.80, 0.60, -0.60, 0.80);
    for (int i = 0; i < 4; ++i) {
        v += a * noise2(p);
        p = rot * p * 2.1 + vec2(3.7, 9.2);
        a *= 0.5;
    }
    return v;
}

void main() {
    float r2 = dot(inQuadUV, inQuadUV);
    if (r2 > 1.0) discard;

    bool isSpark = inMeta.x > 0.5;
    float life = inColorLife.a;
    float fade = smoothstep(0.0, 0.20, life) * smoothstep(1.0, 0.78, life);

    if (!isSpark) {
        // Volumetric swirling gas & arcane flame wisp (Premultiplied Alpha: absorbs + emits smoothly, zero whiteout!)
        vec2 p = inQuadUV * 1.85 + vec2(inMeta.y * 3.1, -inMeta.z * 0.65);
        float warp = fbmGas(p * 0.85 + vec2(inMeta.z * 0.25, 0.0));
        float turb = fbmGas(p + vec2(warp * 1.35, -warp * 1.15));

        float radialMask = pow(clamp(1.0 - r2, 0.0, 1.0), 1.65);
        float density = smoothstep(0.24, 0.82, turb) * radialMask * fade;
        if (density < 0.002) discard;

        // Hot luminous plasma veins inside cooler semi-opaque smoky gas body
        float hotVein = smoothstep(0.56, 0.88, turb) * pow(clamp(1.0 - r2, 0.0, 1.0), 2.2) * life;
        vec3 darkSmoke = inColorLife.rgb * 0.16;
        vec3 glowingGas = inColorLife.rgb * (0.85 + 1.8 * hotVein);

        // Premultiplied alpha: subtle smoke absorption (alpha) + controlled luminous emission
        float alpha = clamp(density * 0.055, 0.0, 0.14);
        vec3 rgb = mix(darkSmoke, glowingGas, clamp(hotVein * 2.2 + 0.35, 0.0, 1.0)) * alpha;
        // Slight pure additive boost on the thin hot filament only
        rgb += inColorLife.rgb * hotVein * fade * 0.022;
        outFragColor = vec4(rgb, alpha);
    } else {
        // Crisp velocity-stretched arcane spark / ember (alpha = 0 => pure additive glow in premultiplied blend!)
        float halo = exp(-r2 * 6.5);
        float core = exp(-r2 * 26.0);
        vec3 rgb = (inColorLife.rgb * halo * 0.32 + (inColorLife.rgb * 0.6 + vec3(0.45)) * core * 0.55) * fade;
        outFragColor = vec4(rgb, 0.0);
    }
}
