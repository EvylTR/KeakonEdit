// KeakonEdit — multicámara (2 ángulos, v1).
//
// Sincroniza dos ángulos del mismo momento (dos cámaras grabando a la vez)
// por audio o por marca de tiempo, y permite cambiar de ángulo con un clic
// en la línea de tiempo. El clip de multicámara se comporta como un clip
// de video normal: en cada instante muestra el ángulo activo.
//
// Fase 2 (no en v1): seguimiento completo — más de 2 ángulos, sincronía
// automática por huella de audio (correlación), vista previa con los dos
// ángulos a la vez y cambio de ángulo con atajos de teclado en reproducción.
#pragma once

#include <QPair>
#include <QString>
#include <QVector>

#include "Project.h"

// Un ángulo de una toma multicámara.
struct MulticamAngle {
    QString clipId;     // id del Clip de origen en el proyecto
    QString source;     // ruta del archivo de ese ángulo (del Material)
    double offsetSec = 0.0;  // desfase respecto al ángulo 0 (segundos)
};

// Sincronización entre dos ángulos.
struct MulticamSync {
    MulticamAngle angleA;
    MulticamAngle angleB;
    // Desfase medido entre A y B en segundos (B suena/ocurre `offsetSec`
    // después que A). Positivo = B va por detrás.
    double offsetSec = 0.0;

    // Sincroniza por marca de tiempo: si ambos clips empiezan a grabar en
    // el mismo instante, el desfase es la diferencia de sus inicios
    // (Project.h v2: startUs en microsegundos).
    static MulticamSync byTimestamp(const Project& project, const Clip& clipA,
                                    const Clip& clipB);
    // Sincroniza por audio: `audioOffsetSec` es el desfase medido (p. ej.
    // con correlación de la forma de onda; en v1 lo aporta el usuario o
    // una medición externa, no se calcula aquí).
    static MulticamSync byAudio(const Project& project, const Clip& clipA,
                                const Clip& clipB, double audioOffsetSec);
};

// Clip de multicámara en la línea de tiempo: un solo clip que contiene
// dos ángulos y un mapa de cambios (en qué instante cambia el ángulo).
class MulticamClip {
public:
    MulticamClip() = default;
    MulticamClip(const MulticamAngle& angleA, const MulticamAngle& angleB,
                 double startSec, double durationSec);

    // Cambia el ángulo activo a partir de `timeSec` (tiempo de línea de
    // tiempo, en segundos). Devuelve false si el ángulo no es 0 o 1.
    bool switchClip(double timeSec, int angle);
    // Ángulo activo en un instante (0 = A, 1 = B).
    int activeAngle(double timeSec) const;
    // Fuente (ruta) que se ve en un instante.
    QString sourceAt(double timeSec) const;

    double start() const { return m_startSec; }
    double duration() const { return m_durationSec; }
    double end() const { return m_startSec + m_durationSec; }
    const MulticamAngle& angleA() const { return m_angleA; }
    const MulticamAngle& angleB() const { return m_angleB; }
    // Lista de cambios (tiempo, ángulo nuevo), ordenada.
    const QVector<QPair<double, int>>& switches() const { return m_switches; }

    // Convierte el clip multicámara en un Clip normal del proyecto para
    // guardarlo en .keakon: crea el Material del ángulo activo al inicio
    // en el pool del proyecto (Project.h v2) y guarda los cambios de
    // ángulo en el nombre (fase 2 lo guardará como lista de ángulos).
    Clip toClip(Project& project, const QString& id, const QString& name) const;

private:
    MulticamAngle m_angleA;
    MulticamAngle m_angleB;
    double m_startSec = 0.0;
    double m_durationSec = 0.0;
    QVector<QPair<double, int>> m_switches;  // (tiempo, ángulo 0|1)
};
