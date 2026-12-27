// KeakonEdit — exportación en segundo plano (patrón Media Encoder).
#include "Exporter.h"

#include <QRegularExpression>

#include "AudioMixer.h"
#include "Catalog.h"
#include "ClipUtils.h"

namespace {

// Una entrada de medio (-i) de FFmpeg, en el orden en que se recorren las
// pistas y los clips del proyecto. Los clips de texto y las capas de
// ajuste no tienen entrada. Project.h v2: tiempos en microsegundos y
// medios en el pool de materiales (Clip::materialId).
struct MediaInput {
    int index = 0;
    int trackIndex = 0;
    const Clip* clip = nullptr;
};

QVector<MediaInput> collectMediaInputs(const Project& project) {
    QVector<MediaInput> inputs;
    int index = 0;
    for (int ti = 0; ti < project.tracks.size(); ++ti) {
        for (const Clip& clip : project.tracks[ti].clips) {
            if (!keakon::clipHasMedia(clip)) continue;
            inputs.append({index++, ti, &clip});
        }
    }
    return inputs;
}

bool isVideoClip(const Clip& clip) {
    return clip.type == "video" || clip.type == "image";
}

QString escapeDrawText(const QString& text) {
    QString out = text;
    out.replace('\\', "\\\\");
    out.replace('\'', "\\'");
    out.replace(':', "\\:");
    out.replace('\n', " ");
    return out;
}

// Fuente para drawtext en Windows. Si no existe, FFmpeg falla al
// dibujar el texto; el resto del video se exporta igual si se quita el
// filtro (ver el aviso en el log de exportación).
QString drawTextFontFile() {
    return QStringLiteral("C:/Windows/Fonts/arial.ttf");
}

struct GraphResult {
    QString graph;
    QString videoOut;  // etiqueta final de video, "" si no hay video
    bool hasAudio = false;
};

GraphResult buildGraph(const ExportJob& job) {
    GraphResult result;
    const Project& project = job.project;
    const QSize size = ExportQueue::resolutionFor(project.format, job.resolution);
    const int outW = size.width();
    const int outH = size.height();

    const QVector<MediaInput> inputs = collectMediaInputs(project);
    QStringList chain;
    QStringList videoLabels;  // [v0], [v1]... en orden de línea de tiempo
    QVector<double> videoDurations;
    QVector<QString> videoTransitions;  // transitionId del clip entrante

    // --- Cadena de video por clip ---
    int v = 0;
    for (const MediaInput& in : inputs) {
        const Clip& clip = *in.clip;
        if (!isVideoClip(clip)) continue;
        const double durationSec = keakon::clipDurationSec(clip);
        QString filters;
        // Recorte al tramo del clip y velocidad (setpts divide por speed).
        filters += QStringLiteral("trim=0:%1,setpts=(PTS-STARTPTS)/%2")
                       .arg(durationSec, 0, 'f', 3)
                       .arg(clip.speed > 0.0 ? clip.speed : 1.0, 0, 'f', 3);
        // Escala al formato de salida con letterbox (pad).
        filters += QStringLiteral(
                       ",scale=%1:%2:force_original_aspect_ratio=decrease,"
                       "pad=%1:%2:(ow-iw)/2:(oh-ih)/2,setsar=1")
                       .arg(outW)
                       .arg(outH);
        // Color: ajuste explícito del trabajo, si no Lumetri del clip
        // (Project.h v2), si no el filtro del catálogo.
        QString eq = job.clipEqOverrides.value(clip.id);
        if (eq.isEmpty()) eq = keakon::clipLumetriFilters(clip);
        if (eq.isEmpty()) {
            if (const keakon::Filter* f = keakon::findFilter(clip.filterId.toStdString()))
                eq = QString::fromStdString(f->ffmpeg);
        }
        if (!eq.isEmpty()) filters += QLatin1Char(',') + eq;
        // Chroma key del clip (Project.h v2).
        if (clip.chromaKey.enabled) {
            const QString color = clip.chromaKey.color;
            const double similarity =
                qBound(0.0, clip.chromaKey.tolerance / 100.0, 1.0);
            filters += QStringLiteral(",chromakey=0x%1:%2:0.1")
                           .arg(color.mid(1).toUpper())
                           .arg(similarity, 0, 'f', 2);
        }
        // Efecto del catálogo (solo si tiene equivalente FFmpeg).
        if (const keakon::Effect* e = keakon::findEffect(clip.effectId.toStdString())) {
            if (!e->ffmpeg.empty())
                filters += QLatin1Char(',') + QString::fromStdString(e->ffmpeg);
        }
        filters += QStringLiteral(",fps=30,format=yuv420p");
        const QString label = QStringLiteral("[v%1]").arg(v);
        chain << QStringLiteral("[%1:v]%2%3").arg(in.index).arg(filters, label);
        videoLabels << label;
        videoDurations << durationSec / (clip.speed > 0.0 ? clip.speed : 1.0);
        videoTransitions << clip.transitionId;
        ++v;
    }

    if (videoLabels.isEmpty()) return result;  // sin video: no hay grafo

    // --- Unión de clips de video con xfade (0.5 s de transición) ---
    QString current = videoLabels.first();
    double currentDuration = videoDurations.first();
    for (int i = 1; i < videoLabels.size(); ++i) {
        const double offset = qMax(0.0, currentDuration - 0.5);
        QString xfadeName = "fade";  // corte casi directo si no hay transición
        double xfadeDuration = 0.01;
        if (const keakon::Transition* t =
                keakon::findTransition(videoTransitions[i].toStdString())) {
            if (!t->xfade.empty()) {
                xfadeName = QString::fromStdString(t->xfade);
                xfadeDuration = 0.5;
            }
        }
        const QString next = QStringLiteral("[x%1]").arg(i);
        chain << QStringLiteral("%1%2xfade=transition=%3:duration=%4:offset=%5%6")
                      .arg(current, videoLabels[i], xfadeName)
                      .arg(xfadeDuration, 0, 'f', 2)
                      .arg(offset, 0, 'f', 3)
                      .arg(next);
        current = next;
        currentDuration = currentDuration + videoDurations[i] - xfadeDuration;
    }

    // --- Capas de ajuste (Project.h v2): su Lumetri afecta a todo lo
    // que hay debajo en la línea de tiempo. Se aplican al final.
    for (int ti = 0; ti < project.tracks.size(); ++ti) {
        for (const Clip& clip : project.tracks[ti].clips) {
            if (!clip.isAdjustmentLayer()) continue;
            const QString lumetri = keakon::clipLumetriFilters(clip);
            if (lumetri.isEmpty()) continue;
            const QString next = QStringLiteral("[adj%1]").arg(ti);
            chain << QStringLiteral("%1%2%3").arg(current, lumetri, next);
            current = next;
        }
    }

    // --- Texto encima del video (drawtext) ---
    int textCount = 0;
    for (int ti = 0; ti < project.tracks.size(); ++ti) {
        for (const Clip& clip : project.tracks[ti].clips) {
            if (clip.type != "text" || clip.textContent.isEmpty()) continue;
            int fontSize = 48;
            QString fontColor = "white";
            if (const keakon::TextStyle* s =
                    keakon::findTextStyle(clip.textStyleId.toStdString())) {
                fontSize = s->fontSize;
                fontColor = QString::fromStdString(s->color);
            }
            const QString next = QStringLiteral("[t%1]").arg(textCount++);
            chain << QStringLiteral(
                         "%1drawtext=fontfile='%2':text='%3':fontsize=%4:"
                         "fontcolor=%5:borderw=2:bordercolor=black:"
                         "x=(w-text_w)/2:y=h-150:"
                         "enable='between(t,%6,%7)'%8")
                         .arg(current, drawTextFontFile(),
                              escapeDrawText(clip.textContent))
                         .arg(fontSize)
                         .arg(fontColor)
                         .arg(keakon::clipStartSec(clip), 0, 'f', 3)
                         .arg(keakon::clipEndSec(clip), 0, 'f', 3)
                         .arg(next);
            current = next;
        }
    }

    // --- Stickers encima del video ---
    int ovCount = 0;
    for (const MediaInput& in : inputs) {
        const Clip& clip = *in.clip;
        if (clip.type != "sticker") continue;
        const QString ovLabel = QStringLiteral("[ov%1]").arg(ovCount);
        chain << QStringLiteral("[%1:v]scale=320:-2%2").arg(in.index).arg(ovLabel);
        const QString next = QStringLiteral("[o%1]").arg(ovCount++);
        chain << QStringLiteral("%1%2overlay=(W-w)/2:(H-h)/2:"
                                "enable='between(t,%3,%4)'%5")
                      .arg(current, ovLabel)
                      .arg(keakon::clipStartSec(clip), 0, 'f', 3)
                      .arg(keakon::clipEndSec(clip), 0, 'f', 3)
                      .arg(next);
        current = next;
    }

    result.videoOut = QStringLiteral("[vout]");
    chain << QStringLiteral("%1null%2").arg(current, result.videoOut);

    // --- Audio (AudioMixer: volumen, ducking, loudnorm) ---
    AudioMixer mixer;
    for (auto it = job.trackVolumes.constBegin();
         it != job.trackVolumes.constEnd(); ++it)
        mixer.setTrackVolume(it.key(), it.value());
    const QString audioGraph =
        mixer.buildAudioFilter(project, job.normalizeAudio, job.ducking);
    if (!audioGraph.isEmpty()) {
        chain << audioGraph;
        result.hasAudio = true;
    }

    result.graph = chain.join(';');
    return result;
}

}  // namespace

