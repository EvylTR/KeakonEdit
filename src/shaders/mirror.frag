// KeakonEdit — shader GLSL del efecto Espejo (vista previa).
// Reflejo horizontal: mezcla entre la imagen original y su espejo.
// Uniforms: u_texture (fotograma), u_time (segundos), u_amount (0..1).
#version 330 core

uniform sampler2D u_texture;
uniform float u_time;
uniform float u_amount;

in vec2 v_uv;
out vec4 fragColor;

void main() {
    vec4 orig = texture(u_texture, v_uv);
    vec4 mirrored = texture(u_texture, vec2(1.0 - v_uv.x, v_uv.y));
    fragColor = mix(orig, mirrored, u_amount);
}
