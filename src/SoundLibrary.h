// KeakonEdit — biblioteca de sonidos nativos sintetizados.
//
// Los sonidos de KeakonEdit NO son archivos descargados ni de internet:
// se generan en código (síntesis por muestras: senos, ruido y envolventes)
// y se escriben como .wav cuando hace falta usarlos (importar como clip
// de audio o mezclar en la exportación con FFmpeg).
//
// Sonidos incluidos en v1 (todos sintetizados, sin archivos externos):
//   pop, whoosh, ding, bajo, aplauso, riser.
// Cada uno es un generador: una función que produce muestras float en
// [-1, 1] a una frecuencia de muestreo dada.
//
// Añadir un sonido nuevo después (sin tocar el motor):
//   1. Escribir su generador (una función double -> muestras, ver los
//      generadores de abajo como ejemplo: seno, ruido, envolvente).
//   2. Registrarlo al arrancar:
//        keakon::SoundLibrary::registerSound(
//            {"mi-sonido", "Mi sonido", 0.5},
//            [](double sampleRate, double durationSec) {
//                return keakon::synthTone(sampleRate, durationSec,
//                                         440.0, 0.5);
//            });
//   3. Listo: aparece en la biblioteca, se puede previsualizar y se
//      exporta como .wav a la caché para usarlo en el proyecto.
//
// La generación es determinista (semilla fija para el ruido): el mismo
// sonido suena igual en cada ejecución.
#pragma once

#include <QByteArray>
#include <QString>
#include <QVector>

#include <functional>

namespace keakon {

// Un sonido de la biblioteca.
struct SynthSound {
    QString id;          // p. ej. "pop"
    QString name;        // p. ej. "Pop"
    double durationSec;  // duración en segundos
};

// Generador de un sonido: produce muestras float [-1, 1].
using SoundGenerator =
    std::function<QVector<float>(double sampleRate, double durationSec)>;

class SoundLibrary {
public:
    static constexpr int kSampleRate = 44100;  // Hz, mono, 16 bits

    // Sonidos incluidos (los 6 de v1 + los registrados después).
    static QVector<SynthSound> sounds();
    static const SynthSound* findSound(const QString& id);

    // Registra un sonido nuevo (devuelve false si el id ya existe).
    static bool registerSound(const SynthSound& sound, SoundGenerator generator);

    // Genera las muestras del sonido (vacío si el id no existe).
    static QVector<float> generate(const QString& id,
                                   double sampleRate = kSampleRate);
    // Genera el .wav completo (cabecera RIFF + PCM 16 bits, mono).
    static QByteArray toWav(const QString& id,
                            double sampleRate = kSampleRate);
    // Escribe el .wav del sonido en la caché local
    // (CacheLocation/KeakonEdit/sounds/<id>.wav) y devuelve su ruta.
    // Vacío si el id no existe o no se pudo escribir.
    static QString saveToCache(const QString& id);

    // --- Bloques de síntesis (para escribir generadores nuevos) ---
    // Tono senoidal con barrido de frecuencia (f0 -> f1) y envolvente.
    static QVector<float> synthTone(double sampleRate, double durationSec,
                                    double freqStart, double freqEnd,
                                    double decay = 6.0);
    // Ruido blanco con envolvente y filtro paso bajo de un polo con
    // barrido de corte (cutoffStart -> cutoffEnd).
    static QVector<float> synthNoise(double sampleRate, double durationSec,
                                     double cutoffStart, double cutoffEnd,
                                     double decay = 3.0);
    // Mezcla dos señales muestra a muestra (recorta a [-1, 1]).
    static QVector<float> mix(const QVector<float>& a, const QVector<float>& b);
};

}  // namespace keakon
