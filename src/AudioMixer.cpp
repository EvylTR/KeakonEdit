// KeakonEdit — mezclador de audio por pista.
#include "AudioMixer.h"

#include <QProcess>
#include <QRegularExpression>

#include "ClipUtils.h"

void AudioMixer::setTrackVolume(int trackIndex, double volume) {
    m_settings[trackIndex].volume = qBound(0.0, volume, 2.0);
}

void AudioMixer::setTrackDucking(int trackIndex, bool enabled, double amount) {
    m_settings[trackIndex].ducking = enabled;
    m_settings[trackIndex].duckAmount = qBound(0.0, amount, 1.0);
}

void AudioMixer::addVolumeKeyframe(int trackIndex, double timeSec, double volume) {
    TrackMixSettings& s = m_settings[trackIndex];
    VolumeKeyframe k{qMax(0.0, timeSec), qBound(0.0, volume, 2.0)};
    // Insertar ordenado por tiempo.
    int pos = 0;
    while (pos < s.keyframes.size() && s.keyframes[pos].timeSec < k.timeSec) ++pos;
    s.keyframes.insert(pos, k);
}

void AudioMixer::clearKeyframes(int trackIndex) {
    if (m_settings.contains(trackIndex)) m_settings[trackIndex].keyframes.clear();
}

double AudioMixer::trackVolume(int trackIndex) const {
    return m_settings.value(trackIndex).volume;
}

double AudioMixer::volumeAt(int trackIndex, double timeSec) const {
    const TrackMixSettings s = m_settings.value(trackIndex);
    if (s.keyframes.isEmpty()) return s.volume;
    if (timeSec <= s.keyframes.first().timeSec) return s.keyframes.first().volume;
    if (timeSec >= s.keyframes.last().timeSec) return s.keyframes.last().volume;
    for (int i = 1; i < s.keyframes.size(); ++i) {
        if (timeSec <= s.keyframes[i].timeSec) {
            const VolumeKeyframe& a = s.keyframes[i - 1];
            const VolumeKeyframe& b = s.keyframes[i];
            const double f = (timeSec - a.timeSec) / (b.timeSec - a.timeSec);
            return a.volume + f * (b.volume - a.volume);
        }
    }
    return s.volume;
}

QString AudioMixer::loudnormFilter() {
    // EBU R128, un solo paso: -16 LUFS integrado, pico real -1.5 dBTP.
    return QStringLiteral("loudnorm=I=-16:TP=-1.5:LRA=11");
}

QString AudioMixer::volumeExpression(const QVector<VolumeKeyframe>& keyframes,
                                     double baseVolume) {
    if (keyframes.isEmpty())
        return QStringLiteral("volume=%1").arg(baseVolume, 0, 'f', 3);
    // Interpolación lineal entre keyframes con `if` anidados de FFmpeg.
    // Se construye desde el último tramo hacia el primero:
    //   if(lt(t,t1), v0+(t-t0)*(v1-v0)/(t1-t0), if(lt(t,t2), ..., vn))
    // y se envuelve con if(lt(t,t0), v0, ...) para antes del primer punto.
    QString expr = QString::number(keyframes.last().volume, 'f', 3);
    for (int i = keyframes.size() - 2; i >= 0; --i) {
        const VolumeKeyframe& a = keyframes[i];
        const VolumeKeyframe& b = keyframes[i + 1];
        const double span = qMax(0.001, b.timeSec - a.timeSec);
        const QString seg = QStringLiteral("%1+(t-%2)*(%3-%4)/%5")
                                .arg(a.volume, 0, 'f', 3)
                                .arg(a.timeSec, 0, 'f', 3)
                                .arg(b.volume, 0, 'f', 3)
                                .arg(a.volume, 0, 'f', 3)
                                .arg(span, 0, 'f', 3);
        expr = QStringLiteral("if(lt(t,%1),%2,%3)")
                   .arg(b.timeSec, 0, 'f', 3)
                   .arg(seg, expr);
    }
    expr = QStringLiteral("if(lt(t,%1),%2,%3)")
               .arg(keyframes.first().timeSec, 0, 'f', 3)
               .arg(keyframes.first().volume, 0, 'f', 3)
               .arg(expr);
    return QStringLiteral("volume='%1':eval=frame").arg(expr);
}

