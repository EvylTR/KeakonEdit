// KeakonEdit — caché local de medios.
#include "Cache.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QStandardPaths>

#include "Catalog.h"
#include "MediaProbe.h"

namespace keakon {

namespace {
QString hashKey(const QString& s) {
    return QString::fromLatin1(
        QCryptographicHash::hash(s.toUtf8(), QCryptographicHash::Sha1).toHex().left(16));
}

bool runFfmpeg(const QStringList& args, int timeoutMs = 120000) {
    const QString ffmpeg = MediaProbe::ffmpegPath();
    if (ffmpeg.isEmpty()) return false;
    QProcess proc;
    proc.start(ffmpeg, args);
    if (!proc.waitForStarted(5000)) return false;
    if (!proc.waitForFinished(timeoutMs)) {
        proc.kill();
        return false;
    }
    return proc.exitCode() == 0;
}
}  // namespace

QString Cache::rootDir() {
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) +
                        QStringLiteral("/KeakonEdit");
    QDir().mkpath(dir);
    return dir;
}

QString Cache::thumbnailsDir() {
    const QString dir = rootDir() + QStringLiteral("/thumbnails");
    QDir().mkpath(dir);
    return dir;
}

QString Cache::waveformsDir() {
    const QString dir = rootDir() + QStringLiteral("/waveforms");
    QDir().mkpath(dir);
    return dir;
}

QString Cache::proxiesDir() {
    const QString dir = rootDir() + QStringLiteral("/proxies");
    QDir().mkpath(dir);
    return dir;
}

QImage Cache::thumbFor(const QString& path, qint64 timeUs, const QSize& size,
                       const QString& filterId, bool applyFilter) {
    if (path.isEmpty() || !QFile::exists(path) || size.isEmpty()) return QImage();
    const QString keySeed = path + QStringLiteral("|") + QString::number(timeUs) +
                            QStringLiteral("|") + QString::number(size.width()) +
                            QStringLiteral("x") + QString::number(size.height()) +
                            QStringLiteral("|") + filterId + QStringLiteral("|") +
                            (applyFilter ? QStringLiteral("f") : QStringLiteral("r"));
    const QString key = hashKey(keySeed);
    const QString outPng = thumbnailsDir() + QStringLiteral("/") + key +
                           QStringLiteral(".png");
    if (QFile::exists(outPng)) {
        QImage img(outPng);
        if (!img.isNull()) return img;
        QFile::remove(outPng);  // PNG corrupto: regenerar
    }

    // Filtro real del catálogo (eq de FFmpeg) + escalado al tamaño pedido.
    // Es el mismo ajuste que el shader color_grade aplica en la preview,
    // así que la miniatura muestra el fotograma tal como se ve.
    QString filterChain = QStringLiteral("scale=%1:%2").arg(size.width()).arg(size.height());
    if (applyFilter) {
        for (const Filter& f : filters()) {
            if (QString::fromStdString(f.id) == filterId && !f.ffmpeg.empty()) {
                filterChain = QString::fromStdString(f.ffmpeg) + QStringLiteral(",") +
                              filterChain;
                break;
            }
        }
    }
    const double seconds = timeUs / 1000000.0;
    const QStringList args = {
        QStringLiteral("-v"), QStringLiteral("error"),
        QStringLiteral("-ss"), QString::number(seconds, 'f', 6),
        QStringLiteral("-i"), path,
        QStringLiteral("-vf"), filterChain,
        QStringLiteral("-vframes"), QStringLiteral("1"),
        QStringLiteral("-y"), outPng,
    };
    if (!runFfmpeg(args, 30000)) return QImage();
    return QImage(outPng);
}

QImage Cache::waveformFor(const QString& path, const QSize& size) {
    if (path.isEmpty() || !QFile::exists(path) || size.isEmpty()) return QImage();
    const QString key = hashKey(path + QStringLiteral("|wave|") +
                                QString::number(size.width()) + "x" +
                                QString::number(size.height()));
    const QString outPng = waveformsDir() + QStringLiteral("/") + key +
                           QStringLiteral(".png");
    if (QFile::exists(outPng)) {
        QImage img(outPng);
        if (!img.isNull()) return img;
        QFile::remove(outPng);
    }
    if (MediaProbe::waveform(path, outPng, size)) return QImage(outPng);
    // Fallback: QAudioDecoder (sin showwavespic o sin audio decodificable
    // por ffmpeg). Si tampoco funciona, no hay waveform.
    if (MediaProbe::waveformFallback(path, outPng, size)) return QImage(outPng);
    return QImage();
}

bool Cache::needsProxy(const QString& path) {
    const MediaInfo info = MediaProbe::probe(path);
    if (!info.valid || !info.hasVideo) return false;
    return info.width >= 3840 || info.height >= 2160;
}

QString Cache::proxyFor(const QString& path) {
    if (path.isEmpty() || !QFile::exists(path)) return QString();
    if (!needsProxy(path)) return path;  // no es 4K: se usa el original
    const QString key = hashKey(path);
    const QString outMp4 = proxiesDir() + QStringLiteral("/") + key +
                           QStringLiteral("_720p.mp4");
    if (QFile::exists(outMp4)) return outMp4;
    // Proxy 720p: mismo vídeo reescalado, audio copiado, H.264 rápido.
    // La preview usa este proxy; la exportación usa siempre el original.
    const QStringList args = {
        QStringLiteral("-v"), QStringLiteral("error"),
        QStringLiteral("-i"), path,
        QStringLiteral("-vf"), QStringLiteral("scale=-2:720"),
        QStringLiteral("-c:v"), QStringLiteral("libx264"),
        QStringLiteral("-preset"), QStringLiteral("veryfast"),
        QStringLiteral("-crf"), QStringLiteral("23"),
        QStringLiteral("-c:a"), QStringLiteral("copy"),
        QStringLiteral("-y"), outMp4,
    };
    if (!runFfmpeg(args, 300000)) return QString();
    return outMp4;
}

void Cache::clear() {
    QDir root(rootDir());
    root.removeRecursively();
}

}  // namespace keakon
