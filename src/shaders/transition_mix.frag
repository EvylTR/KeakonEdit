// KeakonEdit — shader de transición entre dos clips.
// Implementación original, escrita desde cero para KeakonEdit.
// GLSL estilo Vulkan para Qt RHI (ver fullscreen.vert).
// Mezcla dos texturas (clip A saliente, clip B entrante) con un progreso
// 0..1 y un modo de transición.
// Uniforms:
//   u_texA sampler2D  fotograma del clip A (saliente, binding 2)
//   u_texB sampler2D  fotograma del clip B (entrante, binding 3)
//   Params (binding 1, std140, en este orden):
//     u_progress  float  0 = solo A, 1 = solo B
//     u_mode      int    0 = fade, 1 = dissolve, 2 = wipe, 3 = slide,
//                        4 = push, 5 = zoom, 6 = iris, 7 = circle
//     u_direction vec2   dirección del wipe/slide/push (p. ej. (1,0))
//     u_feather   float  ancho del borde suave en wipe/iris/circle (0..0.5)
#version 440

layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 fragColor;

layout(binding = 2) uniform sampler2D u_texA;
layout(binding = 3) uniform sampler2D u_texB;

layout(std140, binding = 1) uniform Params {
    float u_progress;
    int u_mode;
    vec2 u_direction;
    float u_feather;
};

float hash(vec2 co) {
    return fract(sin(dot(co, vec2(12.9898, 78.233))) * 43758.5453);
}

void main() {
    float p = clamp(u_progress, 0.0, 1.0);
    vec3 a = texture(u_texA, v_uv).rgb;
    vec3 b = texture(u_texB, v_uv).rgb;
    vec3 c = a;

    if (u_mode == 0) {
        // Fade: mezcla lineal.
        c = mix(a, b, p);
    } else if (u_mode == 1) {
        // Dissolve: el cambio llega píxel a píxel según un ruido fijo.
        float n = hash(floor(v_uv * vec2(320.0, 180.0)));
        float t = smoothstep(p - 0.15, p + 0.15, n);
        c = mix(a, b, t);
    } else if (u_mode == 2) {
        // Wipe: una línea avanza en u_direction y revela B detrás.
        float along = dot(v_uv - 0.5, normalize(u_direction + vec2(0.0001)));
        float edge = mix(-0.75, 0.75, p);
        float t = smoothstep(edge - u_feather, edge + u_feather, along);
        c = mix(a, b, t);
    } else if (u_mode == 3) {
        // Slide: B se desliza encima de A en u_direction.
        vec2 dir = normalize(u_direction + vec2(0.0001));
        vec2 uvB = v_uv - dir * (1.0 - p);
        float inside = step(0.0, uvB.x) * step(uvB.x, 1.0)
                     * step(0.0, uvB.y) * step(uvB.y, 1.0);
        c = mix(a, texture(u_texB, clamp(uvB, 0.0, 1.0)).rgb, inside);
    } else if (u_mode == 4) {
        // Push: A es empujado fuera mientras B entra (ambos se mueven).
        vec2 dir = normalize(u_direction + vec2(0.0001));
        vec2 uvA = v_uv + dir * p;
        vec2 uvB = v_uv - dir * (1.0 - p);
        vec3 ca = texture(u_texA, clamp(uvA, 0.0, 1.0)).rgb;
        vec3 cb = texture(u_texB, clamp(uvB, 0.0, 1.0)).rgb;
        float edgePos = dot(v_uv - 0.5, dir) + 0.5 - p;
        c = mix(cb, ca, step(0.0, edgePos));
    } else if (u_mode == 5) {
        // Zoom: B entra con zoom desde el centro sobre A.
        float scale = mix(1.6, 1.0, p);
        vec2 uvB = (v_uv - 0.5) * scale + 0.5;
        vec3 cb = texture(u_texB, clamp(uvB, 0.0, 1.0)).rgb;
        c = mix(a, cb, smoothstep(0.0, 0.6, p));
    } else if (u_mode == 6) {
        // Iris: B se revela desde el centro como un rectángulo que crece.
        vec2 d = abs(v_uv - 0.5);
        float t = smoothstep(p * 0.5, p * 0.5 + u_feather, max(d.x, d.y));
        c = mix(b, a, t);
    } else {
        // Circle: B se revela en un círculo que crece desde el centro.
        float dist = distance(v_uv, vec2(0.5));
        float t = smoothstep(p * 0.75, p * 0.75 + u_feather, dist);
        c = mix(b, a, t);
    }

    fragColor = vec4(c, 1.0);
}
