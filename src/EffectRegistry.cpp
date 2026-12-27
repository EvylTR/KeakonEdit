// KeakonEdit — registro extensible de efectos propios.
// Ver EffectRegistry.h para saber cómo añadir un efecto nuevo.
#include "EffectRegistry.h"

#include <QVector2D>
#include <QVector3D>
#include <QVector4D>
#include <algorithm>

namespace keakon {

QHash<QString, EffectDef>& EffectRegistry::store() {
    static QHash<QString, EffectDef> s_store;
    return s_store;
}

void EffectRegistry::registerEffect(EffectDef def) {
    store().insert(def.id, std::move(def));
}

const EffectDef* EffectRegistry::find(const QString& id) {
    auto it = store().constFind(id);
    return it == store().constEnd() ? nullptr : &it.value();
}

const EffectDef* EffectRegistry::findByShader(const QString& shaderFile) {
    for (auto it = store().constBegin(); it != store().constEnd(); ++it) {
        if (it.value().shaderFile == shaderFile) return &it.value();
    }
    return nullptr;
}

QVector<EffectDef> EffectRegistry::all() { return store().values(); }

QVariant EffectRegistry::interpolateValue(const QVariant& a, const QVariant& b, double t) {
    // Interpolación lineal. Los int se redondean; los tipos no numéricos
    // saltan al valor del keyframe siguiente.
    if (a.userType() == QMetaType::Double || a.userType() == QMetaType::Float) {
        return QVariant::fromValue(static_cast<float>(a.toDouble() +
                                                      (b.toDouble() - a.toDouble()) * t));
    }
    if (a.userType() == QMetaType::Int) {
        return static_cast<int>(qRound(a.toInt() + (b.toInt() - a.toInt()) * t));
    }
    if (a.canConvert<QVector2D>() && b.canConvert<QVector2D>()) {
        const QVector2D va = a.value<QVector2D>();
        const QVector2D vb = b.value<QVector2D>();
        return QVariant::fromValue(va + (vb - va) * static_cast<float>(t));
    }
    if (a.canConvert<QVector3D>() && b.canConvert<QVector3D>()) {
        const QVector3D va = a.value<QVector3D>();
        const QVector3D vb = b.value<QVector3D>();
        return QVariant::fromValue(va + (vb - va) * static_cast<float>(t));
    }
    if (a.canConvert<QVector4D>() && b.canConvert<QVector4D>()) {
        const QVector4D va = a.value<QVector4D>();
        const QVector4D vb = b.value<QVector4D>();
        return QVariant::fromValue(va + (vb - va) * static_cast<float>(t));
    }
    return b;
}

QVariantMap EffectRegistry::evaluate(const EffectDef& def,
                                     const QHash<QString, QVector<ParamKeyframe>>& keyframes,
                                     qint64 timeUs,
                                     const QVariantMap& overrides) {
    QVariantMap values;
    // 1. Valores por defecto de cada parámetro.
    for (const EffectParamDef& p : def.params) values.insert(p.name, p.defaultValue);
    // 2. Valores fijos del efecto (p. ej. mask-circle: u_shape = 1).
    for (auto it = def.fixedValues.constBegin(); it != def.fixedValues.constEnd(); ++it) {
        values.insert(it.key(), it.value());
    }
    // 3. Keyframes: interpolación lineal entre los dos vecinos del instante.
    for (auto it = keyframes.constBegin(); it != keyframes.constEnd(); ++it) {
        const QString& paramName = it.key();
        const QVector<ParamKeyframe>& keys = it.value();
        if (keys.isEmpty() || !values.contains(paramName)) continue;
        QVector<ParamKeyframe> sorted = keys;
        std::sort(sorted.begin(), sorted.end(),
                  [](const ParamKeyframe& a, const ParamKeyframe& b) {
                      return a.timeUs < b.timeUs;
                  });
        if (timeUs <= sorted.first().timeUs) {
            values.insert(paramName, sorted.first().value);
        } else if (timeUs >= sorted.last().timeUs) {
            values.insert(paramName, sorted.last().value);
        } else {
            for (int i = 0; i + 1 < sorted.size(); ++i) {
                if (timeUs >= sorted[i].timeUs && timeUs <= sorted[i + 1].timeUs) {
                    const double span = static_cast<double>(sorted[i + 1].timeUs -
                                                            sorted[i].timeUs);
                    const double t = span > 0.0
                                         ? static_cast<double>(timeUs - sorted[i].timeUs) / span
                                         : 0.0;
                    values.insert(paramName, interpolateValue(sorted[i].value,
                                                              sorted[i + 1].value, t));
                    break;
                }
            }
        }
    }
    // 4. Overrides del motor (u_time, u_amount, parámetros del panel).
    for (auto it = overrides.constBegin(); it != overrides.constEnd(); ++it) {
        values.insert(it.key(), it.value());
    }
    return values;
}

void EffectRegistry::registerBuiltins() {
    using PT = EffectParamType;
    auto param = [](const char* name, PT type, QVariant def, double mn, double mx,
                    const char* label) {
        return EffectParamDef{QString::fromLatin1(name), type, std::move(def), mn, mx,
                              QString::fromLatin1(label)};
    };
    // NOTA: el orden de `params` DEBE coincidir con el orden del bloque
    // `Params` del .frag correspondiente (ver su comentario de cabecera).
    // El layout std140 se deriva de esta lista en RenderGraph.
    registerEffect({"glitch", "Glitch", "Desplazamiento RGB", "glitch", "effect",
                    {param("u_time", PT::Float, 0.0f, 0, 0, "Tiempo"),
                     param("u_amount", PT::Float, 1.0f, 0, 1, "Intensidad")}});
    registerEffect({"pixel", "Pixelado", "Mosaico retro", "pixel", "effect",
                    {param("u_blocks", PT::Vec2, QVariant::fromValue(QVector2D(80, 45)),
                           2, 320, "Bloques"),
                     param("u_grid", PT::Float, 0.0f, 0, 1, "Rejilla"),
                     param("u_gridColor", PT::Vec3,
                           QVariant::fromValue(QVector3D(0, 0, 0)), 0, 1, "Color rejilla")}});
    registerEffect({"shake", "Sacudida", "Temblor de cámara", "shake", "effect",
                    {param("u_time", PT::Float, 0.0f, 0, 0, "Tiempo"),
                     param("u_amount", PT::Float, 1.0f, 0, 1, "Intensidad"),
                     param("u_frequency", PT::Float, 12.0f, 1, 60, "Frecuencia"),
                     param("u_rotation", PT::Float, 0.02f, 0, 0.1, "Rotación")}});
    registerEffect({"wave", "Onda", "Ondulación", "wave", "effect",
                    {param("u_time", PT::Float, 0.0f, 0, 0, "Tiempo"),
                     param("u_amplitude", PT::Float, 0.01f, 0, 0.05, "Amplitud"),
                     param("u_frequency", PT::Float, 6.0f, 1, 40, "Frecuencia"),
                     param("u_speed", PT::Float, 1.0f, 0, 5, "Velocidad"),
                     param("u_vertical", PT::Float, 0.0f, 0, 1, "Vertical")}});
    registerEffect({"vhsfx", "VHS", "Ruido de cinta", "vhs", "effect",
                    {param("u_time", PT::Float, 0.0f, 0, 0, "Tiempo"),
                     param("u_amount", PT::Float, 1.0f, 0, 1, "Intensidad"),
                     param("u_wiggle", PT::Float, 1.0f, 0, 1, "Wiggle"),
                     param("u_noise", PT::Float, 1.0f, 0, 1, "Ruido"),
                     param("u_scanlines", PT::Float, 1.0f, 0, 1, "Scanlines")}});
    registerEffect({"chroma", "Chroma key", "Quita el verde", "chroma", "effect",
                    {param("u_keyColor", PT::Vec3,
                           QVariant::fromValue(QVector3D(0, 1, 0)), 0, 1, "Color clave"),
                     param("u_tolerance", PT::Float, 0.10f, 0, 1, "Tolerancia"),
                     param("u_smooth", PT::Float, 0.10f, 0, 1, "Suavizado"),
                     param("u_spill", PT::Float, 0.5f, 0, 1, "Derrame")}});
    // mask-circle y mask-rect comparten el shader "mask": solo cambia el
    // valor fijo de u_shape. Así se añade una variante sin shader nuevo.
    registerEffect({"mask-circle", "Máscara círculo", "Recorte circular", "mask", "effect",
                    {param("u_shape", PT::Int, 1, 0, 2, "Forma"),
                     param("u_center", PT::Vec2,
                           QVariant::fromValue(QVector2D(0.5f, 0.5f)), 0, 1, "Centro"),
                     param("u_size", PT::Vec2,
                           QVariant::fromValue(QVector2D(0.8f, 0.8f)), 0, 1, "Tamaño"),
                     param("u_feather", PT::Float, 0.05f, 0, 0.5, "Suavizado"),
                     param("u_invert", PT::Float, 0.0f, 0, 1, "Invertir")},
                    {{"u_shape", 1}}});
    registerEffect({"mask-rect", "Máscara rectángulo", "Recorte central", "mask", "effect",
                    {param("u_shape", PT::Int, 0, 0, 2, "Forma"),
                     param("u_center", PT::Vec2,
                           QVariant::fromValue(QVector2D(0.5f, 0.5f)), 0, 1, "Centro"),
                     param("u_size", PT::Vec2,
                           QVariant::fromValue(QVector2D(0.8f, 0.8f)), 0, 1, "Tamaño"),
                     param("u_feather", PT::Float, 0.05f, 0, 0.5, "Suavizado"),
                     param("u_invert", PT::Float, 0.0f, 0, 1, "Invertir")},
                    {{"u_shape", 0}}});
    // Etapas de color y transiciones: también pasan por el registro para
    // que su layout de uniforms tenga la misma fuente de verdad.
    registerEffect({"color_grade", "Corrección de color", "Estilo Lumetri",
                    "color_grade", "color",
                    {param("u_exposure", PT::Float, 0.0f, -5, 5, "Exposición"),
                     param("u_temperature", PT::Float, 0.0f, -1, 1, "Temperatura"),
                     param("u_tint", PT::Float, 0.0f, -1, 1, "Tinte"),
                     param("u_brightness", PT::Float, 0.0f, -1, 1, "Brillo"),
                     param("u_contrast", PT::Float, 1.0f, 0, 2, "Contraste"),
                     param("u_saturation", PT::Float, 1.0f, 0, 2, "Saturación"),
                     param("u_highlights", PT::Float, 0.0f, -1, 1, "Luces"),
                     param("u_shadows", PT::Float, 0.0f, -1, 1, "Sombras"),
                     param("u_whites", PT::Float, 0.0f, -1, 1, "Blancos"),
                     param("u_blacks", PT::Float, 0.0f, -1, 1, "Negros"),
                     param("u_vignette", PT::Float, 0.0f, 0, 1, "Viñeta"),
                     param("u_useCurve", PT::Float, 0.0f, 0, 1, "Usar curva")}});
    registerEffect({"transition_mix", "Mezcla de transición", "Mezcla de 2 clips",
                    "transition_mix", "transition",
                    {param("u_progress", PT::Float, 0.0f, 0, 1, "Progreso"),
                     param("u_mode", PT::Int, 0, 0, 7, "Modo"),
                     param("u_direction", PT::Vec2,
                           QVariant::fromValue(QVector2D(1, 0)), -1, 1, "Dirección"),
                     param("u_feather", PT::Float, 0.05f, 0, 0.5, "Suavizado")}});
    // Efecto de ejemplo (plantilla documentada): demuestra el mecanismo
    // completo sin tocar el motor. No está en el catálogo todavía.
    registerEffect({"example_pulse", "Pulso (ejemplo)", "Plantilla de efecto nuevo",
                    "EXAMPLE_effect_template", "effect",
                    {param("u_time", PT::Float, 0.0f, 0, 0, "Tiempo"),
                     param("u_amount", PT::Float, 0.5f, 0, 1, "Intensidad"),
                     param("u_speed", PT::Float, 1.0f, 0, 5, "Velocidad")}});
}

}  // namespace keakon
