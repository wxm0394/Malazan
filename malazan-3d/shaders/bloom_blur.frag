#version 450

layout(location = 0) in vec2 inUV;
layout(location = 0) out vec4 outBlurred;

layout(set = 0, binding = 0) uniform sampler2D uInputTex;

layout(push_constant) uniform PostPush {
    float exposure;
    float bloom_strength;
    float threshold;
    int horizontal;
} pc;

const float kWeights[5] = float[5](0.227027, 0.1945946, 0.1216216, 0.054054, 0.016216);

void main() {
    vec2 texel = 1.0 / vec2(textureSize(uInputTex, 0));
    vec3 result = texture(uInputTex, inUV).rgb * kWeights[0];
    vec2 dir = (pc.horizontal != 0) ? vec2(texel.x, 0.0) : vec2(0.0, texel.y);

    for (int i = 1; i < 5; ++i) {
        vec2 off = dir * float(i) * 1.45;
        result += texture(uInputTex, inUV + off).rgb * kWeights[i];
        result += texture(uInputTex, inUV - off).rgb * kWeights[i];
    }
    outBlurred = vec4(result, 1.0);
}
