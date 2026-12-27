// KeakonEdit — shader GLSL del efecto Bordes (vista previa).
// Detección de bordes Sobel sobre luminancia, mezclada con el original.
// Uniforms: u_texture (fotograma), u_time (segundos), u_amount (0..1).
#version 330 core

uniform sampler2D u_texture;
uniform float u_time;
uniform float u_amount;

in vec2 v_uv;
out vec4 fragColor;

float luma(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }

void main() {
    vec2 t = vec2(1.0 / 720.0, 1.0 / 1280.0);
    float tl = luma(texture(u_texture, v_uv + vec2(-t.x, -t.y)).rgb);
    float tc = luma(texture(u_texture, v_uv + vec2(0.0, -t.y)).rgb);
    float tr = luma(texture(u_texture, v_uv + vec2(t.x, -t.y)).rgb);
    float ml = luma(texture(u_texture, v_uv + vec2(-t.x, 0.0)).rgb);
    float mr = luma(texture(u_texture, v_uv + vec2(t.x, 0.0)).rgb);
    float bl = luma(texture(u_texture, v_uv + vec2(-t.x, t.y)).rgb);
    float bc = luma(texture(u_texture, v_uv + vec2(0.0, t.y)).rgb);
    float br = luma(texture(u_texture, v_uv + vec2(t.x, t.y)).rgb);
    float gx = -tl - 2.0 * ml - bl + tr + 2.0 * mr + br;
    float gy = -tl - 2.0 * tc - tr + bl + 2.0 * bc + br;
    float edge = clamp(sqrt(gx * gx + gy * gy), 0.0, 1.0);
    vec4 orig = texture(u_texture, v_uv);
    fragColor = vec4(mix(orig.rgb, vec3(edge), u_amount), orig.a);
}
