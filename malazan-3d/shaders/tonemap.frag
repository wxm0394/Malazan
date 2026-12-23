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
} pc;

vec3 acesFilmic(vec3 x) {
    const float a = 2.51;
    const float b = 0.03;
    const float c = 2.43;
    const float d = 0.59;
    const float e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

void main() {
    vec3 hdr = texture(uHdrScene, inUV).rgb;
    vec3 bloom = texture(uBloomTex, inUV).rgb;
    vec3 combined = (hdr + bloom * pc.bloom_strength) * pc.exposure;

    vec3 mapped = acesFilmic(combined);

    // Subtle dark-fantasy vignette
    vec2 centered = inUV * 2.0 - 1.0;
    float vignette = 1.0 - dot(centered, centered) * 0.16;
    mapped *= clamp(vignette, 0.65, 1.0);

    // Swapchain is SRGB, so hardware applies linear -> sRGB conversion automatically
    outColor = vec4(mapped, 1.0);
}
