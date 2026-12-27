// KeakonEdit — PLANTILLA de efecto nuevo (ejemplo documentado).
//
// ESTE ARCHIVO ES EL EJEMPLO DE CÓMO AÑADIR UN EFECTO PROPIO A KEAKONEDIT.
// El efecto en sí ("Pulso": un latido suave de brillo) funciona de verdad,
// pero es solo una plantilla: cópialo y cambia el algoritmo.
//
// PASOS PARA AÑADIR UN EFECTO NUEVO (sin tocar el motor):
//   1. Copia este archivo a `src/shaders/mi_efecto.frag` y escribe tu
//      algoritmo en main(). Reglas:
//      - GLSL estilo Vulkan (#version 440, bindings explícitos).
//      - La textura de entrada va en `layout(binding = 2)`.
//      - Los parámetros van en UN bloque:
//          layout(std140, binding = 1) uniform Params { ... };
//        Un campo por parámetro, en el orden en que los declares en el
//        registro (paso 2). Tipos permitidos: float, int, vec2, vec3, vec4.
//      - `u_time` (segundos) y `u_amount` (intensidad 0..1) los rellena
//        el motor automáticamente: no hay que animarlos a mano.
//      - La salida es `layout(location = 0) out vec4 fragColor;`.
//      - `v_uv` ya viene del vertex shader compartido (fullscreen.vert).
//   2. Registra el efecto en EffectRegistry::registerBuiltins()
//      (src/EffectRegistry.cpp) con UNA línea:
//          registerEffect({"mi_efecto", "Mi efecto", "Descripción",
//                          "mi_efecto", "effect",
//                          {param("u_time", PT::Float, 0.0f, 0, 0, "Tiempo"),
//                           param("u_amount", PT::Float, 1.0f, 0, 1, "Intensidad"),
//                           ...}});
//      El orden de `params` DEBE coincidir con el orden del bloque Params.
//   3. Añade el id al catálogo (Catalog.cpp, kind "shader") para que
//      aparezca en la UI. El proyecto guarda el efecto por id.
//   4. Listo: RenderGraph resuelve el efecto por id desde el registro.
//      No hay que tocar RenderGraph.cpp ni la cadena de efectos.
//   5. Keyframes: cualquier parámetro se puede animar en el tiempo con
//      ParamKeyframe (ver EffectRegistry::evaluate): el motor interpola
//      linealmente entre los dos keyframes vecinos.
//
// Uniforms:
//   u_texture sampler2D  fotograma de entrada (binding 2)
//   Params (binding 1, std140, en este orden):
//     u_time   float  tiempo en segundos (lo rellena el motor)
//     u_amount float  intensidad del pulso (0..1, lo rellena el motor)
//     u_speed  float  latidos por segundo
#version 440

layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 fragColor;

layout(binding = 2) uniform sampler2D u_texture;

layout(std140, binding = 1) uniform Params {
    float u_time;
    float u_amount;
    float u_speed;
};

void main() {
    vec3 c = texture(u_texture, v_uv).rgb;
    // Latido suave: el brillo oscila entre 1-amplitud y 1 con el tiempo.
    float pulse = 1.0 + sin(u_time * u_speed * 6.2831853) * 0.15 * u_amount;
    fragColor = vec4(clamp(c * pulse, 0.0, 1.0), 1.0);
}
