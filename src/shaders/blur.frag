// KeakonEdit — shader GLSL del efecto Desenfoque (vista previa).
// Blur de caja 3x3 en una pasada (aproximación del gaussiano separable;
// el blur de producción es multipaso en el grafo, la exportación usa gblur).
// Uniforms: u_texture (fotograma), u_time (segundos), u_amount (0..1).
#version 330 core

uniform sampler2D u_texture;
uniform float u_time;
uniform float u_amount;

in vec2 v_uv;
out vec4 fragColor;

void main() {
    vec2 texel = vec2(1.0 / 720.0, 1.0 / 1280.0) * (1.0 + 8.0 * u_amount);
    vec4 sum = vec4(0.0);
    for (int x = -1; x <= 1; ++x)
        for (int y = -1; y <= 1; ++y)
            sum += texture(u_texture, v_uv + vec2(float(x), float(y)) * texel);
    vec4 blurred = sum / 9.0;
    vec4 orig = texture(u_texture, v_uv);
    fragColor = mix(orig, blurred, u_amount);
}
