// KeakonEdit — shader GLSL del efecto Zoom dinámico (vista previa).
// Acercamiento pulsante hacia el centro, animado con el tiempo.
// Uniforms: u_texture (fotograma), u_time (segundos), u_amount (0..1).
#version 330 core

uniform sampler2D u_texture;
uniform float u_time;
uniform float u_amount;

in vec2 v_uv;
out vec4 fragColor;

void main() {
    float zoom = 1.0 + 0.35 * u_amount * (0.5 + 0.5 * sin(u_time * 2.0));
    vec2 uv = (v_uv - vec2(0.5)) / zoom + vec2(0.5);
    fragColor = texture(u_texture, uv);
}
