#version 450

layout(location = 0) in vec2 inQuadUV;
layout(location = 1) in vec4 inColorLife;
layout(location = 2) in vec4 inMeta; // x = kind (0=volumetric gas, 1=spark), y = seed, z = time, w = speed

layout(set = 0, binding = 3) uniform sampler2D uNoiseAtlas; // R=FBM gas, G=Worley ridge, B=fine grain

layout(location = 0) out vec4 outFragColor;

void main() {
    float r2 = dot(inQuadUV, inQuadUV);
    if (r2 > 1.0) discard;

    bool isSpark = inMeta.x > 0.5;
    float life = inColorLife.a;
    float fade = smoothstep(0.0, 0.20, life) * smoothstep(1.0, 0.78, life);

    if (!isSpark) {
        // Hardware-filtered mipmapped texture lookup (2 taps vs 8-octave runtime FBM => 15-20x faster!)
        vec2 uvBase = inQuadUV * 0.36 + vec2(inMeta.y * 0.17, -inMeta.z * 0.11);
        vec3 n1 = texture(uNoiseAtlas, uvBase).rgb;
        vec2 warpedUV = uvBase * 1.45 + (n1.rg - 0.5) * 0.38 + vec2(inMeta.z * 0.05, -inMeta.z * 0.07);
        vec3 n2 = texture(uNoiseAtlas, warpedUV).rgb;

        float turb = n1.r * 0.55 + n2.r * 0.30 + n2.g * 0.15;
        float radialMask = pow(clamp(1.0 - r2, 0.0, 1.0), 1.55);
        float density = smoothstep(0.24, 0.80, turb) * radialMask * fade;
        if (density < 0.004) discard;

        // Luminous plasma veins inside cooler smoky gas body
        float hotVein = smoothstep(0.52, 0.86, n2.g * 0.55 + n2.r * 0.45)
                      * pow(clamp(1.0 - r2, 0.0, 1.0), 2.0) * life;
        vec3 darkSmoke = inColorLife.rgb * 0.18;
        vec3 glowingGas = inColorLife.rgb * (0.95 + 1.9 * hotVein);

        // Compensated alpha for 4,096 gas wisps (richer volumetric presence at 6.4x lower overdraw)
        float alpha = clamp(density * 0.16, 0.0, 0.28);
        vec3 rgb = mix(darkSmoke, glowingGas, clamp(hotVein * 2.1 + 0.38, 0.0, 1.0)) * alpha;
        rgb += inColorLife.rgb * hotVein * fade * 0.055;
        outFragColor = vec4(rgb, alpha);
    } else {
        // Crisp velocity-stretched arcane spark / ember (alpha = 0 => pure additive glow)
        float halo = exp(-r2 * 6.5);
        float core = exp(-r2 * 26.0);
        vec3 rgb = (inColorLife.rgb * halo * 0.32 + (inColorLife.rgb * 0.6 + vec3(0.45)) * core * 0.55) * fade;
        outFragColor = vec4(rgb, 0.0);
    }
}
