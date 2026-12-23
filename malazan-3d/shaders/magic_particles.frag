#version 450

layout(location = 0) in vec2 inQuadUV;
layout(location = 1) in vec4 inColorLife;

layout(location = 0) out vec4 outFragColor;

void main() {
    float r2 = dot(inQuadUV, inQuadUV);
    if (r2 > 1.0) discard;

    // Soft radial plasma halo + hot incandescent core
    float halo = exp(-r2 * 4.2);
    float core = exp(-r2 * 16.0);
    float fade = smoothstep(0.0, 0.14, inColorLife.a) * smoothstep(1.0, 0.82, inColorLife.a);

    vec3 hdrColor = inColorLife.rgb * halo + vec3(1.0, 0.98, 0.95) * core * 1.45;
    outFragColor = vec4(hdrColor * fade * 0.42, 1.0);
}
