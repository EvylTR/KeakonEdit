// KeakonEdit — registro extensible de efectos propios.
//
// Autor: Deybi Diaz.
//
// CÓMO AÑADIR UN EFECTO NUEVO (sin tocar el motor de render):
//   1. Copia `src/shaders/EXAMPLE_effect_template.frag` a un archivo nuevo,
//      p. ej. `src/shaders/mi_efecto.frag`, y escribe el algoritmo.
//      Reglas del shader: GLSL estilo Vulkan (#version 440), un bloque
//      `layout(std140, binding = 1) uniform Params { ... };` con los
//      parámetros del efecto, y la textura en `layout(binding = 2)`.
//   2. Registra el efecto con UNA línea en EffectRegistry::registerBuiltins()
//      (o con EffectRegistry::registerEffect() desde un plugin, en tiempo
//      de ejecución): id, nombre, archivo del shader y la lista de
//      parámetros EN EL MISMO ORDEN que el bloque Params del .frag.
//   3. Añade el id al catálogo (Catalog.cpp, efecto kind "shader") para que
//      aparezca en la UI. El proyecto guarda el efecto por id.
//   4. Listo: RenderGraph resuelve el efecto por id desde este registro;
//      no hay que tocar RenderGraph.cpp ni la cadena de efectos.
//
// Cada efecto = shader GLSL + parámetros + keyframes:
//   - Los parámetros tienen valor por defecto y rango (para los sliders).
//   - Los keyframes animan un parámetro en el tiempo: se interpolan
//     linealmente entre los dos keyframes vecinos (ver evaluate()).
//   - Convención del motor: si el efecto declara `u_time`, el motor lo
//     rellena con el tiempo en segundos; si declara `u_amount`, con la
//     intensidad del efecto (0..1). No hay que animarlos a mano.
//   - `fixedValues` fija parámetros constantes (p. ej. mask-circle es el
//     shader "mask" con u_shape=1): así varios efectos comparten un shader.
#pragma once

#include <QHash>
#include <QString>
#include <QVariant>
#include <QVariantMap>
#include <QVector>

namespace keakon {

enum class EffectParamType { Float, Int, Vec2, Vec3, Vec4 };

// Un parámetro animable de un efecto. El ORDEN de la lista de parámetros
// de un EffectDef es el orden del bloque `Params` de su .frag.
struct EffectParamDef {
    QString name;             // p. ej. "u_amount" (igual que en el shader)
    EffectParamType type;
    QVariant defaultValue;    // float/int/QVector2D/QVector3D/QVector4D
    double min = 0.0;
    double max = 1.0;
    QString label;            // etiqueta para la UI (p. ej. "Intensidad")
};

// Un keyframe: valor de un parámetro en un instante (microsegundos).
struct ParamKeyframe {
    qint64 timeUs = 0;
    QVariant value;
};

// Definición completa de un efecto propio de KeakonEdit.
struct EffectDef {
    QString id;               // p. ej. "glitch" (coincide con Clip::effectId)
    QString name;             // p. ej. "Glitch"
    QString desc;
    QString shaderFile;       // base del shader: "glitch" -> :/shaders/glitch.frag
    QString kind = "effect";  // "effect" | "transition" | "color"
    QVector<EffectParamDef> params;  // en el orden del bloque Params
    QVariantMap fixedValues;  // valores constantes del efecto (ver arriba)
};

class EffectRegistry {
public:
    // Registra un efecto (propio o de plugin). Sustituye uno con el mismo id.
    static void registerEffect(EffectDef def);
    static const EffectDef* find(const QString& id);
    // Busca por archivo de shader (p. ej. "mask" lo usan mask-circle y
    // mask-rect; "EXAMPLE_effect_template" es la plantilla de ejemplo).
    static const EffectDef* findByShader(const QString& shaderFile);
    static bool contains(const QString& id) { return find(id) != nullptr; }
    static QVector<EffectDef> all();

    // Registra los efectos propios del motor (los shaders de :/shaders/).
    // Se llama una vez desde RenderGraph::init(). Añadir un efecto nuevo
    // es añadir UNA línea aquí (ver el comentario de cabecera).
    static void registerBuiltins();

    // Evalúa los parámetros de un efecto en el instante timeUs:
    // valores por defecto -> fixedValues -> keyframes interpolados
    // linealmente -> overrides. Las claves de `keyframes` son nombres de
    // parámetro; cada lista debe estar ordenada por timeUs.
    static QVariantMap evaluate(const EffectDef& def,
                                const QHash<QString, QVector<ParamKeyframe>>& keyframes,
                                qint64 timeUs,
                                const QVariantMap& overrides = {});

private:
    static QHash<QString, EffectDef>& store();
    static QVariant interpolateValue(const QVariant& a, const QVariant& b, double t);
};

}  // namespace keakon
