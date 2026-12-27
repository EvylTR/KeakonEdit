// KeakonEdit — sonda de medios con ffprobe/ffmpeg por QProcess.
// Autor: Deybi Diaz.
//
// Sin libav directo: se invocan los ejecutables `ffprobe` y `ffmpeg`
// (build LGPL embarcado junto al .exe en Windows, o del sistema en
// desarrollo). Así el motor no enlaza libavcodec y la licencia LGPL se
// cumple distribuyendo los ejecutables sin modificar.
#pragma once

#include <QSize>
#include <QString>

namespace keakon {

struct MediaInfo {
    bool valid = false;
    QString path;
    qint64 durationUs = 0;  // microsegundos
    int width = 0;
    int height = 0;
    double fps = 0.0;
    bool hasAudio = false;
    bool hasVideo = false;
    QString codec;      // códec de vídeo (p. ej. "h264")
    QString audioCodec; // códec de audio (p. ej. "aac")
    qint64 bitrate = 0; // bits por segundo
    QString error;      // mensaje si valid == false
};

class MediaProbe {
public:
    // Sonda un archivo con:
    //   ffprobe -v error -show_format -show_streams -of json <path>
    // Devuelve MediaInfo con valid == false y error si ffprobe falla
    // o el archivo no tiene streams.
    static MediaInfo probe(const QString& path);

    // Extrae un fotograma en timeUs como PNG:
    //   ffmpeg -v error -ss <t> -i <path> -vframes 1 -f image2 <outPng>
    // El -ss antes del -i busca rápido por keyframe. Devuelve true si el
    // PNG se creó. Si el medio es una imagen, se copia/escala con ffmpeg
    // igualmente (un solo fotograma).
    static bool thumbnail(const QString& path, qint64 timeUs, const QString& outPng);

    // Genera la forma de onda de audio como PNG con ffmpeg:
    //   ffmpeg -v error -i <path> -filter_complex
    //     "[0:a]aformat=channel_layouts=mono,showwavespic=s=<W>x<H>" ...
    // Genera la forma de onda de audio como PNG con ffmpeg:
    //   ffmpeg -v error -i <path> -filter_complex
    //     "[0:a]aformat=channel_layouts=mono,showwavespic=s=<W>x<H>" ...
    // Fallback documentado: si ffmpeg no puede (p. ej. clip sin audio o
    // build sin el filtro showwavespic), QAudioDecoder decodifica el
    // audio y se dibuja la envolvente min/max por columna con QPainter
    // (ver waveformFallback, que usa Cache::waveformFor).
    // Devuelve true si el PNG se creó.
    static bool waveform(const QString& path, const QString& outPng, const QSize& size);

    // Fallback de waveform con QAudioDecoder (sin showwavespic): decodifica
    // el audio y dibuja la envolvente min/max por columna con QPainter.
    // Lo usa Cache::waveformFor cuando ffmpeg falla.
    static bool waveformFallback(const QString& path, const QString& outPng,
                                 const QSize& size);

    // ¿Están ffprobe/ffmpeg disponibles? (para avisar al usuario en vez
    // de fallar en silencio).
    static bool ffmpegAvailable();
    static bool ffprobeAvailable();
    // Ruta resuelta del ejecutable ffmpeg (embarcado o en PATH), o vacía.
    static QString ffmpegPath();

private:
    static QString findExecutable(const QString& name);
};

}  // namespace keakon
