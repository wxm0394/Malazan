#version 450

layout(location = 0) in vec2 inUV;
layout(location = 0) out vec4 outColor;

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

layout(set = 0, binding = 3) uniform sampler2D uNoiseAtlas;

float hash21(vec2 p) {
    p = fract(p * vec2(127.1, 311.7));
    p += dot(p, p + 34.5);
    return fract(p.x * p.y);
}

void main() {
    vec2 ndc = inUV * 2.0 - 1.0;
    vec4 farPt = ubo.inv_view_proj * vec4(ndc, 1.0, 1.0);
    vec3 rayDir = normalize(farPt.xyz / farPt.w - ubo.camera_pos_time.xyz);

    float elev = clamp(rayDir.y, 0.0, 1.0);
    float t = ubo.camera_pos_time.w;

    // Deep Darujhistan brooding midnight gradient
    vec3 horizonCol = vec3(0.010, 0.016, 0.028);
    vec3 zenithCol  = vec3(0.002, 0.003, 0.007);
    vec3 sky = mix(horizonCol, zenithCol, pow(elev, 0.50));

    // Cold silver moonlight disk & restrained atmospheric halo
    vec3 moonDir = normalize(-ubo.sun_dir_intensity.xyz);
    float moonCos = max(dot(rayDir, moonDir), 0.0);
    float moonDisk = smoothstep(0.9992, 0.9997, moonCos);
    float moonHalo = pow(moonCos, 32.0) * 0.24 + pow(moonCos, 220.0) * 0.85;
    sky += vec3(0.56, 0.66, 0.86) * (moonHalo + moonDisk * 3.4);

    // Subtle starfield above horizon
    if (rayDir.y > 0.06) {
        vec2 starGrid = floor(rayDir.xz / max(rayDir.y, 0.08) * 190.0);
        float s = hash21(starGrid);
        float twinkle = 0.65 + 0.35 * sin(t * 2.5 + s * 60.0);
        float star = smoothstep(0.9965, 0.9995, s) * twinkle * smoothstep(0.06, 0.25, rayDir.y);
        sky += vec3(0.68, 0.76, 0.92) * star * 1.2;
    }

    // Brooding storm clouds with tight silver-lit rims
    if (rayDir.y > 0.02) {
        vec2 cloudUV = rayDir.xz / (rayDir.y + 0.16) * 0.24 + vec2(t * 0.003, -t * 0.002);
        float c1 = texture(uNoiseAtlas, cloudUV).r;
        float c2 = texture(uNoiseAtlas, cloudUV * 2.15 - vec2(t * 0.004, t * 0.0025)).g;
        float cloud = smoothstep(0.38, 0.76, c1 * 0.72 + c2 * 0.28);
        float silverEdge = smoothstep(0.38, 0.54, c1) * (1.0 - smoothstep(0.54, 0.72, c1));

        vec3 darkCloud = vec3(0.006, 0.009, 0.016);
        vec3 litEdge = vec3(0.18, 0.26, 0.42) * (0.15 + 0.85 * pow(moonCos, 8.0));
        vec3 cityBounce = vec3(0.016, 0.042, 0.068) * (1.0 - elev) * 0.45;
        vec3 cloudCol = darkCloud + litEdge * silverEdge + cityBounce;
        sky = mix(sky, cloudCol, cloud * smoothstep(0.02, 0.18, rayDir.y) * 0.92);
    }

    // Distant floating obsidian silhouette of Moon's Spawn in the north-west sky
    vec3 msDir = normalize(vec3(-0.34, 0.24, -0.91));
    vec3 msRight = normalize(cross(vec3(0.0, 1.0, 0.0), msDir));
    vec3 msUp = cross(msDir, msRight);
    vec2 msLocal = vec2(dot(rayDir - msDir, msRight), dot(rayDir - msDir, msUp));
    if (dot(rayDir, msDir) > 0.85) {
        float jagged = 0.012 * sin(msLocal.x * 75.0) + 0.007 * cos(msLocal.x * 160.0);
        float topEdge = 0.022 + 0.014 * cos(msLocal.x * 22.0) + jagged;
        float botEdge = -0.055 + abs(msLocal.x) * 0.72 + 0.008 * sin(msLocal.x * 95.0);
        if (abs(msLocal.x) < 0.095 && msLocal.y < topEdge && msLocal.y > botEdge) {
            float rim = smoothstep(0.012, 0.0, abs(msLocal.y - topEdge));
            sky = vec3(0.003, 0.005, 0.009) + vec3(0.14, 0.24, 0.38) * rim * 0.28;
        }
    }

    outColor = vec4(sky, 1.0);
}
