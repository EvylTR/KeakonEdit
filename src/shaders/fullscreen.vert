// KeakonEdit — vertex shader compartido por todos los shaders de efecto.
// Dibuja un quad a pantalla completa; los fragment shaders reciben v_uv.
//
// GLSL estilo Vulkan (#version 440, bindings explícitos): es el formato que
// Qt RHI traduce con QShaderBaker a SPIR-V (Vulkan), HLSL/DXBC (Direct3D 12),
// MSL (Metal) y GLSL (OpenGL). El mismo shader funciona en AMD, Intel y
// NVIDIA porque el backend lo abstrae QRhi, no el shader.
// Autor: Deybi Diaz. Escrito desde cero para KeakonEdit (Qt 6 + C++).
//
// Uniforms (binding 0, solo etapa de vértice):
//   u_mvp mat4  matriz de corrección del clip space de QRhi
//               (QRhi::clipSpaceCorrMatrix()): iguala el eje Y entre
//               Vulkan/D3D12 (Y hacia abajo) y OpenGL (Y hacia arriba).
//               Por eso las UV son fijas: v=0 es la fila superior de la imagen.
#version 440

layout(location = 0) in vec2 a_pos;
layout(location = 1) in vec2 a_uv;

layout(location = 0) out vec2 v_uv;

layout(std140, binding = 0) uniform VertParams {
    mat4 u_mvp;
};

void main() {
    v_uv = a_uv;
    gl_Position = u_mvp * vec4(a_pos, 0.0, 1.0);
}
