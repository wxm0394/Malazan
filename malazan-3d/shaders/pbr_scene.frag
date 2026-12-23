#version 450

layout(location = 0) in vec3 inWorldPos;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUV;
layout(location = 3) in vec4 inColor;
layout(location = 4) in vec4 inMaterial;

struct DynamicLight {
    vec4 position_radius;
    vec4 color_intensity;
};

layout(set = 0, binding = 0) uniform SceneUBO {
    mat4 view;
    mat4 proj;
    mat4 view_proj;
    vec4 camera_pos_time;
    vec4 sun_dir_intensity;
    vec4 sun_color_ambient;
    vec4 fog_color_density;
    uvec4 light_count_preset;
    DynamicLight lights[16];
} ubo;

layout(location = 0) out vec4 outFragColor;

const float PI = 3.14159265359;

float hash21(vec2 p) {
    p = fract(p * vec2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
}

float distributionGGX(vec3 N, vec3 H, float roughness) {
    float a = roughness * roughness;
    float a2 = a * a;
    float NdotH = max(dot(N, H), 0.0);
    float NdotH2 = NdotH * NdotH;
    float denom = (NdotH2 * (a2 - 1.0) + 1.0);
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

    vec3 kS = F;
    vec3 kD = (vec3(1.0) - kS) * (1.0 - metallic);
    float NdotL = max(dot(N, L), 0.0);
    vec3 specular = (NDF * G * F) / max(4.0 * max(dot(N, V), 0.0) * NdotL, 0.001);
    return (kD * albedo / PI + specular) * radiance * NdotL;
}

vec3 presetCoreTint(uint preset) {
    if (preset == 1u) return vec3(0.62, 0.16, 1.00); // Meanas Shadow
    if (preset == 2u) return vec3(1.00, 0.36, 0.08); // Telas Firestorm
    return vec3(0.16, 0.84, 1.00);                   // Darujhistan Blue-Fire Gas
}

void main() {
    vec3 albedo = inColor.rgb;
    vec3 N = normalize(inNormal);
    float roughness = clamp(inMaterial.x, 0.05, 0.98);
    float metallic = clamp(inMaterial.y, 0.0, 1.0);
    float emissive = inMaterial.z;
    float tag = inMaterial.w;

    // Procedural wet Darujhistan cobblestone PBR detail on ground plaza (tag == 1)
    if (abs(tag - 1.0) < 0.25) {
        vec2 tile = inWorldPos.xz * 1.15;
        vec2 cell = floor(tile);
        vec2 f = fract(tile);
        float mortar = smoothstep(0.04, 0.09, f.x) * smoothstep(0.04, 0.09, 1.0 - f.x) *
                       smoothstep(0.04, 0.09, f.y) * smoothstep(0.04, 0.09, 1.0 - f.y);
        float rnd = hash21(cell);
        float puddle = smoothstep(0.52, 0.85, sin(inWorldPos.x * 0.28) * cos(inWorldPos.z * 0.31) * 0.5 + 0.5);
        albedo *= mix(0.45, 0.88 + 0.24 * rnd, mortar);
        roughness = mix(0.72, mix(0.36, 0.10, puddle), mortar);
        // Subtle bevel normal perturbation
        vec2 bevel = (f - 0.5) * (1.0 - mortar) * 0.32;
        N = normalize(vec3(bevel.x, 1.0, bevel.y));
    } else if (abs(tag - 2.0) < 0.25) {
        // Carved stone masonry micro-variation
        float grain = hash21(floor(inWorldPos.xz * 4.0 + inWorldPos.y * 3.0));
        albedo *= 0.88 + 0.22 * grain;
        roughness = clamp(roughness + (grain - 0.5) * 0.14, 0.25, 0.92);
    }

    vec3 V = normalize(ubo.camera_pos_time.xyz - inWorldPos);
    vec3 F0 = mix(vec3(0.04), albedo, metallic);

    vec3 Lo = vec3(0.0);

    // Directional moonlight key light
    vec3 moonL = normalize(-ubo.sun_dir_intensity.xyz);
    vec3 moonRad = ubo.sun_color_ambient.rgb * ubo.sun_dir_intensity.w;
    Lo += evalPBR(N, V, moonL, moonRad, albedo, roughness, metallic, F0);

    // Multi-light real-time dynamic illumination (blue-fire lanterns + Warren spell orbs + burst flash)
    uint lightCount = min(ubo.light_count_preset.x, 16u);
    vec3 volumetricScatter = vec3(0.0);
    vec3 rayDir = inWorldPos - ubo.camera_pos_time.xyz;
    float rayLen = length(rayDir);
    vec3 rayUnit = rayDir / max(rayLen, 0.0001);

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
            float atten = (window * window) / (dist * dist + 0.35);
            Lo += evalPBR(N, V, L, lightCol * intensity * atten, albedo, roughness, metallic, F0);
        }

        // Analytic single-scattering halo along camera ray for moody volumetric fog glow
        vec3 camToLight = lightPos - ubo.camera_pos_time.xyz;
        float tClosest = clamp(dot(camToLight, rayUnit), 0.0, rayLen);
        vec3 closestPt = ubo.camera_pos_time.xyz + rayUnit * tClosest;
        float dLine = length(lightPos - closestPt);
        float scatter = (intensity * 0.0055) / (dLine * dLine + 0.85);
        volumetricScatter += lightCol * scatter * smoothstep(radius * 1.4, 0.0, dLine);
    }

    // Hemisphere night sky ambient + rim
    float hemi = N.y * 0.5 + 0.5;
    vec3 ambient = mix(vec3(0.02, 0.03, 0.05), ubo.sun_color_ambient.rgb * 0.25, hemi) * albedo * (1.0 - metallic * 0.5);
    vec3 color = ambient + Lo;

    // Emissive surfaces (lantern gas orbs + Warren Rift core)
    if (emissive > 0.01) {
        vec3 emCol = (abs(tag - 3.0) < 0.25) ? presetCoreTint(ubo.light_count_preset.y) : albedo;
        color += emCol * emissive;
    }

    // Height-exponential night fog + volumetric light scattering
    float heightFactor = exp(-max(inWorldPos.y, 0.0) * 0.12);
    float fogAmount = 1.0 - exp(-rayLen * ubo.fog_color_density.w * (0.55 + 0.45 * heightFactor));
    color = mix(color, ubo.fog_color_density.rgb, clamp(fogAmount, 0.0, 0.92));
    color += volumetricScatter;

    outFragColor = vec4(color, 1.0);
}
