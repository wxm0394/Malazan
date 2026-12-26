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

void main() {
    vec2 ndc = inUV * 2.0 - 1.0;
    vec4 farPt = ubo.inv_view_proj * vec4(ndc, 1.0, 1.0);
    vec3 rayDir = normalize(farPt.xyz / farPt.w - ubo.camera_pos_time.xyz);

    float elev = clamp(rayDir.y, 0.0, 1.0);
    float t = ubo.camera_pos_time.w;

    // Dark Souls choking ash-charcoal overcast storm gradient (oppressive, zero cartoon blue)
    vec3 horizonCol = vec3(0.008, 0.009, 0.013);
    vec3 zenithCol  = vec3(0.001, 0.0015, 0.0025);
    vec3 sky = mix(horizonCol, zenithCol, pow(elev, 0.42));

    // Haunted Darksign / Eclipse Moon: dark umbral core with thin dying-ash/cold-amber corona ring
    vec3 moonDir = normalize(-ubo.sun_dir_intensity.xyz);
    float moonCos = max(dot(rayDir, moonDir), 0.0);
    float eclipseCore = smoothstep(0.9990, 0.9994, moonCos);
    float eclipseRing = smoothstep(0.9984, 0.9991, moonCos) * (1.0 - eclipseCore);
    float eclipseHalo = pow(moonCos, 24.0) * 0.14 + pow(moonCos, 160.0) * 0.42;
    vec3 coronaCol = vec3(0.68, 0.42, 0.24);
    sky += coronaCol * (eclipseHalo + eclipseRing * 2.8);
    sky = mix(sky, vec3(0.001, 0.001, 0.002), eclipseCore);

    // Heavy low-hanging brooding storm clouds choking the sky
    if (rayDir.y > 0.01) {
        vec2 cloudUV = rayDir.xz / (rayDir.y + 0.14) * 0.22 + vec2(t * 0.0025, -t * 0.0018);
        float c1 = texture(uNoiseAtlas, cloudUV).r;
        float c2 = texture(uNoiseAtlas, cloudUV * 2.35 - vec2(t * 0.0035, t * 0.0022)).g;
        float cloud = smoothstep(0.30, 0.72, c1 * 0.70 + c2 * 0.30);
        float rimEdge = smoothstep(0.30, 0.48, c1) * (1.0 - smoothstep(0.48, 0.68, c1));

        vec3 darkCloud = vec3(0.004, 0.005, 0.007);
        vec3 litEdge = vec3(0.16, 0.12, 0.10) * (0.12 + 0.88 * pow(moonCos, 6.0));
        vec3 ashBounce = vec3(0.010, 0.016, 0.022) * (1.0 - elev) * 0.40;
        vec3 cloudCol = darkCloud + litEdge * rimEdge + ashBounce;
        sky = mix(sky, cloudCol, cloud * smoothstep(0.01, 0.14, rayDir.y) * 0.95);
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
            sky = vec3(0.002, 0.0025, 0.004) + vec3(0.18, 0.14, 0.12) * rim * 0.22;
        }
    }

    outColor = vec4(sky, 1.0);
}
