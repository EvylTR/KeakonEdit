// KeakonEdit — shader de pixelado / mosaico retro.
// Implementación original, escrita desde cero para KeakonEdit.
// GLSL estilo Vulkan para Qt RHI (ver fullscreen.vert).
// Cuantiza las coordenadas UV en bloques y muestrea un solo píxel por bloque.
// Uniforms:
//   u_texture sampler2D  fotograma de entrada (binding 2)
//   Params (binding 1, std140, en este orden):
//     u_blocks    vec2   bloques por eje (p. ej. 80x45); mayor = píxel más grande
//     u_grid      float  0 = sin rejilla, 1 = dibuja línea de 1 px entre bloques
//     u_gridColor vec3   color de la rejilla (por defecto negro)
#version 440

layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 fragColor;

layout(binding = 2) uniform sampler2D u_texture;

layout(std140, binding = 1) uniform Params {
    vec2 u_blocks;
    float u_grid;
    vec3 u_gridColor;
};

void main() {
    vec2 blocks = max(u_blocks, vec2(1.0));
    vec2 cell = floor(v_uv * blocks);
    vec2 uv = (cell + 0.5) / blocks;
    vec3 c = texture(u_texture, uv).rgb;

    if (u_grid > 0.5) {
        vec2 f = fract(v_uv * blocks);
        vec2 res = vec2(textureSize(u_texture, 0));
        vec2 line = vec2(1.0) / (blocks * res) * 2.0;
        float border = step(f.x, line.x) + step(1.0 - line.x, f.x)
                     + step(f.y, line.y) + step(1.0 - line.y, f.y);
        c = mix(c, u_gridColor, clamp(border, 0.0, 1.0));
    }

    fragColor = vec4(c, 1.0);
}
