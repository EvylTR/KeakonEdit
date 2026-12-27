// KeakonEdit — shader de corrección de color estilo Lumetri.
// Implementación original, escrita desde cero para KeakonEdit.
// GLSL estilo Vulkan para Qt RHI (ver fullscreen.vert).
// Cubre la etapa Basic del Lumetri v2 (Color.h) + curvas RGB master.
// Orden fijo de procesado (como Lumetri, de arriba abajo):
//   1. exposición -> 2. temperatura/tinte -> 3. brillo/contraste
//   4. luces/sombras/blancos/negros -> 5. saturación -> 6. viñeta
//   7. curvas RGB (textura 1D de 256 valores).
// Todo en float, sin recortes intermedios, para no producir banding.
// NO cubierto en v1 (queda para v2 del shader): vibrance, fadedFilm,
// ruedas de color, HSL secundario, LUTs (.cube) y curvas por canal.
// Uniforms:
//   u_texture sampler2D  fotograma de entrada (binding 2)
//   u_curve   sampler2D  curva RGB master como textura 256x1 (binding 3)
//   Params (binding 1, std140, en este orden):
//     u_exposure    float  pasos de exposición EV (v2: exposure directo)
//     u_temperature float  balance de blancos (-1 frío .. 1 cálido; v2 /100)
//     u_tint        float  tinte (-1 verde .. 1 magenta; v2 /100)
//     u_brightness  float  brillo (-1..1, 0 = sin cambio)
//     u_contrast    float  contraste (0..2, 1 = sin cambio; v2: 1+c/100)
//     u_saturation  float  saturación (0..2, 1 = sin cambio; v2: 1+s/100)
//     u_highlights  float  luces (-1..1; v2 /100)
//     u_shadows     float  sombras (-1..1; v2 /100)
//     u_whites      float  blancos (-1..1; v2 /100)
//     u_blacks      float  negros (-1..1; v2 /100)
//     u_vignette    float  viñeta (0..1; v2 amount/100)
//     u_useCurve    float  0 = no aplicar curva, 1 = aplicar curva
#version 440

layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 fragColor;

layout(binding = 2) uniform sampler2D u_texture;
layout(binding = 3) uniform sampler2D u_curve;

layout(std140, binding = 1) uniform Params {
    float u_exposure;
    float u_temperature;
    float u_tint;
    float u_brightness;
    float u_contrast;
    float u_saturation;
    float u_highlights;
    float u_shadows;
    float u_whites;
    float u_blacks;
    float u_vignette;
    float u_useCurve;
};

void main() {
    vec3 c = texture(u_texture, v_uv).rgb;

    // 1. Exposición: cada paso duplica/mitad la luz.
    c *= pow(2.0, u_exposure);

    // 2. Temperatura (rojos frente a azules) y tinte (verde frente a magenta).
    c.r *= 1.0 + 0.12 * u_temperature;
    c.b *= 1.0 - 0.12 * u_temperature;
    c.g -= u_tint * 0.08;
    c.r += u_tint * 0.04;
    c.b += u_tint * 0.04;

    // 3. Brillo y contraste (pivote en 0.5, como el filtro eq de FFmpeg).
    c += u_brightness;
    c = (c - 0.5) * u_contrast + 0.5;

    // 4. Luces/sombras/blancos/negros: ajustes por rango de luminancia.
    float luma = dot(c, vec3(0.2126, 0.7152, 0.0722));
    float shadowMask = 1.0 - smoothstep(0.0, 0.5, luma);
    float highMask = smoothstep(0.5, 1.0, luma);
    c += u_shadows * 0.20 * shadowMask;
    c += u_highlights * 0.20 * highMask;
    c += u_whites * 0.15 * smoothstep(0.75, 1.0, luma);
    c += u_blacks * 0.15 * (1.0 - smoothstep(0.0, 0.25, luma));

    // 5. Saturación: mezcla con su luminancia (Rec.709).
    luma = dot(c, vec3(0.2126, 0.7152, 0.0722));
    c = mix(vec3(luma), c, u_saturation);

    // 6. Viñeta: oscurece los bordes según la distancia al centro.
    float dist = distance(v_uv, vec2(0.5));
    c *= 1.0 - u_vignette * smoothstep(0.4, 0.9, dist) * 0.6;

    // 7. Curva RGB master: cada canal se remapea con su curva 1D.
    if (u_useCurve > 0.5) {
        c.r = texture(u_curve, vec2(clamp(c.r, 0.0, 1.0), 0.5)).r;
        c.g = texture(u_curve, vec2(clamp(c.g, 0.0, 1.0), 0.5)).g;
        c.b = texture(u_curve, vec2(clamp(c.b, 0.0, 1.0), 0.5)).b;
    }

    fragColor = vec4(clamp(c, 0.0, 1.0), 1.0);
}
