// KeakonEdit — biblioteca de sonidos nativos sintetizados.
#define _USE_MATH_DEFINES  // M_PI en MSVC
#include "SoundLibrary.h"

#include <QDir>
#include <QFile>
#include <QtGlobal>
#include <QStandardPaths>

#include <cmath>
#include <cstring>
#include <random>

namespace keakon {
namespace {

// Registro de sonidos (base + registrados después).
struct SoundEntry {
    SynthSound info;
    SoundGenerator generator;
};

QVector<SoundEntry>& registry() {
    static QVector<SoundEntry> s = {
        {"pop", "Pop", 0.15,
         [](double sr, double d) {
             // Pop: seno que cae de 600 a 150 Hz con caída rápida.
             auto tone = SoundLibrary::synthTone(sr, d, 600.0, 150.0, 30.0);
             for (float& v : tone) v *= 0.9f;
             return tone;
         }},
        {"whoosh", "Whoosh", 0.8,
         [](double sr, double d) {
             // Whoosh: ruido con el corte subiendo de 400 a 4000 Hz.
             return SoundLibrary::synthNoise(sr, d, 400.0, 4000.0, 2.0);
         }},
        {"ding", "Ding", 1.2,
         [](double sr, double d) {
             // Ding: 880 Hz + armónico 1320 Hz, caída larga.
             auto base = SoundLibrary::synthTone(sr, d, 880.0, 880.0, 3.0);
             auto harm = SoundLibrary::synthTone(sr, d, 1320.0, 1320.0, 3.0);
             for (int i = 0; i < harm.size(); ++i) harm[i] *= 0.3f;
             return SoundLibrary::mix(base, harm);
         }},
        {"bajo", "Bajo", 0.8,
         [](double sr, double d) {
             // Bajo: 55 Hz + 110 Hz suave, caída media.
             auto base = SoundLibrary::synthTone(sr, d, 55.0, 55.0, 4.0);
             auto harm = SoundLibrary::synthTone(sr, d, 110.0, 110.0, 4.0);
             for (int i = 0; i < harm.size(); ++i) harm[i] *= 0.3f;
             return SoundLibrary::mix(base, harm);
         }},
        {"aplauso", "Aplauso", 1.0,
         [](double sr, double d) {
             // Aplauso: varias ráfagas cortas de ruido (palmadas).
             const int n = static_cast<int>(sr * d);
             QVector<float> out(n, 0.0f);
             std::mt19937 rng(12345);  // determinista
             std::uniform_real_distribution<double> pos(0.0, d * 0.7);
             std::uniform_real_distribution<double> amp(0.4, 1.0);
             for (int burst = 0; burst < 14; ++burst) {
                 const int start = static_cast<int>(pos(rng) * sr);
                 const int len = static_cast<int>(0.06 * sr);
                 const float a = static_cast<float>(amp(rng));
                 std::uniform_real_distribution<float> noise(-1.0f, 1.0f);
                 for (int i = 0; i < len && start + i < n; ++i) {
                     const double env = std::exp(-i / (0.015 * sr));
                     out[start + i] += a * noise(rng) *
                                       static_cast<float>(env) * 0.5f;
                 }
             }
             // Caída general del aplauso.
             for (int i = 0; i < n; ++i) {
                 const double t = i / sr;
                 out[i] *= static_cast<float>(std::exp(-t * 1.5));
                 out[i] = qBound(-1.0f, out[i], 1.0f);
             }
             return out;
         }},
        {"riser", "Riser", 1.5,
         [](double sr, double d) {
             // Riser: tono que sube de 200 a 1200 Hz + ruido, volumen
             // creciente y corte seco al final.
             auto tone = SoundLibrary::synthTone(sr, d, 200.0, 1200.0, 0.0);
             auto noise = SoundLibrary::synthNoise(sr, d, 800.0, 6000.0, 0.0);
             const int n = tone.size();
             for (int i = 0; i < n; ++i) {
                 const double t = i / sr;
                 const double ramp = std::min(1.0, t / (d * 0.9));
                 tone[i] = (tone[i] * 0.6f + noise[i] * 0.4f) *
                           static_cast<float>(ramp);
             }
             return tone;
         }},
    };
    return s;
}

// Escribe un entero little-endian en el buffer.
void writeU16(QByteArray& out, quint16 value) {
    out.append(static_cast<char>(value & 0xFF));
    out.append(static_cast<char>((value >> 8) & 0xFF));
}
void writeU32(QByteArray& out, quint32 value) {
    out.append(static_cast<char>(value & 0xFF));
    out.append(static_cast<char>((value >> 8) & 0xFF));
    out.append(static_cast<char>((value >> 16) & 0xFF));
    out.append(static_cast<char>((value >> 24) & 0xFF));
}

}  // namespace

QVector<SynthSound> SoundLibrary::sounds() {
    QVector<SynthSound> list;
    for (const SoundEntry& e : registry()) list.append(e.info);
    return list;
}

const SynthSound* SoundLibrary::findSound(const QString& id) {
    for (const SoundEntry& e : registry())
        if (e.info.id == id) return &e.info;
    return nullptr;
}

bool SoundLibrary::registerSound(const SynthSound& sound,
                                 SoundGenerator generator) {
    if (findSound(sound.id) || !generator) return false;
    registry().append({sound, generator});
    return true;
}

QVector<float> SoundLibrary::generate(const QString& id, double sampleRate) {
    for (const SoundEntry& e : registry()) {
        if (e.info.id == id)
            return e.generator(sampleRate, e.info.durationSec);
    }
    return {};
}

QByteArray SoundLibrary::toWav(const QString& id, double sampleRate) {
    const QVector<float> samples = generate(id, sampleRate);
    if (samples.isEmpty()) return {};
    QByteArray wav;
    const quint32 dataBytes =
        static_cast<quint32>(samples.size() * 2);  // PCM 16 bits, mono
    wav.append("RIFF");
    writeU32(wav, 36 + dataBytes);
    wav.append("WAVE");
    wav.append("fmt ");
    writeU32(wav, 16);      // tamaño del chunk fmt
    writeU16(wav, 1);       // PCM
    writeU16(wav, 1);       // mono
    writeU32(wav, static_cast<quint32>(sampleRate));
    writeU32(wav, static_cast<quint32>(sampleRate) * 2);  // byte rate
    writeU16(wav, 2);       // block align
    writeU16(wav, 16);      // bits por muestra
    wav.append("data");
    writeU32(wav, dataBytes);
    for (const float v : samples) {
        const qint16 pcm =
            static_cast<qint16>(qBound(-1.0f, v, 1.0f) * 32767.0f);
        writeU16(wav, static_cast<quint16>(pcm));
    }
    return wav;
}

QString SoundLibrary::saveToCache(const QString& id) {
    const QByteArray wav = toWav(id);
    if (wav.isEmpty()) return QString();
    const QString dir = QStandardPaths::writableLocation(
                            QStandardPaths::CacheLocation) +
                        "/KeakonEdit/sounds";
    QDir().mkpath(dir);
    const QString path = dir + "/" + id + ".wav";
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) return QString();
    file.write(wav);
    return path;
}

