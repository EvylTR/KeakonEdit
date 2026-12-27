// KeakonEdit — shader GLSL del efecto Zoom lento / Ken Burns (vista previa).
// Acercamiento lento y continuo hacia el centro (u_time en segundos).
// Uniforms: u_texture (fotograma), u_time (segundos), u_amount (0..1).
#version 330 core

uniform sampler2D u_texture;
uniform float u_time;
uniform float u_amount;

in vec2 v_uv;
out vec4 fragColor;

void main() {
    float zoom = 1.0 + 0.06 * u_time * u_amount;
    zoom = min(zoom, 1.6);
    vec2 uv = (v_uv - vec2(0.5)) / zoom + vec2(0.5);
    fragColor = texture(u_texture, uv);
}
