// KeakonEdit — shader GLSL de la máscara rectángulo (vista previa).
// Recorta el fotograma a un rectángulo central con borde suave (feather).
// Uniforms: u_texture (fotograma), u_time (segundos), u_amount (0..1 = feather).
#version 330 core

uniform sampler2D u_texture;
uniform float u_time;
uniform float u_amount;

in vec2 v_uv;
out vec4 fragColor;

void main() {
    vec2 p = abs(v_uv - vec2(0.5));
    vec2 halfSize = vec2(0.38, 0.30);
    float feather = 0.02 + 0.15 * (1.0 - u_amount);
    vec2 d = (p - halfSize) / feather;
    float alpha = 1.0 - clamp(max(d.x, d.y), 0.0, 1.0);
    vec4 c = texture(u_texture, v_uv);
    fragColor = vec4(c.rgb, c.a * alpha);
}
