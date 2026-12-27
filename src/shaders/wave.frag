// KeakonEdit — shader de onda / ondulación.
// Implementación original, escrita desde cero para KeakonEdit.
// GLSL estilo Vulkan para Qt RHI (ver fullscreen.vert).
// Desplaza las coordenadas con una onda sinusoidal animada.
// Uniforms:
//   u_texture sampler2D  fotograma de entrada (binding 2)
//   Params (binding 1, std140, en este orden):
//     u_time      float  tiempo en segundos
//     u_amplitude float  amplitud del desplazamiento en UV (0..0.05)
//     u_frequency float  ondas a lo largo del eje (p. ej. 4..20)
//     u_speed     float  velocidad de la animación (ciclos por segundo)
//     u_vertical  float  0 = onda horizontal (desplaza X según Y),
//                        1 = onda vertical (desplaza Y según X)
#version 440

layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 fragColor;

layout(binding = 2) uniform sampler2D u_texture;

layout(std140, binding = 1) uniform Params {
    float u_time;
    float u_amplitude;
    float u_frequency;
    float u_speed;
    float u_vertical;
};

void main() {
    vec2 uv = v_uv;
    float phase = u_time * u_speed * 6.2831853;
    if (u_vertical > 0.5) {
        uv.y += sin(uv.x * u_frequency * 6.2831853 + phase) * u_amplitude;
    } else {
        uv.x += sin(uv.y * u_frequency * 6.2831853 + phase) * u_amplitude;
    }
    vec3 c = texture(u_texture, clamp(uv, 0.0, 1.0)).rgb;
    fragColor = vec4(c, 1.0);
}