ExportQueue::ExportQueue(QObject* parent) : QObject(parent) {}

ExportQueue::~ExportQueue() {
    if (m_process) {
        m_process->kill();
        m_process->waitForFinished(2000);
    }
}

QSize ExportQueue::resolutionFor(const QString& format, const QString& resolution) {
    const bool hd = (resolution == "1080p");
    if (format == "16:9") return hd ? QSize(1920, 1080) : QSize(1280, 720);
    if (format == "1:1") return hd ? QSize(1080, 1080) : QSize(720, 720);
    if (format == "4:5") return hd ? QSize(1080, 1350) : QSize(720, 900);
    return hd ? QSize(1080, 1920) : QSize(720, 1280);  // 9:16 por defecto
}

QString ExportQueue::buildFilterGraph(const ExportJob& job) {
    return buildGraph(job).graph;
}

QStringList ExportQueue::buildArguments(const ExportJob& job,
                                        const QString& encoder) {
    const GraphResult graph = buildGraph(job);
    QStringList args = {"-y", "-hide_banner", "-progress", "pipe:1", "-nostats"};

    // Entradas en el mismo orden que collectMediaInputs().
    for (const MediaInput& in : collectMediaInputs(job.project)) {
        const Clip& clip = *in.clip;
        const QString source = keakon::clipSource(job.project, clip);
        if (clip.type == "image" || clip.type == "sticker") {
            args << "-loop" << "1" << "-t"
                 << QString::number(keakon::clipDurationSec(clip), 'f', 3);
        }
        args << "-i" << source;
    }

    args << "-filter_complex" << graph.graph;
    args << "-map" << graph.videoOut;
    if (graph.hasAudio) args << "-map" << "[aout]";

    // Codificador: hardware sin GPL primero; libx264 solo como caída.
    args << "-c:v" << encoder;
    if (encoder == "libx264")
        args << "-preset" << "medium";
    else if (encoder == "h264_nvenc")
        args << "-preset" << "p4";
    args << "-b:v" << job.bitrate;
    if (graph.hasAudio) args << "-c:a" << "aac" << "-b:a" << "192k";
    args << "-movflags" << "+faststart";

    // Marcas I/O: recorte de salida (después del filtro, por tiempo).
    if (job.trimStart >= 0.0 && job.trimEnd > job.trimStart) {
        args << "-ss" << QString::number(job.trimStart, 'f', 3) << "-t"
             << QString::number(job.trimEnd - job.trimStart, 'f', 3);
    }
    args << job.outputPath;
    return args;
}

