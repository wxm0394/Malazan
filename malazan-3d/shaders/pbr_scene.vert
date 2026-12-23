#version 450

layout(location = 0) in vec3 inPosition;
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
    mat4 inv_view_proj;
    mat4 light_view_proj;
    vec4 camera_pos_time;
    vec4 sun_dir_intensity;
    vec4 sun_color_ambient;
    vec4 fog_color_density;
    uvec4 light_count_preset;
    DynamicLight lights[16];
} ubo;

layout(location = 0) out vec3 outWorldPos;
layout(location = 1) out vec3 outNormal;
layout(location = 2) out vec2 outUV;
layout(location = 3) out vec4 outColor;
layout(location = 4) out vec4 outMaterial;
layout(location = 5) out vec4 outShadowCoord;

void main() {
    outWorldPos = inPosition;
    outNormal = normalize(inNormal);
    outUV = inUV;
    outColor = inColor;
    outMaterial = inMaterial;
    outShadowCoord = ubo.light_view_proj * vec4(inPosition, 1.0);
    gl_Position = ubo.view_proj * vec4(inPosition, 1.0);
}
