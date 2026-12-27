// KeakonEdit — caché local de medios (miniaturas, waveforms, proxies).
// Autor: Deybi Diaz.
//
// Ubicación: QStandardPaths::CacheLocation/KeakonEdit/ con subcarpetas:
//   thumbnails/  miniaturas por clip+tiempo (+ filtro real aplicado)
//   waveforms/   formas de onda de audio
//   proxies/     proxies 720p generados automáticamente para clips 4K
//
// Las miniaturas se generan con el FILTRO REAL del clip (el `eq` de FFmpeg
// del catálogo, mismo ajuste que el shader color_grade de la preview), NO
// con un degradado genérico: la miniatura es el fotograma tal como se ve.
//
// Los proxies se generan automáticamente para clips 4K (ancho o alto
// >= 2160) con ffmpeg scale a 720p; la preview usa el proxy y la
// exportación usa siempre el original.
#pragma once

#include <QImage>
#include <QSize>
#include <QString>

namespace keakon {

class Cache {
public:
    // Raíz de la caché (se crea bajo demanda).
    static QString rootDir();
    static QString thumbnailsDir();
    static QString waveformsDir();
    static QString proxiesDir();

    // Miniatura del clip en timeUs (microsegundos), escalada a `size`.
    // Si applyFilter es true, aplica el filtro del catálogo (filterId) con
    // el `eq` de FFmpeg; si es false, devuelve el fotograma en bruto.
    // RenderGraph llama con applyFilter=false porque el filtro lo aplica
    // el shader; la UI (panel de medios) llama con true.
    // Devuelve una imagen nula si el medio no se puede leer.
    static QImage thumbFor(const QString& path, qint64 timeUs, const QSize& size,
                           const QString& filterId = QStringLiteral("original"),
                           bool applyFilter = true);

    // Forma de onda del audio del clip, de tamaño `size`.
    // Primero ffmpeg showwavespic; si falla, fallback QAudioDecoder
    // (MediaProbe::waveformFallback). Imagen nula si no hay audio.
    static QImage waveformFor(const QString& path, const QSize& size);

    // Proxy 720p del clip. Si el clip no es 4K, devuelve la ruta original
    // (sin proxy). Si es 4K, genera el proxy con ffmpeg scale (si no
    // existe ya) y devuelve su ruta. Cadena vacía si no se pudo generar.
    static QString proxyFor(const QString& path);

    // ¿El clip necesita proxy? 4K = ancho >= 3840 o alto >= 2160.
    static bool needsProxy(const QString& path);

    // Borra toda la caché de KeakonEdit.
    static void clear();
};

}  // namespace keakon
