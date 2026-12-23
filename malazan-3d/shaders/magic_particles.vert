#version 450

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

struct Particle {
    vec4 pos_life;
    vec4 vel_size;
    vec4 color_seed;
    vec4 misc;
};

layout(std430, set = 0, binding = 1) readonly buffer ParticleBuffer {
    Particle particles[];
};

layout(location = 0) out vec2 outQuadUV;
layout(location = 1) out vec4 outColorLife;
layout(location = 2) out vec4 outMeta; // x = kind (0=gas, 1=spark), y = seed/angle, z = time, w = speed

const vec2 kQuadOffsets[6] = vec2[6](
    vec2(-1.0, -1.0),
    vec2( 1.0, -1.0),
    vec2( 1.0,  1.0),
    vec2(-1.0, -1.0),
    vec2( 1.0,  1.0),
    vec2(-1.0,  1.0)
);

void main() {
    uint particleIdx = uint(gl_VertexIndex) / 6u;
    uint cornerIdx = uint(gl_VertexIndex) % 6u;

    Particle p = particles[particleIdx];
    float life = clamp(p.pos_life.w, 0.0, 1.0);
    if (life <= 0.001) {
        gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
        outQuadUV = vec2(0.0);
        outColorLife = vec4(0.0);
        outMeta = vec4(0.0);
        return;
    }

    bool isSpark = p.misc.w > 0.5;
    vec3 worldPos = p.pos_life.xyz;
    vec3 vel = p.vel_size.xyz;
    float speed = length(vel);

    // Gas plumes expand as they age & dissipate; sparks shrink cleanly near death
    float age = 1.0 - life;
    float baseSize = isSpark
        ? p.vel_size.w * (0.35 + 0.65 * sin(life * 3.14159265))
        : p.vel_size.w * mix(0.55, 1.85, pow(age, 0.7));

    vec3 camRight = vec3(ubo.view[0][0], ubo.view[1][0], ubo.view[2][0]);
    vec3 camUp    = vec3(ubo.view[0][1], ubo.view[1][1], ubo.view[2][1]);
    vec3 camFwd   = normalize(ubo.camera_pos_time.xyz - worldPos);

    vec3 axisUp = camUp;
    vec3 axisRight = camRight;
    float stretch = 1.0;

    if (isSpark && speed > 0.5) {
        vec3 velDir = vel / speed;
        vec3 side = cross(camFwd, velDir);
        float sideLen = length(side);
        if (sideLen > 0.05) {
            axisRight = side / sideLen;
            axisUp = velDir;
            stretch = clamp(1.0 + speed * 0.42, 1.0, 5.5);
        }
    } else if (!isSpark) {
        // Rotate volumetric gas sprite around camera-facing normal
        float a = p.color_seed.w;
        float ca = cos(a), sa = sin(a);
        axisRight = camRight * ca - camUp * sa;
        axisUp    = camRight * sa + camUp * ca;
    }

    vec2 corner = kQuadOffsets[cornerIdx];
    vec3 vertexWorld = worldPos + axisRight * (corner.x * baseSize) + axisUp * (corner.y * baseSize * stretch);

    gl_Position = ubo.view_proj * vec4(vertexWorld, 1.0);
    outQuadUV = corner;
    outColorLife = vec4(p.color_seed.rgb, life);
    outMeta = vec4(p.misc.w, p.color_seed.w, ubo.camera_pos_time.w, speed);
}
