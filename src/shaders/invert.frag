// KeakonEdit — shader GLSL del efecto Invertir (vista previa).
// Invierte los colores (negativo). Uniforms: u_texture, u_time, u_amount.
#version 330 core

uniform sampler2D u_texture;
uniform float u_time;
uniform float u_amount;

in vec2 v_uv;
out vec4 fragColor;

void main() {
    vec4 c = texture(u_texture, v_uv);
    fragColor = vec4(mix(c.rgb, vec3(1.0) - c.rgb, u_amount), c.a);
}
