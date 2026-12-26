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
layout(set = 0, binding = 3) uniform sampler2D uNoiseAtlas;   // R=FBM, G=Worley, B=grain, A=puddle
layout(set = 0, binding = 4) uniform sampler2D uCobbleAlbedo; // sRGB albedo + mortar AO
layout(set = 0, binding = 5) uniform sampler2D uCobbleNormal; // tangent normal XY + roughness + puddle
layout(set = 0, binding = 6) uniform sampler2D uStoneAlbedo;  // sRGB limestone + crevice AO
layout(set = 0, binding = 7) uniform sampler2D uStoneNormal;  // tangent normal XY + roughness + wear
layout(set = 0, binding = 9)  uniform sampler2D uGltfAlbedo[5];     // Per-slot glTF 2.0 baseColor sRGB textures
layout(set = 0, binding = 10) uniform sampler2D uGltfNormal[5];     // Per-slot glTF 2.0 tangent-space normals
layout(set = 0, binding = 11) uniform sampler2D uGltfMetalRough[5]; // Per-slot glTF 2.0 metallicRoughness (G=rough, B=metal)

layout(location = 0) out vec4 outFragColor;

const float PI = 3.14159265359;

float hash21(vec2 p) {
    p = fract(p * vec2(127.1, 311.7));
    p += dot(p, p + 34.5);
    return fract(p.x * p.y);
}

// 9-tap rotated Vogel-disk PCF soft shadows (nearly identical penumbra to 16-tap at 44% lower bandwidth)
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
    const int kSamples = 9;
    const float kGoldenAngle = 2.39996323;
    const float kRadius = 2.5;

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
    if (preset == 1u) return vec3(0.54, 0.16, 0.92);
    if (preset == 2u) return vec3(0.95, 0.34, 0.08);
    return vec3(0.12, 0.68, 0.92);
}

