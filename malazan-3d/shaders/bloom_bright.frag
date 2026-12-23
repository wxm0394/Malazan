#version 450

layout(location = 0) in vec2 inUV;
layout(location = 0) out vec4 outBright;

layout(set = 0, binding = 0) uniform sampler2D uHdrScene;

layout(push_constant) uniform PostPush {
    float exposure;
    float bloom_strength;
    float threshold;
    int horizontal;
} pc;

void main() {
    vec3 color = texture(uHdrScene, inUV).rgb;
    float luma = dot(color, vec3(0.2126, 0.7152, 0.0722));
    // Soft-knee bright pass so magic bloom transitions smoothly without harsh banding
    float knee = pc.threshold * 0.45;
    float soft = clamp(luma - pc.threshold + knee, 0.0, 2.0 * knee);
    soft = (soft * soft) / max(4.0 * knee, 0.0001);
    float contrib = max(soft, luma - pc.threshold) / max(luma, 0.0001);
    outBright = vec4(color * max(contrib, 0.0), 1.0);
}
