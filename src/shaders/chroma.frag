// KeakonEdit — shader de chroma key (pantalla verde/azul).
// Implementación original, escrita desde cero para KeakonEdit.
// GLSL estilo Vulkan para Qt RHI (ver fullscreen.vert).
// Keying por distancia de color en YCbCr: se mide la distancia del píxel
// al color clave, se genera un alfa suave (tolerancia + suavizado) y se
// suprime el derrame (spill) del color clave sobre los bordes.
// Uniforms:
//   u_texture sampler2D  fotograma de entrada (binding 2)
//   Params (binding 1, std140, en este orden):
//     u_keyColor  vec3   color clave en RGB (p. ej. verde puro 0,1,0)
//     u_tolerance float  distancia máxima que se considera fondo (0..1)
//     u_smooth    float  ancho del borde suave entre fondo y sujeto (0..1)
//     u_spill     float  supresión de derrame (0 = ninguna, 1 = total)
#version 440

layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 fragColor;

layout(binding = 2) uniform sampler2D u_texture;

layout(std140, binding = 1) uniform Params {
    vec3 u_keyColor;
    float u_tolerance;
    float u_smooth;
    float u_spill;
};

vec3 rgbToYcbcr(vec3 c) {
    float y  =  0.299    * c.r + 0.587    * c.g + 0.114    * c.b;
    float cb = -0.168736 * c.r - 0.331264 * c.g + 0.5      * c.b + 0.5;
    float cr =  0.5      * c.r - 0.418688 * c.g - 0.081312 * c.b + 0.5;
    return vec3(y, cb, cr);
}

void main() {
    vec3 c = texture(u_texture, v_uv).rgb;

    // Distancia solo en croma (Cb,Cr): la luma no decide el key.
    vec3 ycc = rgbToYcbcr(c);
    vec3 keyYcc = rgbToYcbcr(u_keyColor);
    float dist = distance(ycc.yz, keyYcc.yz);

    // Alfa 0 dentro de la tolerancia, 1 fuera, con borde suave.
    float alpha = smoothstep(u_tolerance, u_tolerance + max(u_smooth, 0.001), dist);

    // Supresión de derrame: reduce el canal dominante del color clave
    // hasta el nivel del mayor de los otros dos canales, solo cerca del
    // borde (donde el sujeto aún es visible pero el verde se derrama).
    if (u_spill > 0.0) {
        vec3 despilled = c;
        if (u_keyColor.g >= u_keyColor.r && u_keyColor.g >= u_keyColor.b) {
            despilled.g = min(c.g, max(c.r, c.b));
        } else if (u_keyColor.b >= u_keyColor.r && u_keyColor.b >= u_keyColor.g) {
            despilled.b = min(c.b, max(c.r, c.g));
        } else {
            despilled.r = min(c.r, max(c.g, c.b));
        }
        float edge = smoothstep(0.0, u_tolerance + u_smooth, dist);
        c = mix(c, despilled, u_spill * edge);
    }

    fragColor = vec4(c, alpha);
}
