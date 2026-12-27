// KeakonEdit — sonda de medios (ffprobe/ffmpeg por QProcess).
#include "MediaProbe.h"

#include <QAudioDecoder>
#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QProcess>
#include <QStandardPaths>
#include <QUrl>

namespace keakon {

namespace {
bool runProcess(const QString& program, const QStringList& args, QByteArray* out,
                QString* error, int timeoutMs = 30000) {
    QProcess proc;
    proc.start(program, args);
    if (!proc.waitForStarted(5000)) {
        if (error) *error = QStringLiteral("no se pudo iniciar %1").arg(program);
        return false;
    }
    if (!proc.waitForFinished(timeoutMs)) {
        proc.kill();
        if (error) *error = QStringLiteral("%1 tardó demasiado").arg(program);
        return false;
    }
    if (out) *out = proc.readAllStandardOutput();
    if (proc.exitCode() != 0) {
        if (error) {
            *error = QString::fromUtf8(proc.readAllStandardError()).trimmed();
            if (error->isEmpty()) *error = QStringLiteral("%1 salió con código %2")
                                               .arg(program).arg(proc.exitCode());
        }
        return false;
    }
    return true;
}

double parseFps(const QString& s) {
    // Formatos: "30/1", "30000/1001", "30".
    const QStringList parts = s.split('/');
    if (parts.size() == 2) {
        const double num = parts[0].toDouble();
        const double den = parts[1].toDouble();
        if (den != 0.0) return num / den;
        return 0.0;
    }
    return s.toDouble();
}
}  // namespace

QString MediaProbe::findExecutable(const QString& name) {
    // 1. Junto al ejecutable (build embarcado en Windows).
    const QString bundled = QCoreApplication::applicationDirPath() + QDir::separator() +
                            name + QStringLiteral(".exe");
    if (QFile::exists(bundled)) return bundled;
    const QString bundledNoExt =
        QCoreApplication::applicationDirPath() + QDir::separator() + name;
    if (QFile::exists(bundledNoExt)) return bundledNoExt;
    // 2. En el PATH del sistema.
    return QStandardPaths::findExecutable(name);
}

bool MediaProbe::ffmpegAvailable() { return !findExecutable("ffmpeg").isEmpty(); }
bool MediaProbe::ffprobeAvailable() { return !findExecutable("ffprobe").isEmpty(); }
QString MediaProbe::ffmpegPath() { return findExecutable("ffmpeg"); }

MediaInfo MediaProbe::probe(const QString& path) {
    MediaInfo info;
    info.path = path;
    const QString ffprobe = findExecutable("ffprobe");
    if (ffprobe.isEmpty()) {
        info.error = QStringLiteral("ffprobe no encontrado (ni embarcado ni en PATH)");
        return info;
    }
    QByteArray out;
    QString error;
    const QStringList args = {QStringLiteral("-v"), QStringLiteral("error"),
                              QStringLiteral("-show_format"),
                              QStringLiteral("-show_streams"),
                              QStringLiteral("-of"), QStringLiteral("json"),
                              path};
    if (!runProcess(ffprobe, args, &out, &error)) {
        info.error = error;
        return info;
    }
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(out, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        info.error = QStringLiteral("ffprobe devolvió JSON inválido");
        return info;
    }
    const QJsonObject root = doc.object();
    const QJsonObject format = root.value("format").toObject();
    info.durationUs = static_cast<qint64>(format.value("duration").toString("0").toDouble() *
                                           1000000.0);
    info.bitrate = format.value("bitrate").toString("0").toLongLong();

    const QJsonArray streams = root.value("streams").toArray();
    for (const QJsonValue& sv : streams) {
        const QJsonObject s = sv.toObject();
        const QString type = s.value("codec_type").toString();
        if (type == "video" && !info.hasVideo) {
            info.hasVideo = true;
            info.width = s.value("width").toInt();
            info.height = s.value("height").toInt();
            info.codec = s.value("codec_name").toString();
            info.fps = parseFps(s.value("avg_frame_rate").toString());
            if (info.fps <= 0.0) info.fps = parseFps(s.value("r_frame_rate").toString());
            if (info.durationUs <= 0) {
                info.durationUs = static_cast<qint64>(
                    s.value("duration").toString("0").toDouble() * 1000000.0);
            }
        } else if (type == "audio" && !info.hasAudio) {
            info.hasAudio = true;
            info.audioCodec = s.value("codec_name").toString();
        }
    }
    if (!info.hasVideo && !info.hasAudio) {
        info.error = QStringLiteral("el archivo no tiene streams de vídeo ni audio");
        return info;
    }
    info.valid = true;
    return info;
}

bool MediaProbe::thumbnail(const QString& path, qint64 timeUs, const QString& outPng) {
    const QString ffmpeg = findExecutable("ffmpeg");
    if (ffmpeg.isEmpty()) return false;
    const double seconds = timeUs / 1000000.0;
    const QStringList args = {
        QStringLiteral("-v"), QStringLiteral("error"),
        QStringLiteral("-ss"), QString::number(seconds, 'f', 6),
        QStringLiteral("-i"), path,
        QStringLiteral("-vframes"), QStringLiteral("1"),
        QStringLiteral("-y"), outPng,
    };
    QString error;
    if (!runProcess(ffmpeg, args, nullptr, &error)) return false;
    return QFile::exists(outPng);
}

bool MediaProbe::waveform(const QString& path, const QString& outPng, const QSize& size) {
    const QString ffmpeg = findExecutable("ffmpeg");
    if (ffmpeg.isEmpty()) return false;
    const QString filter = QStringLiteral(
        "[0:a]aformat=channel_layouts=mono,showwavespic=s=%1x%2:colors=#14e5c5")
        .arg(size.width()).arg(size.height());
    const QStringList args = {
        QStringLiteral("-v"), QStringLiteral("error"),
        QStringLiteral("-i"), path,
        QStringLiteral("-filter_complex"), filter,
        QStringLiteral("-frames:v"), QStringLiteral("1"),
        QStringLiteral("-y"), outPng,
    };
    QString error;
    if (!runProcess(ffmpeg, args, nullptr, &error)) return false;
    return QFile::exists(outPng);
}

// --- Fallback de waveform con QAudioDecoder (sin showwavespic) ---
// Decodifica el audio, calcula min/max por columna y dibuja la envolvente
// con QPainter. Lo usa Cache::waveformFor cuando ffmpeg falla.
// Documentado aquí porque MediaProbe es el dueño de "cómo se lee un medio".
bool MediaProbe::waveformFallback(const QString& path, const QString& outPng,
                                  const QSize& size) {
    QAudioDecoder decoder;
    decoder.setSource(QUrl::fromLocalFile(path));
    QAudioFormat fmt;
    fmt.setSampleRate(48000);
    fmt.setChannelCount(1);
    fmt.setSampleFormat(QAudioFormat::Float);
    decoder.setAudioFormat(fmt);

    QVector<float> peaks(size.width(), 0.0f);
    int consumed = 0;  // frames ya repartidos entre las columnas
    QEventLoop loop;
    QObject::connect(&decoder, &QAudioDecoder::bufferReady, [&]() {
        const QAudioBuffer buf = decoder.read();
        const float* data = buf.constData<float>();
        const int frames = buf.frameCount();
        if (frames <= 0) return;
        // Distribuye los frames entre las columnas (aproximación por
        // posición: cada buffer cubre una fracción del total).
        const int totalFrames = qMax(1, static_cast<int>(decoder.duration() * 48));
        for (int i = 0; i < frames; ++i) {
            const int col = qBound(0, consumed * size.width() / totalFrames, size.width() - 1);
            peaks[col] = qMax(peaks[col], qAbs(data[i]));
            ++consumed;
        }
    });
    QObject::connect(&decoder, &QAudioDecoder::finished, &loop, &QEventLoop::quit);
    QObject::connect(&decoder, QOverload<QAudioDecoder::Error>::of(&QAudioDecoder::error),
                     &loop, &QEventLoop::quit);
    decoder.start();
    loop.exec();
    if (decoder.error() != QAudioDecoder::NoError) return false;

    QImage img(size, QImage::Format_ARGB32);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setPen(QColor("#14e5c5"));
    const int mid = size.height() / 2;
    for (int x = 0; x < size.width(); ++x) {
        const int h = static_cast<int>(peaks[x] * mid);
        p.drawLine(x, mid - h, x, mid + h);
    }
    p.end();
    return img.save(outPng);
}

}  // namespace keakon
