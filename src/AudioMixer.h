// KeakonEdit — mezclador de audio por pista (5 pistas).
//
// Volumen por pista, keyframes de volumen, ducking (la música baja cuando
// hay voz) y normalización loudnorm en la exportación. Todo se traduce a
// filtros FFmpeg (volume / afade / atempo / amix / sidechaincompress /
// loudnorm): el mezclador no procesa audio en C++, construye la cadena
// que FFmpeg ejecuta en la exportación.
//
// Pistas (índices del Project::tracks): 0 Texto, 1 Overlay, 2 Video,
// 3 Voz/Audio, 4 Música. Solo 2, 3 y 4 aportan audio; Texto y Overlay
// nunca tienen volumen.
#pragma once

#include <QMap>
#include <QPair>
#include <QString>
#include <QVector>

#include "Project.h"

// Un punto de automatización de volumen: en `timeSec` el volumen pasa a
// ser `volume` (0.0 = silencio, 1.0 = original).
struct VolumeKeyframe {
    double timeSec = 0.0;
    double volume = 1.0;
};

// Ajustes de mezcla de una pista.
struct TrackMixSettings {
    double volume = 1.0;                 // volumen base de la pista
    QVector<VolumeKeyframe> keyframes;   // automatización (ordenada por tiempo)
    bool ducking = false;                // ¿esta pista baja cuando hay voz?
    double duckAmount = 0.6;             // cuánto baja (0..1, 0.6 = -60%)
};

class AudioMixer {
public:
    AudioMixer() = default;

    void setTrackVolume(int trackIndex, double volume);
    void setTrackDucking(int trackIndex, bool enabled, double amount = 0.6);
    void addVolumeKeyframe(int trackIndex, double timeSec, double volume);
    void clearKeyframes(int trackIndex);

    double trackVolume(int trackIndex) const;
    // Volumen efectivo de una pista en un instante (keyframes interpolados
    // linealmente; fuera de rango, el valor del keyframe más cercano).
    double volumeAt(int trackIndex, double timeSec) const;

    // Construye la parte de audio del filter_complex para el proyecto.
    // Devuelve "" si el proyecto no tiene audio. La salida es la etiqueta
    // [aout]. `normalize` añade loudnorm al final (EBU R128, -16 LUFS).
    // `ducking` activa sidechaincompress: la pista Música baja cuando la
    // pista Voz/Audio suena.
    QString buildAudioFilter(const Project& project, bool normalize = true,
                             bool ducking = true) const;

    // Cadena loudnorm de un solo paso para la mezcla final.
    static QString loudnormFilter();
    // Filtro de volumen con keyframes para un clip concreto (expresión
    // `volume='...' :eval=frame` de FFmpeg).
    static QString volumeExpression(const QVector<VolumeKeyframe>& keyframes,
                                    double baseVolume);

    // Detecta rangos de silencio en un archivo con `silencedetect` y
    // devuelve pares (inicioSeg, finSeg). `thresholdDb` p. ej. "-40dB",
    // `minDurationSec` p. ej. 0.5. Vacío si FFmpeg no está o no hay silencios.
    // Ejecuta FFmpeg de forma síncrona (proceso corto); llamarlo desde un
    // hilo o con la interfaz bloqueada lo menos posible.
    static QVector<QPair<double, double>> silenceRanges(
        const QString& ffmpegExe, const QString& filePath,
        const QString& thresholdDb = "-40dB", double minDurationSec = 0.5);

private:
    QMap<int, TrackMixSettings> m_settings;  // ajustes por índice de pista
};
