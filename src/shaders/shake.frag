// KeakonEdit — shader de sacudida de cámara (camera shake).
// Implementación original, escrita desde cero para KeakonEdit.
// GLSL estilo Vulkan para Qt RHI (ver fullscreen.vert).
// Desplaza y rota levemente el fotograma con ruido pseudoaleatorio suave
// en el tiempo, como una cámara en mano.
// Uniforms:
//   u_texture sampler2D  fotograma de entrada (binding 2)
//   Params (binding 1, std140, en este orden):
//     u_time      float  tiempo en segundos
//     u_amount    float  intensidad de la sacudida (0..1)
//     u_frequency float  sacudidas por segundo (p. ej. 8..30)
//     u_rotation  float  rotación máxima en radianes (p. ej. 0.02)
#version 440

layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 fragColor;

layout(binding = 2) uniform sampler2D u_texture;

layout(std140, binding = 1) uniform Params {
    float u_time;
    float u_amount;
    float u_frequency;
    float u_rotation;
};

// Ruido 1D suave: interpola valores aleatorios entre segundos enteros.
float noise1(float t) {
    float i = floor(t);
    float f = fract(t);
    float a = fract(sin(i * 12.9898) * 43758.5453);
    float b = fract(sin((i + 1.0) * 12.9898) * 43758.5453);
    float u = f * f * (3.0 - 2.0 * f);
    return mix(a, b, u) * 2.0 - 1.0;
}

void main() {
    float t = u_time * u_frequency;
    vec2 offset = vec2(noise1(t * 1.13), noise1(t * 0.97 + 31.7)) * 0.02 * u_amount;
    float angle = noise1(t * 0.83 + 17.3) * u_rotation * u_amount;

    vec2 centered = v_uv - 0.5;
    float cosA = cos(angle);
    float sinA = sin(angle);
    vec2 rotated = mat2(cosA, -sinA, sinA, cosA) * centered;
    vec2 uv = rotated + 0.5 + offset;

    // Fuera de rango se repite el borde (sin franjas negras).
    vec3 c = texture(u_texture, clamp(uv, 0.0, 1.0)).rgb;
    fragColor = vec4(c, 1.0);
}
