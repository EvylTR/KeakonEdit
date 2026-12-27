// KeakonEdit — subtítulos SRT y edición basada en texto.
#include "Captions.h"

#include <QFile>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTextStream>

namespace {

double parseSrtTime(const QString& text) {
    // Formato SRT: 00:01:23,456 (horas:minutos:segundos,milisegundos).
    static const QRegularExpression kTime(
        QStringLiteral(R"(^(\d+):(\d+):(\d+)[,.](\d+)$)"));
    const QRegularExpressionMatch m = kTime.match(text.trimmed());
    if (!m.hasMatch()) return -1.0;
    return m.captured(1).toDouble() * 3600.0 + m.captured(2).toDouble() * 60.0 +
           m.captured(3).toDouble() + m.captured(4).toDouble() / 1000.0;
}

QString formatSrtTime(double seconds) {
    if (seconds < 0.0) seconds = 0.0;
    const int totalMs = static_cast<int>(seconds * 1000.0 + 0.5);
    const int ms = totalMs % 1000;
    const int s = (totalMs / 1000) % 60;
    const int m = (totalMs / 60000) % 60;
    const int h = totalMs / 3600000;
    return QStringLiteral("%1:%2:%3,%4")
        .arg(h, 2, 10, QLatin1Char('0'))
        .arg(m, 2, 10, QLatin1Char('0'))
        .arg(s, 2, 10, QLatin1Char('0'))
        .arg(ms, 3, 10, QLatin1Char('0'));
}

}  // namespace

QVector<Caption> Captions::parseSrt(const QString& srtText) {
    QVector<Caption> captions;
    // Bloques separados por línea en blanco: índice, tiempo, texto.
    const QStringList blocks = srtText.split(
        QRegularExpression(QStringLiteral("\r?\n\r?\n")), Qt::SkipEmptyParts);
    for (const QString& block : blocks) {
        const QStringList lines = block.split(
            QRegularExpression(QStringLiteral("\r?\n")), Qt::SkipEmptyParts);
        if (lines.size() < 2) continue;
        int lineIndex = 0;
        Caption caption;
        bool ok = false;
        const int maybeIndex = lines[0].trimmed().toInt(&ok);
        if (ok) {
            caption.index = maybeIndex;
            lineIndex = 1;
        } else {
            caption.index = captions.size() + 1;
        }
        if (lineIndex >= lines.size()) continue;
        const QStringList times = lines[lineIndex].split(
            QStringLiteral(" --> "), Qt::SkipEmptyParts);
        if (times.size() != 2) continue;
        caption.startSec = parseSrtTime(times[0]);
        caption.endSec = parseSrtTime(times[1]);
        if (caption.startSec < 0.0 || caption.endSec <= caption.startSec) continue;
        QStringList textLines;
        for (int i = lineIndex + 1; i < lines.size(); ++i)
            textLines << lines[i];
        caption.text = textLines.join('\n');
        captions.append(caption);
    }
    return captions;
}

QString Captions::toSrt(const QVector<Caption>& captions) {
    QString out;
    int index = 1;
    for (const Caption& c : captions) {
        out += QString::number(index++) + "\n";
        out += formatSrtTime(c.startSec) + " --> " + formatSrtTime(c.endSec) + "\n";
        out += c.text + "\n\n";
    }
    return out;
}

QVector<Caption> Captions::loadSrt(const QString& path, bool* ok) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        if (ok) *ok = false;
        return {};
    }
    if (ok) *ok = true;
    return parseSrt(QString::fromUtf8(file.readAll()));
}

bool Captions::saveSrt(const QString& path, const QVector<Caption>& captions) {
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate))
        return false;
    QTextStream stream(&file);
    stream << toSrt(captions);
    return true;
}

void Captions::addToProject(Project& project, const QVector<Caption>& captions) {
    if (project.tracks.isEmpty()) return;
    // La pista Texto es la primera (índice 0) en Project::empty().
    // Project.h v2: el texto va en textContent y el estilo en
    // textStyleId; los tiempos son microsegundos.
    Track& textTrack = project.tracks[0];
    for (const Caption& c : captions) {
        Clip clip;
        clip.id = QStringLiteral("cap-%1").arg(c.index);
        clip.name = c.text.left(30);
        clip.type = "text";
        clip.textContent = c.text;
        clip.textStyleId = "subtitle";  // estilo de subtítulo del catálogo
        clip.startUs = static_cast<qint64>(c.startSec * 1'000'000.0 + 0.5);
        clip.durationUs =
            static_cast<qint64>((c.endSec - c.startSec) * 1'000'000.0 + 0.5);
        clip.filterId = "original";
        clip.effectId = "none";
        clip.transitionId = "none";
        textTrack.clips.append(clip);
    }
}

bool Captions::whisperAvailable() {
    return !whisperExecutable().isEmpty();
}

QString Captions::whisperExecutable() {
    // Nombres del ejecutable según la distribución de whisper.cpp.
    for (const QString& name :
         {QStringLiteral("whisper-cli"), QStringLiteral("whisper"),
          QStringLiteral("whisper-cpp"), QStringLiteral("main")}) {
        const QString found = QStandardPaths::findExecutable(name);
        if (!found.isEmpty()) return found;
    }
    return QString();
}

QString Captions::whisperMissingMessage() {
    return QStringLiteral(
        "Whisper.cpp no está instalado. Es OPCIONAL: KeakonEdit sigue "
        "funcionando sin él.\n\n"
        "Sin Whisper puedes escribir los subtítulos a mano o importar un "
        "archivo .srt (Archivo → Importar subtítulos).\n\n"
        "Para activar la transcripción automática, instala whisper.cpp "
        "desde https://github.com/ggerganov/whisper.cpp y descarga un "
        "modelo (p. ej. ggml-base.bin). Después, el botón «Transcribir "
        "audio» aparecerá disponible.");
}

QStringList Captions::whisperCommand(const QString& audioPath,
                                     const QString& modelPath,
                                     const QString& language) {
    return {whisperExecutable(), "-m", modelPath, "-l", language,
            "--output-srt", "-f", audioPath};
}

QString TextEdit::fullText() const {
    QStringList parts;
    for (const TranscriptWord& w : m_words) parts << w.word;
    return parts.join(' ');
}

QPair<double, double> TextEdit::cutByTranscript(int firstWord,
                                                int lastWord) const {
    if (firstWord < 0 || lastWord < firstWord || lastWord >= m_words.size())
        return {-1.0, -1.0};
    return {m_words[firstWord].startSec, m_words[lastWord].endSec};
}

QVector<int> TextEdit::findWords(const QString& needle) const {
    QVector<int> hits;
    for (int i = 0; i < m_words.size(); ++i) {
        if (m_words[i].word.contains(needle, Qt::CaseInsensitive))
            hits.append(i);
    }
    return hits;
}