QString ExportQueue::tryHardwareEncoder() {
    QProcess proc;
    proc.start(ffmpegExecutable(), {"-hide_banner", "-encoders"});
    if (!proc.waitForFinished(10000)) {
        proc.kill();
        return QString();
    }
    const QString out = QString::fromUtf8(proc.readAllStandardOutput());
    if (out.contains("h264_nvenc")) return QStringLiteral("h264_nvenc");
    if (out.contains("h264_qsv")) return QStringLiteral("h264_qsv");
    if (out.contains("h264_amf")) return QStringLiteral("h264_amf");
    if (out.contains("libx264")) return QStringLiteral("libx264");
    return QString();  // FFmpeg no encontrado o sin codificador H.264
}

int ExportQueue::enqueue(const ExportJob& job) {
    // Sin clips de video no hay nada que exportar.
    bool hasVideo = false;
    for (const Track& track : job.project.tracks)
        for (const Clip& clip : track.clips)
            if (clip.type == "video" || clip.type == "image") hasVideo = true;
    if (!hasVideo || job.outputPath.isEmpty()) return -1;

    const int id = m_nextId++;
    m_jobs.append({id, job, QString()});
    if (!isBusy()) startNext();
    return id;
}

void ExportQueue::cancel(int jobId) {
    if (jobId == m_currentId && m_process) {
        m_process->kill();  // onProcessFinished informará del fallo
        return;
    }
    for (int i = 0; i < m_jobs.size(); ++i) {
        if (m_jobs[i].id == jobId) {
            m_jobs.removeAt(i);
            emit jobFailed(jobId, QStringLiteral("Cancelado por el usuario."));
            return;
        }
    }
}

