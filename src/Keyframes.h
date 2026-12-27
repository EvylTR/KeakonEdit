// KeakonEdit — keyframes y rampas de velocidad (C++ puro, sin Qt).
//
// Autor: Deybi Diaz.
// Los keyframes animan cualquier propiedad de un clip (opacidad, escala,
// volumen, parámetros de Lumetri...) en tiempo de clip, en microsegundos.
// El easing de un keyframe describe cómo se interpola DESDE ese keyframe
// HASTA el siguiente. Las rampas de velocidad mapean tiempo de línea de
// tiempo -> tiempo de origen del material (0.25x–4x).
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace keakon {

// Easing Bézier cúbico (curva CSS-like): puntos de control en [0,1].
// (0,0)-(1,1) es lineal. Equivale a cubic-bezier() de CSS / CapCut.
struct BezierEasing {
    double leftX = 0.0;   // control de salida, eje tiempo
    double leftY = 0.0;   // control de salida, eje valor
    double rightX = 1.0;  // control de entrada, eje tiempo
    double rightY = 1.0;  // control de entrada, eje valor

    static BezierEasing linear() { return BezierEasing{0.0, 0.0, 1.0, 1.0}; }
    static BezierEasing easeIn() { return BezierEasing{0.42, 0.0, 1.0, 1.0}; }
    static BezierEasing easeOut() { return BezierEasing{0.0, 0.0, 0.58, 1.0}; }
    static BezierEasing easeInOut() { return BezierEasing{0.42, 0.0, 0.58, 1.0}; }

    // Aplica el easing a t en [0,1] y devuelve el progreso eased en [0,1].
    // Resuelve la Bézier cúbica por bisección sobre el eje X (monótona
    // porque los controles están en [0,1]).
    double apply(double t) const;
};

// Un keyframe: valor en un instante (tiempo local del clip, en µs).
// `easing` interpola desde este keyframe hasta el siguiente.
struct Keyframe {
    int64_t timeUs = 0;
    double value = 0.0;
    BezierEasing easing = BezierEasing::linear();
};

// Pista de keyframes de una propiedad (p. ej. "opacity", "scale").
class KeyframeTrack {
public:
    // Inserta el keyframe ordenado por tiempo; si ya existe uno en ese
    // instante, lo reemplaza.
    void addKeyframe(const Keyframe& kf);
    bool removeKeyframe(int64_t timeUs);
    void clear() { m_keys.clear(); }
    bool empty() const { return m_keys.empty(); }
    std::size_t size() const { return m_keys.size(); }
    const std::vector<Keyframe>& keyframes() const { return m_keys; }

    // Valor interpolado en el instante `us` (tiempo local del clip).
    // Antes del primer keyframe devuelve su valor; después del último,
    // el valor del último. Un solo keyframe = valor constante.
    double interpolate(int64_t us) const;

private:
    std::vector<Keyframe> m_keys;  // siempre ordenados por timeUs
};

// Rampa de velocidad: factor de reproducción variable a lo largo del clip.
// El factor 1.0 es velocidad normal; 0.25x cámara lenta, 4x rápido.
// Los tiempos son locales al clip, en microsegundos.
struct RampPoint {
    int64_t timelineUs = 0;  // instante en la línea de tiempo del clip
    double factor = 1.0;     // 0.25 .. 4.0
};

class SpeedRamp {
public:
    static constexpr double kMinFactor = 0.25;
    static constexpr double kMaxFactor = 4.0;

    // Factor constante durante todo el clip.
    static SpeedRamp linear(double factor);
    // De `from` a `to` con aceleración progresiva (empieza lento).
    static SpeedRamp easeIn(double from, double to, int64_t durationUs);
    // De `from` a `to` con deceleración progresiva (termina lento).
    static SpeedRamp easeOut(double from, double to, int64_t durationUs);
    // Suave: acelera al principio y frena al final (curva en S).
    static SpeedRamp smooth(double from, double to, int64_t durationUs);

    void addPoint(const RampPoint& p);
    void clear() { m_points.clear(); }
    bool empty() const { return m_points.empty(); }
    const std::vector<RampPoint>& points() const { return m_points; }

    // Factor de velocidad en el instante `timelineUs` (interpolación
    // lineal entre puntos; fuera de rango, el factor del extremo).
    double factorAt(int64_t timelineUs) const;

    // Tiempo de origen del material correspondiente al instante
    // `timelineUs` (integra el factor: a 2x, 1 s de timeline = 2 s de
    // origen). Devuelve 0 para tiempos <= 0.
    int64_t mapTimelineToSource(int64_t timelineUs) const;

    // Inversa: instante de timeline que muestra el fotograma de origen
    // `sourceUs` (bisección sobre mapTimelineToSource, monótona).
    int64_t mapSourceToTimeline(int64_t sourceUs) const;

private:
    static double clampFactor(double f) {
        return std::max(kMinFactor, std::min(kMaxFactor, f));
    }
    std::vector<RampPoint> m_points;  // ordenados por timelineUs
};

}  // namespace keakon