void main() {
    vec3 albedo = inColor.rgb;
    vec3 N = normalize(inNormal);
    float roughness = clamp(inMaterial.x, 0.05, 0.98);
    float metallic = clamp(inMaterial.y, 0.0, 1.0);
    float emissive = inMaterial.z;
    float tag = inMaterial.w;
    float ao = 1.0;

    // 1. Dark Souls weathered damp basalt cobblestones (fine scale, gritty crevices, restrained puddles)
    if (abs(tag - 1.0) < 0.25) {
        vec2 tileUV = inWorldPos.xz * 0.58;
        vec4 albAo = texture(uCobbleAlbedo, tileUV);
        vec4 nrmRgh = texture(uCobbleNormal, tileUV);
        float macroGrime = texture(uNoiseAtlas, inWorldPos.xz * 0.06 + vec2(0.17, 0.43)).r;
        float macroPuddle = texture(uNoiseAtlas, inWorldPos.xz * 0.045 + vec2(0.17, 0.43)).a;
        float puddle = smoothstep(0.56, 0.80, macroPuddle * 0.65 + nrmRgh.a * 0.35);

        vec2 nXY = (nrmRgh.rg * 2.0 - 1.0) * 1.15;
        vec3 stoneN = normalize(vec3(nXY.x, 1.0, nXY.y));
        N = normalize(mix(stoneN, vec3(0.0, 1.0, 0.0), puddle * 0.85));

        albedo = albAo.rgb * mix(0.42, 0.20, puddle) * mix(0.72, 1.05, macroGrime);
        roughness = clamp(mix(max(nrmRgh.b, 0.62), 0.16, puddle), 0.16, 0.96);
        ao *= albAo.a * 0.78;

        float rCenter = length(inWorldPos.xz);
        ao *= smoothstep(3.4, 4.5, rCenter) * 0.45 + 0.55;
    }
    // 2. Dark Souls weathered gothic ash-stone masonry
    else if (abs(tag - 2.0) < 0.25) {
        vec3 absN = abs(N);
        vec2 projUV = (absN.y > 0.65)
            ? inWorldPos.xz * 0.48
            : ((absN.x > absN.z) ? inWorldPos.zy : inWorldPos.xy) * 0.48;

        vec4 albAo = texture(uStoneAlbedo, projUV);
        vec4 nrmRgh = texture(uStoneNormal, projUV);
        float grime = texture(uNoiseAtlas, inWorldPos.xz * 0.09 + inWorldPos.y * 0.08).r;

        float dampBase = smoothstep(0.0, 2.20, inWorldPos.y);
        albedo = mix(albedo * 0.32, albedo * albAo.rgb * 0.88, 0.80) * mix(0.32, 0.82, dampBase) * mix(0.78, 1.04, grime);
        roughness = clamp(mix(0.48, max(nrmRgh.b, 0.68), dampBase), 0.34, 0.96);
        ao *= albAo.a * mix(0.28, 0.90, smoothstep(0.0, 1.2, inWorldPos.y));

        vec2 nXY = (nrmRgh.rg * 2.0 - 1.0) * 0.52;
        vec3 upRef = (abs(N.y) < 0.95) ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
        vec3 T = normalize(cross(upRef, N));
        vec3 B = cross(N, T);
        N = normalize(N + T * nXY.x + B * nXY.y);
    }
    // 3. Per-slot Textured glTF 2.0 PBR assets (tag in [4..8]): BaseColor + Normal + ORM (constant indices for MoltenVK)
    else if (tag >= 3.75 && tag <= 8.25) {
        int slot = clamp(int(floor(tag + 0.5)) - 4, 0, 4);
        vec4 texCol = vec4(1.0);
        vec4 mrSample = vec4(1.0);
        vec3 mapN = vec3(0.0, 0.0, 1.0);
        if (slot == 0) {
            texCol   = texture(uGltfAlbedo[0], inUV);
            mrSample = texture(uGltfMetalRough[0], inUV);
            mapN     = texture(uGltfNormal[0], inUV).xyz * 2.0 - 1.0;
        } else if (slot == 1) {
            texCol   = texture(uGltfAlbedo[1], inUV);
            mrSample = texture(uGltfMetalRough[1], inUV);
            mapN     = texture(uGltfNormal[1], inUV).xyz * 2.0 - 1.0;
        } else if (slot == 2) {
            texCol   = texture(uGltfAlbedo[2], inUV);
            mrSample = texture(uGltfMetalRough[2], inUV);
            mapN     = texture(uGltfNormal[2], inUV).xyz * 2.0 - 1.0;
        } else if (slot == 3) {
            texCol   = texture(uGltfAlbedo[3], inUV);
            mrSample = texture(uGltfMetalRough[3], inUV);
            mapN     = texture(uGltfNormal[3], inUV).xyz * 2.0 - 1.0;
        } else {
            texCol   = texture(uGltfAlbedo[4], inUV);
            mrSample = texture(uGltfMetalRough[4], inUV);
            mapN     = texture(uGltfNormal[4], inUV).xyz * 2.0 - 1.0;
        }
        albedo *= texCol.rgb;
        roughness = clamp(roughness * mrSample.g, 0.08, 0.98);
        metallic  = clamp(metallic  * mrSample.b, 0.0,  1.0);
        vec3 dp1 = dFdx(inWorldPos);
        vec3 dp2 = dFdy(inWorldPos);
        vec2 duv1 = dFdx(inUV);
        vec2 duv2 = dFdy(inUV);
        vec3 dp2perp = cross(dp2, N);
        vec3 dp1perp = cross(N, dp1);
        vec3 T = dp2perp * duv1.x + dp1perp * duv2.x;
        vec3 B = dp2perp * duv1.y + dp1perp * duv2.y;
        float invmax = inversesqrt(max(dot(T, T), dot(B, B)) + 1e-8);
        if (invmax < 1e3) {
            mat3 TBN = mat3(T * invmax, B * invmax, N);
            N = normalize(TBN * mapN);
        }

        float micro = texture(uNoiseAtlas, inWorldPos.xz * 0.72 + inWorldPos.y * 0.55).b;
        float grime = texture(uNoiseAtlas, inWorldPos.xz * 0.22 + inWorldPos.y * 0.30).r;
        roughness = clamp(roughness + (micro - 0.5) * 0.06 + (1.0 - grime) * 0.04, 0.05, 0.98);
        ao *= mix(0.80, 1.0, micro * 0.5 + grime * 0.5);
    }
    // 4. Untextured glTF 2.0 / Hero PBR armor & weapons (tag == 0): weathered metal/leather micro-wear
    else if (tag < 0.25) {
        vec3 noiseSample = texture(uNoiseAtlas, inWorldPos.xz * 0.85 + inWorldPos.y * 0.65).rgb;
        float micro = noiseSample.b;
        float wear = noiseSample.g;
        albedo *= mix(0.78, 1.04, micro * 0.6 + wear * 0.4);
        roughness = clamp(roughness + (micro - 0.5) * 0.14 + (0.5 - wear) * 0.08, 0.10, 0.98);
        ao *= mix(0.74, 1.0, micro);
    }

    vec3 V = normalize(ubo.camera_pos_time.xyz - inWorldPos);
    vec3 F0 = mix(vec3(0.04), albedo, metallic);

    vec3 Lo = vec3(0.0);

    // Directional moonlight with 9-tap Vogel-disk PCF soft shadows
    vec3 moonL = normalize(-ubo.sun_dir_intensity.xyz);
    float shadow = sampleSoftShadow(inShadowCoord, N, moonL);
    vec3 moonRad = ubo.sun_color_ambient.rgb * ubo.sun_dir_intensity.w * shadow;
    Lo += evalPBR(N, V, moonL, moonRad, albedo, roughness, metallic, F0);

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
            float atten = (window * window) / (dist * dist + 0.55);
            Lo += evalPBR(N, V, L, lightCol * intensity * atten, albedo, roughness, metallic, F0);
        }
    }

    // Restrained low-lying Darujhistan ground mist (subtle atmosphere without washing out shadows)
    vec3 volumetricMist = vec3(0.0);
    float marchDist = min(rayLen, 24.0);
    const int kSteps = 5;
    float stepLen = marchDist / float(kSteps);
    float jitter = hash21(gl_FragCoord.xy + fract(ubo.camera_pos_time.w));
    float t = ubo.camera_pos_time.w;
    uint mistLights = min(lightCount, 5u);

    for (int s = 0; s < kSteps; ++s) {
        float d = (float(s) + jitter) * stepLen;
        vec3 p = ubo.camera_pos_time.xyz + rayUnit * d;
        float hFade = exp(-max(p.y - 0.08, 0.0) * 0.72);
        if (hFade < 0.03) continue;

        float wisp = texture(uNoiseAtlas, p.xz * 0.052 + vec2(t * 0.020, -t * 0.014) + p.y * 0.06).r;
        float density = smoothstep(0.36, 0.84, wisp) * hFade * 0.0085;

        vec3 inScatter = ubo.sun_color_ambient.rgb * 0.025;
        for (uint i = 0u; i < mistLights; ++i) {
            vec3 lp = ubo.lights[i].position_radius.xyz;
            vec3 dv = lp - p;
            float distSq = dot(dv, dv);
            float lrad = ubo.lights[i].position_radius.w;
            if (distSq < lrad * lrad) {
                float att = 1.0 / (distSq + 1.8);
                inScatter += ubo.lights[i].color_intensity.rgb * ubo.lights[i].color_intensity.w * att * 0.042;
            }
        }
        volumetricMist += inScatter * density * stepLen;
    }

    // Deep chiaroscuro night ambient + restrained wet specular sky reflection + moonlight silhouette rim
    float hemi = N.y * 0.5 + 0.5;
    vec3 ambient = mix(vec3(0.004, 0.005, 0.009), ubo.sun_color_ambient.rgb * 0.065, hemi) * albedo * ao;
    vec3 R = reflect(-V, N);
    float NdotV = max(dot(N, V), 0.0);
    float specFresnel = pow(1.0 - NdotV, 4.0);
    vec3 envSpec = mix(vec3(0.005, 0.008, 0.015), vec3(0.042, 0.062, 0.105), clamp(R.y * 0.5 + 0.5, 0.0, 1.0))
                 * (1.0 - roughness) * (1.0 - roughness) * (0.20 + 0.80 * specFresnel) * ao;
    vec3 moonRim = ubo.sun_color_ambient.rgb * pow(1.0 - NdotV, 4.5) * (0.30 + 0.70 * hemi) * (0.045 + 0.055 * metallic) * ao;

    vec3 color = ambient + envSpec + moonRim + Lo;

    if (emissive > 0.01) {
        vec3 emCol = (abs(tag - 3.0) < 0.25) ? presetCoreTint(ubo.light_count_preset.y) : albedo;
        color += emCol * emissive;
    }

    float heightFactor = exp(-max(inWorldPos.y, 0.0) * 0.18);
    float fogAmount = 1.0 - exp(-rayLen * ubo.fog_color_density.w * (0.45 + 0.55 * heightFactor));
    color = mix(color, ubo.fog_color_density.rgb, clamp(fogAmount, 0.0, 0.92));
    color += volumetricMist;

    outFragColor = vec4(color, 1.0);
}
