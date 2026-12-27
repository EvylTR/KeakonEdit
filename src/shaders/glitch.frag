// KeakonEdit — shader GLSL del efecto Glitch (desplazamiento RGB + bandas).
// Algoritmo original, escrito desde cero para KeakonEdit.
// GLSL estilo Vulkan para Qt RHI (ver fullscreen.vert): QRhi lo traduce a
// SPIR-V/HLSL/MSL/GLSL según el backend (Vulkan, D3D12, Metal, OpenGL).
// Uniforms:
//   u_texture sampler2D  fotograma (binding 2)
//   Params (binding 1, std140, en este orden):
//     u_time   float  tiempo en segundos
//     u_amount float  intensidad (0..1)
#version 440

layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 fragColor;

layout(binding = 2) uniform sampler2D u_texture;

layout(std140, binding = 1) uniform Params {
    float u_time;
    float u_amount;
};

float rand(vec2 co) {
    return fract(sin(dot(co, vec2(12.9898, 78.233))) * 43758.5453);
}

void main() {
    vec2 uv = v_uv;
    // Bandas horizontales desplazadas (el "glitch" clásico).
    float band = floor(uv.y * 24.0);
    float shift = (rand(vec2(band, floor(u_time * 8.0))) - 0.5) * 0.08 * u_amount;
    uv.x += shift * step(0.7, rand(vec2(band, floor(u_time * 12.0))));

    // RGB split: cada canal se muestrea con un pequeño desplazamiento.
    float split = 0.008 * u_amount;
    float r = texture(u_texture, uv + vec2(split, 0.0)).r;
    float g = texture(u_texture, uv).g;
    float b = texture(u_texture, uv - vec2(split, 0.0)).b;
    fragColor = vec4(r, g, b, 1.0);
}