void ExportQueue::cancelAll() {
    m_jobs.clear();
    if (m_process) m_process->kill();
}

void ExportQueue::startNext() {
    if (m_jobs.isEmpty() || isBusy()) return;
    QueuedJob queued = m_jobs.takeFirst();
    m_currentId = queued.id;

    QString encoder = queued.job.encoder;
    if (encoder.isEmpty()) encoder = tryHardwareEncoder();
    if (encoder.isEmpty()) {
        emit jobFailed(m_currentId,
                       QStringLiteral("No se encontró FFmpeg en el sistema. "
                                      "Instálalo con: choco install ffmpeg"));
        m_currentId = -1;
        startNext();
        return;
    }
    queued.encoder = encoder;

    m_totalSeconds = queued.job.project.duration();
    if (queued.job.trimStart >= 0.0 && queued.job.trimEnd > queued.job.trimStart)
        m_totalSeconds = queued.job.trimEnd - queued.job.trimStart;
    m_elapsed.start();
    m_progressBuffer.clear();
    m_errorTail.clear();
    m_lastFps = 0.0;
    m_currentOutput = queued.job.outputPath;

    m_process = new QProcess(this);
    connect(m_process, &QProcess::readyReadStandardOutput, this,
            &ExportQueue::onReadyReadStdout);
    connect(m_process, &QProcess::readyReadStandardError, this,
            &ExportQueue::onReadyReadStderr);
    connect(m_process, &QProcess::finished, this,
            &ExportQueue::onProcessFinished);

    const QStringList args = buildArguments(queued.job, encoder);
    emit jobStarted(m_currentId);
    m_process->start(ffmpegExecutable(), args);
    if (!m_process->waitForStarted(5000)) {
        m_process->deleteLater();
        m_process = nullptr;
        emit jobFailed(m_currentId,
                       QStringLiteral("No se pudo iniciar FFmpeg."));
        m_currentId = -1;
        startNext();
    }
}

void ExportQueue::onReadyReadStdout() {
    if (!m_process) return;
    m_progressBuffer += QString::fromUtf8(m_process->readAllStandardOutput());
    int newline = -1;
    while ((newline = m_progressBuffer.indexOf('\n')) >= 0) {
        const QString line = m_progressBuffer.left(newline).trimmed();
        m_progressBuffer = m_progressBuffer.mid(newline + 1);
        parseProgressLine(line);
    }
}

void ExportQueue::onReadyReadStderr() {
    if (!m_process) return;
    // El registro de FFmpeg va a stderr; se guarda solo la cola para el
    // mensaje de error (el diálogo muestra el progreso, no el log crudo).
    const QString err = QString::fromUtf8(m_process->readAllStandardError());
    m_errorTail += err;
    if (m_errorTail.size() > 4000)
        m_errorTail = m_errorTail.right(4000);
}

void ExportQueue::parseProgressLine(const QString& line) {
    // Formato de `-progress pipe:1`: líneas clave=valor.
    // out_time_us=1234567, fps=30, progress=continue|end
    if (line.startsWith("out_time_us=")) {
        const double outUs = line.mid(12).toDouble();
        const double totalUs = qMax(1.0, m_totalSeconds * 1e6);
        const int percent = qBound(0, static_cast<int>(outUs / totalUs * 100.0), 100);
        int remaining = 0;
        if (percent > 1) {
            const double elapsedSec = m_elapsed.elapsed() / 1000.0;
            remaining = static_cast<int>(elapsedSec * (100.0 - percent) / percent);
        }
        emit jobProgress(m_currentId, percent, remaining, m_lastFps);
    } else if (line.startsWith("fps=")) {
        m_lastFps = line.mid(4).toDouble();
    }
}

void ExportQueue::onProcessFinished(int exitCode, QProcess::ExitStatus status) {
    QProcess* proc = m_process;
    m_process = nullptr;
    const int finishedId = m_currentId;
    m_currentId = -1;
    const QString output = m_currentOutput;
    m_currentOutput.clear();
    m_errorTail.clear();

    if (proc) proc->deleteLater();
    if (status == QProcess::NormalExit && exitCode == 0) {
        emit jobProgress(finishedId, 100, 0, m_lastFps);
        emit jobFinished(finishedId, output);
    } else {
        emit jobFailed(finishedId,
                       QStringLiteral("FFmpeg terminó con código %1.")
                           .arg(exitCode));
    }
    if (m_jobs.isEmpty()) {
        emit queueEmpty();
    } else {
        startNext();
    }
}
