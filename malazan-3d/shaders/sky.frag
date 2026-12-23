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

float hash21(vec2 p) {
    p = fract(p * vec2(127.1, 311.7));
    p += dot(p, p + 34.5);
    return fract(p.x * p.y);
}

float noise2(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    float a = hash21(i);
    float b = hash21(i + vec2(1.0, 0.0));
    float c = hash21(i + vec2(0.0, 1.0));
    float d = hash21(i + vec2(1.0, 1.0));
    return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}

float fbm(vec2 p) {
    float v = 0.0;
    float a = 0.5;
    mat2 rot = mat2(0.80, 0.60, -0.60, 0.80);
    for (int i = 0; i < 5; ++i) {
        v += a * noise2(p);
        p = rot * p * 2.04 + vec2(13.1, 7.7);
        a *= 0.5;
    }
    return v;
}

void main() {
    // Reconstruct world ray direction from fullscreen UV via inverse view-proj
    vec2 ndc = inUV * 2.0 - 1.0;
    vec4 farPt = ubo.inv_view_proj * vec4(ndc, 1.0, 1.0);
    vec3 rayDir = normalize(farPt.xyz / farPt.w - ubo.camera_pos_time.xyz);

    float elev = clamp(rayDir.y, 0.0, 1.0);
    float t = ubo.camera_pos_time.w;

    // Deep Darujhistan midnight gradient
    vec3 horizonCol = vec3(0.022, 0.048, 0.088);
    vec3 zenithCol  = vec3(0.004, 0.009, 0.022);
    vec3 sky = mix(horizonCol, zenithCol, pow(elev, 0.55));

    // Moonlight disk & atmospheric halo
    vec3 moonDir = normalize(-ubo.sun_dir_intensity.xyz);
    float moonCos = max(dot(rayDir, moonDir), 0.0);
    float moonDisk = smoothstep(0.9991, 0.9996, moonCos);
    float moonHalo = pow(moonCos, 24.0) * 0.45 + pow(moonCos, 180.0) * 1.4;
    sky += vec3(0.65, 0.78, 1.0) * (moonHalo + moonDisk * 5.0);

    // Subtle starfield above horizon
    if (rayDir.y > 0.06) {
        vec2 starGrid = floor(rayDir.xz / max(rayDir.y, 0.08) * 190.0);
        float s = hash21(starGrid);
        float twinkle = 0.65 + 0.35 * sin(t * 2.5 + s * 60.0);
        float star = smoothstep(0.9965, 0.9995, s) * twinkle * smoothstep(0.06, 0.25, rayDir.y);
        sky += vec3(0.75, 0.85, 1.0) * star * 1.8;
    }

    // Drifting FBM storm clouds silver-lined by moonlight & city blue-fire glow
    if (rayDir.y > 0.02) {
        vec2 cloudUV = rayDir.xz / (rayDir.y + 0.16) * 1.35 + vec2(t * 0.012, -t * 0.008);
        float c1 = fbm(cloudUV);
        float c2 = fbm(cloudUV * 2.1 - vec2(t * 0.018, t * 0.010));
        float cloud = smoothstep(0.42, 0.78, c1 * 0.72 + c2 * 0.28);
        float silverEdge = smoothstep(0.38, 0.56, c1) * (1.0 - smoothstep(0.56, 0.78, c1));

        vec3 darkCloud = vec3(0.014, 0.024, 0.045);
        vec3 litEdge = vec3(0.35, 0.52, 0.80) * (0.25 + 0.95 * pow(moonCos, 6.0));
        // Subtle blue-fire city bounce on low clouds
        vec3 cityBounce = vec3(0.04, 0.18, 0.28) * (1.0 - elev) * 0.65;
        vec3 cloudCol = darkCloud + litEdge * silverEdge + cityBounce;
        sky = mix(sky, cloudCol, cloud * smoothstep(0.02, 0.18, rayDir.y) * 0.88);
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
            // Obsidian fortress silhouette with faint emerald/azure rim
            float rim = smoothstep(0.012, 0.0, abs(msLocal.y - topEdge));
            sky = vec3(0.006, 0.009, 0.016) + vec3(0.18, 0.34, 0.55) * rim * 0.35;
        }
    }

    outColor = vec4(sky, 1.0);
}
