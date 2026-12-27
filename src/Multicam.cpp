// KeakonEdit — multicámara (2 ángulos, v1).
#include "Multicam.h"

MulticamSync MulticamSync::byTimestamp(const Project& project,
                                       const Clip& clipA, const Clip& clipB) {
    MulticamSync sync;
    const Material* matA = project.findMaterial(clipA.materialId);
    const Material* matB = project.findMaterial(clipB.materialId);
    sync.angleA = {clipA.id, matA ? matA->source : QString(), 0.0};
    sync.angleB = {clipB.id, matB ? matB->source : QString(),
                   (clipB.startUs - clipA.startUs) / 1e6};
    sync.offsetSec = (clipB.startUs - clipA.startUs) / 1e6;
    return sync;
}

MulticamSync MulticamSync::byAudio(const Project& project, const Clip& clipA,
                                   const Clip& clipB, double audioOffsetSec) {
    MulticamSync sync;
    const Material* matA = project.findMaterial(clipA.materialId);
    const Material* matB = project.findMaterial(clipB.materialId);
    sync.angleA = {clipA.id, matA ? matA->source : QString(), 0.0};
    sync.angleB = {clipB.id, matB ? matB->source : QString(), audioOffsetSec};
    sync.offsetSec = audioOffsetSec;
    return sync;
}

MulticamClip::MulticamClip(const MulticamAngle& angleA,
                           const MulticamAngle& angleB, double startSec,
                           double durationSec)
    : m_angleA(angleA),
      m_angleB(angleB),
      m_startSec(startSec),
      m_durationSec(durationSec) {}

bool MulticamClip::switchClip(double timeSec, int angle) {
    if (angle != 0 && angle != 1) return false;
    if (timeSec < m_startSec || timeSec > end()) return false;
    // Si ya hay un cambio en ese instante, se sustituye.
    for (auto& sw : m_switches) {
        if (qFuzzyCompare(sw.first, timeSec)) {
            sw.second = angle;
            return true;
        }
    }
    int pos = 0;
    while (pos < m_switches.size() && m_switches[pos].first < timeSec) ++pos;
    m_switches.insert(pos, {timeSec, angle});
    return true;
}

int MulticamClip::activeAngle(double timeSec) const {
    int angle = 0;
    for (const auto& sw : m_switches) {
        if (timeSec >= sw.first) angle = sw.second;
        else break;
    }
    return angle;
}

QString MulticamClip::sourceAt(double timeSec) const {
    return activeAngle(timeSec) == 0 ? m_angleA.source : m_angleB.source;
}

Clip MulticamClip::toClip(Project& project, const QString& id,
                          const QString& name) const {
    Clip clip;
    clip.id = id;
    clip.name = name;
    clip.type = "video";
    Material mat;
    mat.kind = "video";
    mat.source = m_angleA.source;  // ángulo inicial; los cambios van en v2
    mat.name = name;
    mat.durationUs = static_cast<qint64>(m_durationSec * 1'000'000.0 + 0.5);
    clip.materialId = project.addMaterial(mat);
    clip.startUs = static_cast<qint64>(m_startSec * 1'000'000.0 + 0.5);
    clip.durationUs = mat.durationUs;
    clip.inUs = 0;
    clip.outUs = mat.durationUs;
    clip.filterId = "original";
    clip.effectId = "none";
    clip.transitionId = "none";
    clip.speed = 1.0;
    return clip;
}
