// KeakonEdit — keyframes y rampas de velocidad.
#include "Keyframes.h"

namespace keakon {
namespace {

// Bézier cúbica 1D con P0=0, P3=1.
double cubic(double t, double p1, double p2) {
    const double u = 1.0 - t;
    return 3.0 * u * u * t * p1 + 3.0 * u * t * t * p2 + t * t * t;
}

}  // namespace

double BezierEasing::apply(double t) const {
    if (t <= 0.0) return 0.0;
    if (t >= 1.0) return 1.0;
    // Lineal: atajo exacto (evita error numérico).
    if (leftX == 0.0 && leftY == 0.0 && rightX == 1.0 && rightY == 1.0)
        return t;
    // Bisección sobre x(u) = t (x es monótona con controles en [0,1]).
    double lo = 0.0, hi = 1.0, u = t;
    for (int i = 0; i < 32; ++i) {
        u = 0.5 * (lo + hi);
        if (cubic(u, leftX, rightX) < t)
            lo = u;
        else
            hi = u;
    }
    return cubic(u, leftY, rightY);
}

void KeyframeTrack::addKeyframe(const Keyframe& kf) {
    auto it = std::lower_bound(
        m_keys.begin(), m_keys.end(), kf.timeUs,
        [](const Keyframe& k, int64_t t) { return k.timeUs < t; });
    if (it != m_keys.end() && it->timeUs == kf.timeUs)
        *it = kf;  // reemplaza el keyframe en ese instante
    else
        m_keys.insert(it, kf);
}

bool KeyframeTrack::removeKeyframe(int64_t timeUs) {
    auto it = std::find_if(m_keys.begin(), m_keys.end(),
                           [timeUs](const Keyframe& k) {
                               return k.timeUs == timeUs;
                           });
    if (it == m_keys.end()) return false;
    m_keys.erase(it);
    return true;
}

double KeyframeTrack::interpolate(int64_t us) const {
    if (m_keys.empty()) return 0.0;
    if (us <= m_keys.front().timeUs) return m_keys.front().value;
    if (us >= m_keys.back().timeUs) return m_keys.back().value;
    // Segmento [i, i+1] que contiene a `us`.
    for (std::size_t i = 0; i + 1 < m_keys.size(); ++i) {
        const Keyframe& a = m_keys[i];
        const Keyframe& b = m_keys[i + 1];
        if (us < a.timeUs || us > b.timeUs) continue;
        if (b.timeUs == a.timeUs) return b.value;
        const double t = static_cast<double>(us - a.timeUs) /
                         static_cast<double>(b.timeUs - a.timeUs);
        const double eased = a.easing.apply(t);
        return a.value + (b.value - a.value) * eased;
    }
    return m_keys.back().value;  // no debería alcanzarse
}

SpeedRamp SpeedRamp::linear(double factor) {
    SpeedRamp r;
    r.m_points.push_back(RampPoint{0, clampFactor(factor)});
    return r;
}

SpeedRamp SpeedRamp::easeIn(double from, double to, int64_t durationUs) {
    SpeedRamp r;
    const double f0 = clampFactor(from), f1 = clampFactor(to);
    const int64_t d = durationUs > 0 ? durationUs : 1;
    // Muestreo de una curva ease-in (t^2) en 8 tramos.
    for (int i = 0; i <= 8; ++i) {
        const double t = static_cast<double>(i) / 8.0;
        r.m_points.push_back(
            RampPoint{static_cast<int64_t>(t * d), f0 + (f1 - f0) * t * t});
    }
    return r;
}

SpeedRamp SpeedRamp::easeOut(double from, double to, int64_t durationUs) {
    SpeedRamp r;
    const double f0 = clampFactor(from), f1 = clampFactor(to);
    const int64_t d = durationUs > 0 ? durationUs : 1;
    // Curva ease-out (1-(1-t)^2) en 8 tramos.
    for (int i = 0; i <= 8; ++i) {
        const double t = static_cast<double>(i) / 8.0;
        const double e = 1.0 - (1.0 - t) * (1.0 - t);
        r.m_points.push_back(
            RampPoint{static_cast<int64_t>(t * d), f0 + (f1 - f0) * e});
    }
    return r;
}

SpeedRamp SpeedRamp::smooth(double from, double to, int64_t durationUs) {
    SpeedRamp r;
    const double f0 = clampFactor(from), f1 = clampFactor(to);
    const int64_t d = durationUs > 0 ? durationUs : 1;
    // Curva en S (smoothstep 3t^2-2t^3): acelera y frena.
    for (int i = 0; i <= 8; ++i) {
        const double t = static_cast<double>(i) / 8.0;
        const double e = t * t * (3.0 - 2.0 * t);
        r.m_points.push_back(
            RampPoint{static_cast<int64_t>(t * d), f0 + (f1 - f0) * e});
    }
    return r;
}

void SpeedRamp::addPoint(const RampPoint& pIn) {
    RampPoint p = pIn;
    p.factor = clampFactor(p.factor);
    auto it = std::lower_bound(
        m_points.begin(), m_points.end(), p.timelineUs,
        [](const RampPoint& r, int64_t t) { return r.timelineUs < t; });
    if (it != m_points.end() && it->timelineUs == p.timelineUs)
        *it = p;
    else
        m_points.insert(it, p);
}

double SpeedRamp::factorAt(int64_t timelineUs) const {
    if (m_points.empty()) return 1.0;
    if (timelineUs <= m_points.front().timelineUs)
        return m_points.front().factor;
    if (timelineUs >= m_points.back().timelineUs)
        return m_points.back().factor;
    for (std::size_t i = 0; i + 1 < m_points.size(); ++i) {
        const RampPoint& a = m_points[i];
        const RampPoint& b = m_points[i + 1];
        if (timelineUs < a.timelineUs || timelineUs > b.timelineUs) continue;
        if (b.timelineUs == a.timelineUs) return b.factor;
        const double t = static_cast<double>(timelineUs - a.timelineUs) /
                         static_cast<double>(b.timelineUs - a.timelineUs);
        return a.factor + (b.factor - a.factor) * t;
    }
    return m_points.back().factor;
}

int64_t SpeedRamp::mapTimelineToSource(int64_t timelineUs) const {
    if (timelineUs <= 0 || m_points.empty()) return 0;
    // Integral del factor por trapecios entre 0 y timelineUs.
    double area = 0.0;
    int64_t prevT = 0;
    double prevF = factorAt(0);
    // Recorre los puntos dentro del rango y el punto final.
    std::vector<int64_t> cuts;
    for (const RampPoint& p : m_points)
        if (p.timelineUs > 0 && p.timelineUs < timelineUs)
            cuts.push_back(p.timelineUs);
    cuts.push_back(timelineUs);
    for (int64_t t : cuts) {
        const double f = factorAt(t);
        area += 0.5 * (prevF + f) * static_cast<double>(t - prevT);
        prevT = t;
        prevF = f;
    }
    return static_cast<int64_t>(std::llround(area));
}

int64_t SpeedRamp::mapSourceToTimeline(int64_t sourceUs) const {
    if (sourceUs <= 0 || m_points.empty()) return 0;
    // Bisección: mapTimelineToSource es monótona creciente (factor > 0).
    int64_t lo = 0;
    // Cota superior: a factor mínimo 0.25, el timeline necesario es <= 4x.
    int64_t hi = sourceUs * 4 + 1;
    for (int i = 0; i < 64; ++i) {
        const int64_t mid = lo + (hi - lo) / 2;
        if (mapTimelineToSource(mid) < sourceUs)
            lo = mid;
        else
            hi = mid;
        if (hi - lo <= 1) break;
    }
    return hi;
}

}  // namespace keakon
