#version 450

layout(location = 0) in vec3 inWorldPos;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUV;
layout(location = 3) in vec4 inColor;
layout(location = 4) in vec4 inMaterial;
layout(location = 5) in vec4 inShadowCoord;

struct DynamicLight {
    vec4 position_radius;
    vec4 color_intensity;
};

layout(set = 0, binding = 0) uniform SceneUBO {
    mat4 view;
    mat4 proj;
    mat4 view_proj;
    mat4 inv_view_proj;
    mat4 light_view_proj;
    vec4 camera_pos_time;
    vec4 sun_dir_intensity;
    vec4 sun_color_ambient;
    vec4 fog_color_density;
    uvec4 light_count_preset;
    DynamicLight lights[16];
} ubo;

layout(set = 0, binding = 2) uniform sampler2D uShadowMap;

layout(location = 0) out vec4 outFragColor;

const float PI = 3.14159265359;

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

float fbm2(vec2 p) {
    float v = 0.0;
    float a = 0.5;
    mat2 rot = mat2(0.80, 0.60, -0.60, 0.80);
    for (int i = 0; i < 4; ++i) {
        v += a * noise2(p);
        p = rot * p * 2.05 + vec2(7.3, 11.9);
        a *= 0.5;
    }
    return v;
}

// Staggered medieval cobblestone height function for crisp normal perturbation
float cobbleHeight(vec2 p, out float mortarMask, out float stoneId) {
    vec2 q = p * vec2(1.05, 1.55);
    float row = floor(q.y);
    q.x += mod(row, 2.0) * 0.5 + 0.12 * sin(row * 3.7);
    vec2 cell = floor(q);
    vec2 f = fract(q);
    stoneId = hash21(cell);

    // Organic chipped edge warp
    vec2 warp = (vec2(noise2(p * 4.2), noise2(p * 4.2 + 19.3)) - 0.5) * 0.14;
    vec2 d = min(f + warp, 1.0 - f - warp);
    mortarMask = smoothstep(0.04, 0.12, min(d.x, d.y));

    float dome = sqrt(clamp(1.0 - dot((f - 0.5) * 1.45, (f - 0.5) * 1.45), 0.0, 1.0));
    float micro = fbm2(p * 5.5 + stoneId * 17.0);
    return mortarMask * (0.45 + 0.35 * dome + 0.20 * micro);
}

// 16-tap rotated Vogel-disk PCF soft shadows (next-gen crisp-near / soft-far penumbra)
float sampleSoftShadow(vec4 shadowCoord, vec3 N, vec3 L) {
    vec3 proj = shadowCoord.xyz / max(shadowCoord.w, 0.0001);
    vec2 uv = proj.xy * 0.5 + 0.5;
    if (uv.x < 0.002 || uv.x > 0.998 || uv.y < 0.002 || uv.y > 0.998 || proj.z > 1.0 || proj.z < 0.0) {
        return 1.0;
    }

    float ndotl = max(dot(N, L), 0.0);
    float bias = max(0.0006, 0.0028 * (1.0 - ndotl));
    vec2 texel = 1.0 / vec2(textureSize(uShadowMap, 0));
    float angle = hash21(gl_FragCoord.xy) * 6.2831853;
    float s = sin(angle), c = cos(angle);
    mat2 rot = mat2(c, -s, s, c);

    float lit = 0.0;
    const int kSamples = 16;
    const float kGoldenAngle = 2.39996323;
    const float kRadius = 2.8;

    for (int i = 0; i < kSamples; ++i) {
        float r = sqrt((float(i) + 0.5) / float(kSamples)) * kRadius;
        float theta = float(i) * kGoldenAngle;
        vec2 offset = rot * (vec2(cos(theta), sin(theta)) * r) * texel;
        float mapDepth = texture(uShadowMap, uv + offset).r;
        lit += (proj.z - bias <= mapDepth) ? 1.0 : 0.0;
    }
    return lit / float(kSamples);
}

float distributionGGX(vec3 N, vec3 H, float roughness) {
    float a = roughness * roughness;
    float a2 = a * a;
    float NdotH = max(dot(N, H), 0.0);
    float denom = (NdotH * NdotH * (a2 - 1.0) + 1.0);
    return a2 / max(PI * denom * denom, 0.0001);
}

float geometrySchlickGGX(float NdotV, float roughness) {
    float r = roughness + 1.0;
    float k = (r * r) / 8.0;
    return NdotV / max(NdotV * (1.0 - k) + k, 0.0001);
}

float geometrySmith(vec3 N, vec3 V, vec3 L, float roughness) {
    return geometrySchlickGGX(max(dot(N, V), 0.0), roughness) *
           geometrySchlickGGX(max(dot(N, L), 0.0), roughness);
}

