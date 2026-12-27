// KeakonEdit — subtítulos SRT y edición basada en texto.
//
// - Subtítulos SRT: parseo y generación, pista de texto en el proyecto.
// - Whisper.cpp (opcional): si está instalado, se puede usar para
//   transcribir audio a SRT automáticamente. Si NO está, el programa
//   explica que es opcional y no bloquea nada: los subtítulos se pueden
//   escribir a mano o importar desde un .srt.
// - Edición basada en texto (TextEdit): con una transcripción con
//   palabras y tiempos, seleccionar palabras recorta el clip a ese tramo
//   (cutByTranscript). Funciona sobre cualquier SRT/transcripción dada,
//   sin depender de Whisper.
#pragma once

#include <QPair>
#include <QString>
#include <QVector>

#include "Project.h"

// Una entrada de subtítulo.
struct Caption {
    int index = 0;
    double startSec = 0.0;  // segundos
    double endSec = 0.0;    // segundos
    QString text;
};

// Una palabra de la transcripción, con su tiempo.
struct TranscriptWord {
    QString word;
    double startSec = 0.0;
    double endSec = 0.0;
};

class Captions {
public:
    // Parsea un archivo .srt (texto). Devuelve las entradas; vacío si el
    // formato no es válido.
    static QVector<Caption> parseSrt(const QString& srtText);
    // Genera texto .srt a partir de las entradas.
    static QString toSrt(const QVector<Caption>& captions);
    // Lee un .srt de disco.
    static QVector<Caption> loadSrt(const QString& path, bool* ok = nullptr);
    static bool saveSrt(const QString& path, const QVector<Caption>& captions);

    // Añade las entradas como clips de texto a la pista Texto del proyecto.
    static void addToProject(Project& project, const QVector<Caption>& captions);

    // --- Whisper.cpp (opcional, no bloquea v1) ---
    // ¿Hay un whisper.cpp usable? Busca `whisper` / `whisper-cli` /
    // `main` de whisper.cpp en el PATH y en las rutas habituales.
    static bool whisperAvailable();
    // Ruta del ejecutable encontrado (vacía si no hay).
    static QString whisperExecutable();
    // Texto que se muestra al usuario cuando no está instalado: explica
    // que es opcional y cómo instalarlo, sin bloquear el programa.
    static QString whisperMissingMessage();
    // Comando para transcribir un audio a .srt (solo se ejecuta si
    // whisperAvailable(); el llamador decide si lo lanza).
    static QStringList whisperCommand(const QString& audioPath,
                                      const QString& modelPath,
                                      const QString& language = "es");
};

// Edición basada en texto: una transcripción con palabras y tiempos.
class TextEdit {
public:
    TextEdit() = default;
    explicit TextEdit(QVector<TranscriptWord> words) : m_words(words) {}

    void setWords(const QVector<TranscriptWord>& words) { m_words = words; }
    const QVector<TranscriptWord>& words() const { return m_words; }
    bool isEmpty() const { return m_words.isEmpty(); }

    // Texto completo de la transcripción (palabras unidas por espacios).
    QString fullText() const;

    // Recorta el clip al tramo de las palabras [firstWord, lastWord]
    // (índices incluidos). Devuelve {inicioSeg, finSeg} del recorte, o
    // {-1, -1} si los índices no son válidos. No toca el proyecto: el
    // llamador aplica el recorte al clip (trim_clip).
    QPair<double, double> cutByTranscript(int firstWord, int lastWord) const;

    // Busca palabras (sin distinguir mayúsculas) y devuelve sus índices.
    QVector<int> findWords(const QString& needle) const;

private:
    QVector<TranscriptWord> m_words;
};