QString AudioMixer::buildAudioFilter(const Project& project, bool normalize,
                                     bool ducking) const {
    // Recoge las entradas de audio: clips de video (su pista de audio),
    // clips de audio de Voz/Audio y clips de música.
    //
    // IMPORTANTE — orden de entradas: el Exporter añade una entrada (-i)
    // por cada clip con medio (video, audio, imagen, sticker) recorriendo
    // las pistas en orden y los clips en orden; los clips de texto y las
    // capas de ajuste no tienen entrada. Este método reproduce exactamente
    // ese recorrido para que los índices [N:a] coincidan con los del
    // Exporter. Project.h v2: tiempos en microsegundos.
    QVector<QString> voiceLabels;
    QVector<QString> musicLabels;
    QVector<QString> otherLabels;
    QStringList chain;
    int inputIndex = 0;  // índice global de entrada (-i) del Exporter

    for (int ti = 0; ti < project.tracks.size(); ++ti) {
        const Track& track = project.tracks[ti];
        const bool isVoice = track.kind.contains("Voz", Qt::CaseInsensitive);
        const bool isMusic = track.kind.contains("Música", Qt::CaseInsensitive) ||
                             track.kind.contains("Musica", Qt::CaseInsensitive);
        for (const Clip& clip : track.clips) {
            if (!keakon::clipHasMedia(clip)) continue;  // texto/ajuste: sin entrada
            const bool hasAudio =
                clip.type == "video" || clip.type == "audio";
            const int myInput = inputIndex;
            ++inputIndex;  // cada clip con medio consume una entrada
            if (!hasAudio) continue;  // imagen y sticker no suenan
            const double durationSec = keakon::clipDurationSec(clip);
            const double startSec = keakon::clipStartSec(clip);
            const TrackMixSettings s = m_settings.value(ti);
            QString label = QStringLiteral("[a%1]").arg(myInput);
            QString filters;
            // Recorte al tramo del clip en la línea de tiempo y velocidad.
            filters += QStringLiteral("atrim=0:%1,asetpts=PTS-STARTPTS")
                           .arg(durationSec, 0, 'f', 3);
            if (!qFuzzyCompare(clip.speed, 1.0) && clip.speed > 0.25 &&
                clip.speed < 4.0)
                filters += QStringLiteral(",atempo=%1").arg(clip.speed, 0, 'f', 3);
            // Volumen: volumen del clip (Project.h v2) por volumen de pista
            // (con keyframes de pista si los hay).
            filters += QLatin1Char(',') +
                       volumeExpression(s.keyframes,
                                        s.volume * clip.volume);
            // Fundidos del clip (Project.h v2); si no tiene, 0.3 s si cabe.
            const double fadeIn = clip.fadeInUs > 0
                                      ? keakon::usToSec(clip.fadeInUs)
                                      : qMin(0.3, durationSec / 4.0);
            const double fadeOut = clip.fadeOutUs > 0
                                       ? keakon::usToSec(clip.fadeOutUs)
                                       : qMin(0.3, durationSec / 4.0);
            if (fadeIn > 0.01)
                filters += QStringLiteral(",afade=t=in:st=0:d=%1")
                               .arg(fadeIn, 0, 'f', 3);
            if (fadeOut > 0.01)
                filters += QStringLiteral(",afade=t=out:st=%1:d=%2")
                               .arg(durationSec - fadeOut, 0, 'f', 3)
                               .arg(fadeOut, 0, 'f', 3);
            // Retraso hasta su posición en la línea de tiempo.
            if (startSec > 0.001)
                filters += QStringLiteral(",adelay=%1:all=1")
                               .arg(static_cast<int>(startSec * 1000));
            chain << QStringLiteral("[%1:a]%2%3")
                          .arg(myInput)
                          .arg(filters, label);
            if (isVoice)
                voiceLabels << label;
            else if (isMusic)
                musicLabels << label;
            else
                otherLabels << label;
        }
    }

    if (voiceLabels.isEmpty() && musicLabels.isEmpty() && otherLabels.isEmpty())
        return QString();  // proyecto sin audio

    // Mezcla por buses para poder aplicar ducking solo a la música.
    auto mixBus = [&](const QVector<QString>& labels, const QString& out) {
        if (labels.isEmpty()) return;
        if (labels.size() == 1) {
            chain << QStringLiteral("%1anull%2").arg(labels.first(), out);
            return;
        }
        QString mix;
        for (const QString& l : labels) mix += l;
        chain << QStringLiteral("%1amix=inputs=%2:normalize=0%3")
                      .arg(mix)
                      .arg(labels.size())
                      .arg(out);
    };
    mixBus(voiceLabels, "[voicebus]");
    mixBus(musicLabels, "[musicbus]");
    mixBus(otherLabels, "[otherbus]");

    QStringList buses;
    if (!voiceLabels.isEmpty()) buses << "[voicebus]";
    if (!musicLabels.isEmpty()) buses << "[musicbus]";
    if (!otherLabels.isEmpty()) buses << "[otherbus]";

    // Ducking: la música baja cuando suena la voz (sidechaincompress).
    // Se aplica solo si hay voz y música, y si algún ajuste lo pide.
    bool wantDuck = ducking;
    if (wantDuck) {
        for (int ti = 0; ti < project.tracks.size(); ++ti) {
            if (m_settings.value(ti).ducking) { wantDuck = true; break; }
        }
        // Por defecto el ducking está activado cuando hay voz y música.
        wantDuck = wantDuck && !voiceLabels.isEmpty() && !musicLabels.isEmpty();
    }
    if (wantDuck) {
        chain << QStringLiteral(
                     "[musicbus][voicebus]sidechaincompress=threshold=0.05:"
                     "ratio=8:attack=50:release=500[musicduck]");
        buses.removeAll("[musicbus]");
        buses << "[musicduck]";
    }

    // Mezcla final. La salida SIEMPRE es la etiqueta [aout].
    if (buses.size() == 1) {
        chain << QStringLiteral("%1anull[aout0]").arg(buses.first());
    } else {
        QString mix;
        for (const QString& b : buses) mix += b;
        chain << QStringLiteral("%1amix=inputs=%2:normalize=0[aout0]")
                      .arg(mix)
                      .arg(buses.size());
    }
    if (normalize)
        chain << QStringLiteral("[aout0]%1[aout]").arg(loudnormFilter());
    else
        chain << QStringLiteral("[aout0]anull[aout]");
    return chain.join(';');
}

