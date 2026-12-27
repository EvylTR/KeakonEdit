// KeakonEdit — shader GLSL del efecto Zoom 3D (vista previa).
// Zoom radial con desenfoque de movimiento hacia el centro (sensación 3D).
// Uniforms: u_texture (fotograma), u_time (segundos), u_amount (0..1).
#version 330 core

uniform sampler2D u_texture;
uniform float u_time;
uniform float u_amount;

in vec2 v_uv;
out vec4 fragColor;

void main() {
    vec2 dir = v_uv - vec2(0.5);
    vec4 sum = vec4(0.0);
    const int SAMPLES = 8;
    for (int i = 0; i < SAMPLES; ++i) {
        float t = float(i) / float(SAMPLES - 1);
        vec2 uv = vec2(0.5) + dir * (1.0 - 0.25 * u_amount * t);
        sum += texture(u_texture, uv);
    }
    vec4 blurred = sum / float(SAMPLES);
    vec4 orig = texture(u_texture, v_uv);
    fragColor = mix(orig, blurred, u_amount);
}
