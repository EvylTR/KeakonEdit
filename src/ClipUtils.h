// KeakonEdit — ayudas para trabajar con el modelo de proyecto v2.
//
// Project.h v2 guarda todos los tiempos en microsegundos (qint64) y los
// medios en un pool de materiales (Clip::materialId). Estas funciones
// convierten a segundos (lo que usan la línea de tiempo, FFmpeg y la
// interfaz) y resuelven la ruta de un clip desde su material.
#pragma once

#include <QString>

#include "Project.h"

namespace keakon {

// Microsegundos <-> segundos.
inline double usToSec(qint64 us) {
    return static_cast<double>(us) / 1'000'000.0;
}
inline qint64 secToUs(double seconds) {
    return static_cast<qint64>(seconds * 1'000'000.0 + 0.5);
}

// Tiempos de un clip en segundos (línea de tiempo).
inline double clipStartSec(const Clip& clip) { return usToSec(clip.startUs); }
inline double clipDurationSec(const Clip& clip) {
    return usToSec(clip.durationUs);
}
inline double clipEndSec(const Clip& clip) {
    return usToSec(clip.startUs + clip.durationUs);
}

// Ruta del archivo de un clip (desde su material). Para clips de texto
// devuelve el contenido del texto; para capas de ajuste, vacío.
inline QString clipSource(const Project& project, const Clip& clip) {
    if (clip.type == "text") return clip.textContent;
    if (!clip.materialId.isEmpty()) {
        if (const Material* m = project.findMaterial(clip.materialId))
            return m->source;
    }
    return QString();
}

// ¿El clip tiene medio con archivo (y por tanto una entrada -i en FFmpeg)?
inline bool clipHasMedia(const Clip& clip) {
    return clip.type == "video" || clip.type == "audio" ||
           clip.type == "image" || clip.type == "sticker";
}

// Cadena de filtros FFmpeg del Lumetri del clip (vacía si es identidad).
inline QString clipLumetriFilters(const Clip& clip) {
    if (clip.lumetri.isIdentity()) return QString();
    return QString::fromStdString(clip.lumetri.toFfmpegFilters());
}

}  // namespace keakon
