// KeakonEdit — shader GLSL de la máscara círculo (vista previa).
// Recorta el fotograma a un círculo centrado con borde suave (feather).
// Uniforms: u_texture (fotograma), u_time (segundos), u_amount (0..1 = feather).
#version 330 core

uniform sampler2D u_texture;
uniform float u_time;
uniform float u_amount;

in vec2 v_uv;
out vec4 fragColor;

void main() {
    vec2 p = v_uv - vec2(0.5);
    p.x *= 9.0 / 16.0; // compensa el formato vertical 9:16
    float d = length(p);
    float feather = 0.02 + 0.15 * (1.0 - u_amount);
    float alpha = 1.0 - smoothstep(0.42 - feather, 0.42, d);
    vec4 c = texture(u_texture, v_uv);
    fragColor = vec4(c.rgb, c.a * alpha);
}