vec3 fresnelSchlick(float cosTheta, vec3 F0) {
    return F0 + (1.0 - F0) * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}

vec3 evalPBR(vec3 N, vec3 V, vec3 L, vec3 radiance, vec3 albedo, float roughness, float metallic, vec3 F0) {
    vec3 H = normalize(V + L);
    float NDF = distributionGGX(N, H, roughness);
    float G = geometrySmith(N, V, L, roughness);
    vec3 F = fresnelSchlick(max(dot(H, V), 0.0), F0);

    vec3 kD = (vec3(1.0) - F) * (1.0 - metallic);
    float NdotL = max(dot(N, L), 0.0);
    vec3 specular = (NDF * G * F) / max(4.0 * max(dot(N, V), 0.0) * NdotL, 0.001);
    return (kD * albedo / PI + specular) * radiance * NdotL;
}

vec3 presetCoreTint(uint preset) {
    if (preset == 1u) return vec3(0.58, 0.14, 1.00);
    if (preset == 2u) return vec3(1.00, 0.34, 0.06);
    return vec3(0.10, 0.78, 1.00);
}

void main() {
    vec3 albedo = inColor.rgb;
    vec3 N = normalize(inNormal);
    float roughness = clamp(inMaterial.x, 0.05, 0.98);
    float metallic = clamp(inMaterial.y, 0.0, 1.0);
    float emissive = inMaterial.z;
    float tag = inMaterial.w;
    float ao = 1.0;

    // 1. Staggered medieval wet cobblestones with bump-mapped relief & rain puddles
    if (abs(tag - 1.0) < 0.25) {
        float mortar, sid;
        float hC = cobbleHeight(inWorldPos.xz, mortar, sid);
        float mTmp, sTmp;
        float eps = 0.025;
        float hX = cobbleHeight(inWorldPos.xz + vec2(eps, 0.0), mTmp, sTmp);
        float hZ = cobbleHeight(inWorldPos.xz + vec2(0.0, eps), mTmp, sTmp);

        // Organic rain puddle mask
        float puddleNoise = fbm2(inWorldPos.xz * 0.22 + vec2(3.1, 7.4));
        float puddle = smoothstep(0.52, 0.68, puddleNoise);

        // Blend stone normal toward flat mirror normal inside puddles
        vec3 stoneN = normalize(vec3((hC - hX) * 5.2, 1.0, (hC - hZ) * 5.2));
        N = normalize(mix(stoneN, vec3(0.0, 1.0, 0.0), puddle * 0.92));

        vec3 mortarCol = vec3(0.035, 0.042, 0.055);
        vec3 stoneCol = mix(vec3(0.10, 0.115, 0.145), vec3(0.19, 0.20, 0.23), sid);
        albedo = mix(mortarCol, stoneCol, mortar);
        albedo *= mix(1.0, 0.58, puddle); // wet stone darkens naturally

        roughness = mix(0.84, mix(0.46, 0.07, puddle), mortar);
        ao *= mix(0.45, 1.0, mortar);

        // Ground contact AO near central dais & colonnade pillars
        float rCenter = length(inWorldPos.xz);
        ao *= smoothstep(3.4, 4.4, rCenter) * 0.45 + 0.55;
    }
    // 2. Smooth triplanar weathered gothic limestone (zero blocky pixelation)
    else if (abs(tag - 2.0) < 0.25) {
        vec3 blendW = abs(N);
        blendW = blendW / max(blendW.x + blendW.y + blendW.z, 0.001);
        float nXY = fbm2(inWorldPos.xy * 1.15);
        float nYZ = fbm2(inWorldPos.yz * 1.15);
        float nXZ = fbm2(inWorldPos.xz * 1.15);
        float stoneFbm = nYZ * blendW.x + nXZ * blendW.y + nXY * blendW.z;

        float detailFbm = fbm2(inWorldPos.xz * 3.8 + inWorldPos.y * 2.2);
        // Darkened damp base near ground level (contact grime + moisture)
        float dampBase = smoothstep(0.0, 1.35, inWorldPos.y);
        albedo *= mix(0.48, 0.78 + 0.34 * stoneFbm, dampBase);
        roughness = clamp(mix(0.32, 0.78, dampBase) + (detailFbm - 0.5) * 0.22, 0.20, 0.92);
        ao *= mix(0.42, 1.0, smoothstep(0.0, 0.85, inWorldPos.y));

        // Perturb stone normal subtly along tangent space
        vec3 grad = vec3(stoneFbm - 0.5, (detailFbm - 0.5) * 0.5, (nXY - nYZ) * 0.6);
        N = normalize(N + grad * 0.22);
    }

    vec3 V = normalize(ubo.camera_pos_time.xyz - inWorldPos);
    vec3 F0 = mix(vec3(0.04), albedo, metallic);

    vec3 Lo = vec3(0.0);

    // Directional moonlight with 16-tap PCF real-time soft shadows
    vec3 moonL = normalize(-ubo.sun_dir_intensity.xyz);
    float shadow = sampleSoftShadow(inShadowCoord, N, moonL);
    vec3 moonRad = ubo.sun_color_ambient.rgb * ubo.sun_dir_intensity.w * shadow;
    Lo += evalPBR(N, V, moonL, moonRad, albedo, roughness, metallic, F0);

    // Multi-light real-time dynamic illumination + 10-step raymarched rolling ground mist
    uint lightCount = min(ubo.light_count_preset.x, 16u);
    vec3 rayVec = inWorldPos - ubo.camera_pos_time.xyz;
    float rayLen = length(rayVec);
    vec3 rayUnit = rayVec / max(rayLen, 0.0001);

    for (uint i = 0u; i < lightCount; ++i) {
        vec3 lightPos = ubo.lights[i].position_radius.xyz;
        float radius = max(ubo.lights[i].position_radius.w, 0.1);
        vec3 lightCol = ubo.lights[i].color_intensity.rgb;
        float intensity = ubo.lights[i].color_intensity.w;

        vec3 toLight = lightPos - inWorldPos;
        float dist = length(toLight);
        if (dist < radius) {
            vec3 L = toLight / max(dist, 0.0001);
            float window = clamp(1.0 - pow(dist / radius, 4.0), 0.0, 1.0);
            float atten = (window * window) / (dist * dist + 0.45);
            Lo += evalPBR(N, V, L, lightCol * intensity * atten, albedo, roughness, metallic, F0);
        }
    }

    // Raymarched 3D swirling Darujhistan ground mist illuminated by dynamic blue-fire & Warren lights
    vec3 volumetricMist = vec3(0.0);
    float marchDist = min(rayLen, 28.0);
    const int kSteps = 10;
    float stepLen = marchDist / float(kSteps);
    float jitter = hash21(gl_FragCoord.xy + fract(ubo.camera_pos_time.w));
    float t = ubo.camera_pos_time.w;

    for (int s = 0; s < kSteps; ++s) {
        float d = (float(s) + jitter) * stepLen;
        vec3 p = ubo.camera_pos_time.xyz + rayUnit * d;
        float hFade = exp(-max(p.y - 0.2, 0.0) * 0.42);
        if (hFade < 0.02) continue;

        float wisp = fbm2(p.xz * 0.24 + vec2(t * 0.14, -t * 0.09) + p.y * 0.35);
        float density = smoothstep(0.30, 0.82, wisp) * hFade * 0.026;

        vec3 inScatter = ubo.sun_color_ambient.rgb * 0.08;
        for (uint i = 0u; i < min(lightCount, 6u); ++i) {
            vec3 lp = ubo.lights[i].position_radius.xyz;
            float ldist = length(lp - p);
            float lrad = ubo.lights[i].position_radius.w;
            if (ldist < lrad) {
                float att = 1.0 / (ldist * ldist + 1.2);
                inScatter += ubo.lights[i].color_intensity.rgb * ubo.lights[i].color_intensity.w * att * 0.11;
            }
        }
        volumetricMist += inScatter * density * stepLen;
    }

    // Hemisphere night sky ambient modulated by contact AO + wet specular sky reflection
    float hemi = N.y * 0.5 + 0.5;
    vec3 ambient = mix(vec3(0.014, 0.020, 0.036), ubo.sun_color_ambient.rgb * 0.20, hemi) * albedo * ao;
    vec3 R = reflect(-V, N);
    float specFresnel = pow(1.0 - max(dot(N, V), 0.0), 4.0);
    vec3 envSpec = mix(vec3(0.02, 0.05, 0.09), vec3(0.14, 0.24, 0.42), clamp(R.y * 0.5 + 0.5, 0.0, 1.0))
                 * (1.0 - roughness) * (1.0 - roughness) * (0.25 + 0.75 * specFresnel) * ao;

    vec3 color = ambient + envSpec + Lo;

    // Emissive surfaces (lantern gas orbs + Warren Rift core)
    if (emissive > 0.01) {
        vec3 emCol = (abs(tag - 3.0) < 0.25) ? presetCoreTint(ubo.light_count_preset.y) : albedo;
        color += emCol * emissive;
    }

    // Distance atmospheric night haze + raymarched volumetric mist
    float heightFactor = exp(-max(inWorldPos.y, 0.0) * 0.14);
    float fogAmount = 1.0 - exp(-rayLen * ubo.fog_color_density.w * (0.50 + 0.50 * heightFactor));
    color = mix(color, ubo.fog_color_density.rgb, clamp(fogAmount, 0.0, 0.90));
    color += volumetricMist;

    outFragColor = vec4(color, 1.0);
}