QVector<float> SoundLibrary::synthTone(double sampleRate, double durationSec,
                                       double freqStart, double freqEnd,
                                       double decay) {
    const int n = static_cast<int>(sampleRate * durationSec);
    QVector<float> out(n, 0.0f);
    double phase = 0.0;
    for (int i = 0; i < n; ++i) {
        const double t = i / sampleRate;
        const double frac = durationSec > 0 ? t / durationSec : 0.0;
        const double freq = freqStart + (freqEnd - freqStart) * frac;
        phase += 2.0 * M_PI * freq / sampleRate;
        const double env = std::exp(-t * decay);
        out[i] = static_cast<float>(std::sin(phase) * env);
    }
    return out;
}

QVector<float> SoundLibrary::synthNoise(double sampleRate, double durationSec,
                                        double cutoffStart, double cutoffEnd,
                                        double decay) {
    const int n = static_cast<int>(sampleRate * durationSec);
    QVector<float> out(n, 0.0f);
    std::mt19937 rng(12345);  // determinista: mismo sonido siempre
    std::uniform_real_distribution<float> dist(-1.0f, 1.0f);
    double low = 0.0;  // estado del filtro paso bajo de un polo
    for (int i = 0; i < n; ++i) {
        const double t = i / sampleRate;
        const double frac = durationSec > 0 ? t / durationSec : 0.0;
        const double cutoff = cutoffStart + (cutoffEnd - cutoffStart) * frac;
        // Coeficiente del filtro: alpha = dt / (RC + dt), RC = 1/(2*pi*fc).
        const double rc = 1.0 / (2.0 * M_PI * qMax(1.0, cutoff));
        const double dt = 1.0 / sampleRate;
        const double alpha = dt / (rc + dt);
        low += alpha * (dist(rng) - low);
        const double env = std::exp(-t * decay);
        // Envolvente de entrada/salida para el whoosh (sube y baja).
        const double swell = std::sin(M_PI * qBound(0.0, frac, 1.0));
        out[i] = static_cast<float>(low * env * (0.3 + 0.7 * swell));
    }
    return out;
}

QVector<float> SoundLibrary::mix(const QVector<float>& a,
                                 const QVector<float>& b) {
    const int n = qMax(a.size(), b.size());
    QVector<float> out(n, 0.0f);
    for (int i = 0; i < n; ++i) {
        const float va = i < a.size() ? a[i] : 0.0f;
        const float vb = i < b.size() ? b[i] : 0.0f;
        out[i] = qBound(-1.0f, va + vb, 1.0f);
    }
    return out;
}

}  // namespace keakon
