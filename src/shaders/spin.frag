// KeakonEdit — shader GLSL del efecto Giro (vista previa).
// Rota el fotograma alrededor del centro, ángulo animado con el tiempo.
// Uniforms: u_texture (fotograma), u_time (segundos), u_amount (0..1).
#version 330 core

uniform sampler2D u_texture;
uniform float u_time;
uniform float u_amount;

in vec2 v_uv;
out vec4 fragColor;

void main() {
    float angle = u_time * 0.6 * u_amount;
    float c = cos(angle), s = sin(angle);
    vec2 p = v_uv - vec2(0.5);
    p.x *= 9.0 / 16.0;
    vec2 r = vec2(p.x * c - p.y * s, p.x * s + p.y * c);
    r.x /= 9.0 / 16.0;
    vec2 uv = r + vec2(0.5);
    vec4 col = texture(u_texture, uv);
    float inside = step(0.0, uv.x) * step(uv.x, 1.0) * step(0.0, uv.y) * step(uv.y, 1.0);
    fragColor = vec4(col.rgb, col.a * inside);
}
