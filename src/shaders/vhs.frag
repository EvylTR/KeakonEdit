// KeakonEdit — shader VHS / cinta de vídeo.
// Implementación original, escrita desde cero para KeakonEdit.
// GLSL estilo Vulkan para Qt RHI (ver fullscreen.vert).
// Imita una cinta VHS: conversión RGB<->YIQ, wiggle (oscilación horizontal
// de cada línea), smear (sangrado de croma), ruido de cinta, scanlines
// y una banda de tracking que baja por la pantalla.
// Uniforms:
//   u_texture sampler2D  fotograma de entrada (binding 2)
//   Params (binding 1, std140, en este orden):
//     u_time      float  tiempo en segundos
//     u_amount    float  intensidad global del efecto (0..1)
//     u_wiggle    float  amplitud del wiggle de línea (0..1)
//     u_noise     float  cantidad de ruido de cinta (0..1)
//     u_scanlines float  intensidad de las scanlines (0..1)
#version 440

layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 fragColor;

layout(binding = 2) uniform sampler2D u_texture;

layout(std140, binding = 1) uniform Params {
    float u_time;
    float u_amount;
    float u_wiggle;
    float u_noise;
    float u_scanlines;
};

// Matrices YIQ (NTSC), las mismas que usa la señal compuesta de una cinta.
// Constructor mat3 en orden de columnas: cada terna es una columna.
const mat3 kRgbToYiq = mat3(
    0.299,  0.596,  0.211,
    0.587, -0.274, -0.523,
    0.114, -0.322,  0.312);
const mat3 kYiqToRgb = mat3(
    1.0,  1.0,  1.0,
    0.956, -0.272, -1.106,
    0.621, -0.647,  1.703);

float hash(vec2 co) {
    return fract(sin(dot(co, vec2(12.9898, 78.233))) * 43758.5453);
}

void main() {
    vec2 uv = v_uv;

    // Wiggle: cada línea se desplaza en X según un ruido que cambia en el tiempo.
    float line = floor(uv.y * 240.0);
    float wobble = (hash(vec2(line, floor(u_time * 24.0))) - 0.5) * 0.012;
    uv.x += wobble * u_wiggle * u_amount;

    // Smear de croma: el color se muestrea con varias tomas desplazadas
    // y se promedia, como el sangrado de la señal compuesta.
    vec3 yiq = vec3(0.0);
    yiq += kRgbToYiq * texture(u_texture, uv).rgb;
    yiq += kRgbToYiq * texture(u_texture, uv + vec2(0.004, 0.0)).rgb;
    yiq += kRgbToYiq * texture(u_texture, uv - vec2(0.004, 0.0)).rgb;
    yiq /= 3.0;
    // El croma (I,Q) se atenúa un poco: la cinta pierde color antes que luma.
    yiq.yz *= 1.0 - 0.25 * u_amount;
    vec3 c = kYiqToRgb * yiq;

    // Banda de tracking: una franja horizontal ruidosa que desciende.
    float trackPos = fract(u_time * 0.11);
    float track = (1.0 - smoothstep(0.0, 0.03, abs(uv.y - trackPos))) * u_amount;
    c = mix(c, vec3(hash(vec2(uv.x * 300.0, floor(u_time * 30.0)))), track * 0.6);

    // Ruido de cinta (grano animado).
    float n = hash(uv * vec2(640.0, 480.0) + fract(u_time) * 100.0) - 0.5;
    c += n * 0.08 * u_noise * u_amount;

    // Scanlines.
    float scan = sin(uv.y * 480.0 * 3.14159265);
    c *= 1.0 - u_scanlines * u_amount * 0.12 * (0.5 + 0.5 * scan);

    // Ligera pérdida de saturación y contraste propia de la cinta.
    float luma = dot(c, vec3(0.299, 0.587, 0.114));
    c = mix(vec3(luma), c, 1.0 - 0.15 * u_amount);

    fragColor = vec4(clamp(c, 0.0, 1.0), 1.0);
}
