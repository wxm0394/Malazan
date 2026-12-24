#version 450

layout(location = 0) in vec3 inPosition;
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
    mat4 joint_matrices[256];
} skin;

void main() {
    vec3 worldPos = inPosition;
    float wSum = inWeights.x + inWeights.y + inWeights.z + inWeights.w;
    if (wSum > 0.0001) {
        vec4 w = inWeights / wSum;
        mat4 skinMat =
            w.x * skin.joint_matrices[min(inJoints.x, 255u)] +
            w.y * skin.joint_matrices[min(inJoints.y, 255u)] +
            w.z * skin.joint_matrices[min(inJoints.z, 255u)] +
            w.w * skin.joint_matrices[min(inJoints.w, 255u)];
        worldPos = (skinMat * vec4(inPosition, 1.0)).xyz;
    }
    gl_Position = ubo.light_view_proj * vec4(worldPos, 1.0);
}
