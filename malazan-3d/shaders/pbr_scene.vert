#version 450

layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUV;
layout(location = 3) in vec4 inColor;
layout(location = 4) in vec4 inMaterial;
layout(location = 5) in uvec4 inJoints;
layout(location = 6) in vec4 inWeights;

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

layout(set = 0, binding = 8) uniform SkinningUBO {
    mat4 joint_matrices[128];
} skin;

layout(location = 0) out vec3 outWorldPos;
layout(location = 1) out vec3 outNormal;
layout(location = 2) out vec2 outUV;
layout(location = 3) out vec4 outColor;
layout(location = 4) out vec4 outMaterial;
layout(location = 5) out vec4 outShadowCoord;

void main() {
    vec3 worldPos = inPosition;
    vec3 worldNrm = inNormal;

    float wSum = inWeights.x + inWeights.y + inWeights.z + inWeights.w;
    if (wSum > 0.0001) {
        vec4 w = inWeights / wSum;
        mat4 skinMat =
            w.x * skin.joint_matrices[min(inJoints.x, 127u)] +
            w.y * skin.joint_matrices[min(inJoints.y, 127u)] +
            w.z * skin.joint_matrices[min(inJoints.z, 127u)] +
            w.w * skin.joint_matrices[min(inJoints.w, 127u)];
        worldPos = (skinMat * vec4(inPosition, 1.0)).xyz;
        worldNrm = mat3(skinMat) * inNormal;
    }

    outWorldPos = worldPos;
    outNormal = normalize(worldNrm);
    outUV = inUV;
    outColor = inColor;
    outMaterial = inMaterial;
    outShadowCoord = ubo.light_view_proj * vec4(worldPos, 1.0);
    gl_Position = ubo.view_proj * vec4(worldPos, 1.0);
}