QVector<QPair<double, double>> AudioMixer::silenceRanges(
    const QString& ffmpegExe, const QString& filePath, const QString& thresholdDb,
    double minDurationSec) {
    QVector<QPair<double, double>> ranges;
    QProcess proc;
    proc.start(ffmpegExe, {"-i", filePath, "-af",
                           QStringLiteral("silencedetect=noise=%1:d=%2")
                               .arg(thresholdDb)
                               .arg(minDurationSec, 0, 'f', 2),
                           "-f", "null", "-"});
    if (!proc.waitForFinished(60000)) {
        proc.kill();
        return ranges;  // FFmpeg no disponible o archivo inválido
    }
    const QString err = QString::fromUtf8(proc.readAllStandardError());
    // silence_start: 12.34 / silence_end: 15.67
    static const QRegularExpression kStart(
        QStringLiteral(R"(silence_start:\s*([0-9.]+))"));
    static const QRegularExpression kEnd(
        QStringLiteral(R"(silence_end:\s*([0-9.]+))"));
    double start = -1.0;
    for (const QString& line : err.split('\n')) {
        QRegularExpressionMatch m = kStart.match(line);
        if (m.hasMatch()) { start = m.captured(1).toDouble(); continue; }
        m = kEnd.match(line);
        if (m.hasMatch() && start >= 0.0) {
            ranges.append({start, m.captured(1).toDouble()});
            start = -1.0;
        }
    }
    return ranges;
}
