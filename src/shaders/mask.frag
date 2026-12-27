// KeakonEdit — shader de máscara (recorte con feather).
// Implementación original, escrita desde cero para KeakonEdit.
// GLSL estilo Vulkan para Qt RHI (ver fullscreen.vert).
// Recorta el fotograma a una forma (rectángulo, círculo o elipse) con
// borde suave (feather). Fuera de la forma el alfa es 0.
// Uniforms:
//   u_texture sampler2D  fotograma de entrada (binding 2)
//   Params (binding 1, std140, en este orden):
//     u_shape   int    0 = rectángulo, 1 = círculo, 2 = elipse
//     u_center  vec2   centro de la forma en UV (0..1)
//     u_size    vec2   tamaño de la forma en UV (ancho, alto)
//     u_feather float  ancho del borde suave en UV (0 = borde duro)
//     u_invert  float  0 = dentro visible, 1 = fuera visible
#version 440

layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 fragColor;

layout(binding = 2) uniform sampler2D u_texture;

layout(std140, binding = 1) uniform Params {
    int u_shape;
    vec2 u_center;
    vec2 u_size;
    float u_feather;
    float u_invert;
};

void main() {
    vec3 c = texture(u_texture, v_uv).rgb;

    // Distancia normalizada a la forma: <1 dentro, >1 fuera.
    vec2 d = (v_uv - u_center) / max(u_size * 0.5, vec2(0.0001));
    float dist;
    if (u_shape == 1) {
        // Círculo: distancia euclídea corregida por la relación de aspecto,
        // para que el círculo no salga ovalado en un marco no cuadrado.
        float aspect = u_size.x / max(u_size.y, 0.0001);
        dist = length(vec2(d.x * aspect, d.y));
    } else if (u_shape == 2) {
        // Elipse: distancia elíptica.
        dist = length(d);
    } else {
        // Rectángulo: distancia de Chebyshev (caja).
        dist = max(abs(d.x), abs(d.y));
    }

    float feather = max(u_feather, 0.0001);
    float alpha = 1.0 - smoothstep(1.0 - feather, 1.0, dist);
    if (u_invert > 0.5) {
        alpha = 1.0 - alpha;
    }

    fragColor = vec4(c, alpha);
}
