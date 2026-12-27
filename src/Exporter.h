// KeakonEdit — exportación en segundo plano (patrón Media Encoder).
//
// ExportQueue ejecuta FFmpeg con QProcess sin bloquear la interfaz: el
// usuario sigue editando mientras el video se exporta. Cada trabajo lleva
// su proyecto, su salida y sus ajustes; la cola los procesa uno a uno.
//
// Licencia de FFmpeg: se usa un build LGPL de FFmpeg (el del sistema o el
// instalado con `choco install ffmpeg` en Windows). KeakonEdit no enlaza
// código de FFmpeg: lo invoca como proceso externo, así que el programa
// sigue siendo código propio. Para distribuir FFmpeg junto al .exe hay que
// incluir su aviso LGPL y ofrecer el código fuente del build usado; con
// libx264 (GPL) NO se puede distribuir el binario: por eso el codificador
// por defecto intenta primero hardware (nvenc/qsv/amf, sin GPL) y solo cae
// a libx264 si el usuario ya lo tiene instalado en su sistema.
//
// NOTA (formato de proyecto v2): Project.h v2 guarda los tiempos en
// microsegundos (Clip::startUs / durationUs) y los medios en un pool de
// materiales (Clip::materialId). Este exportador usa esas interfaces a
// través de ClipUtils.h; el color sale del Lumetri del clip
// (Clip::lumetri.toFfmpegFilters()), el chroma de Clip::chromaKey y los
// fundidos de Clip::fadeInUs/fadeOutUs.
#pragma once

#include <QElapsedTimer>
#include <QList>
#include <QMap>
#include <QObject>
#include <QProcess>
#include <QSize>
#include <QString>
#include <QStringList>

#include "Project.h"

// Un trabajo de exportación en la cola.
struct ExportJob {
    Project project;                 // copia del proyecto a exportar
    QString outputPath;              // p. ej. "C:/Videos/mi-video.mp4"
    QString resolution = "1080p";    // "720p" | "1080p"
    QString bitrate = "10M";         // bitrate de video, p. ej. "10M"
    QString encoder;                 // "" = autodetectar (nvenc/qsv/amf/libx264)
    double trimStart = -1.0;         // segundos, -1 = desde el inicio (marca I)
    double trimEnd = -1.0;           // segundos, -1 = hasta el final (marca O)
    bool normalizeAudio = true;      // loudnorm en la mezcla final
    bool ducking = true;             // bajar la música cuando hay voz
    // Volumen por pista (índice de pista -> volumen 0..2). Vacío = 1.0.
    QMap<int, double> trackVolumes;
    // Ajustes del inspector por clip (id -> cadena eq de FFmpeg), para no
    // esperar a que Project.h v2 traiga Lumetri. Clave: Clip::id.
    QMap<QString, QString> clipEqOverrides;
};

class ExportQueue : public QObject {
    Q_OBJECT

public:
    explicit ExportQueue(QObject* parent = nullptr);
    ~ExportQueue() override;

    // Encola un trabajo. Devuelve su id (>= 1) o -1 si el proyecto no
    // tiene video que exportar. La cola arranca sola si estaba parada.
    int enqueue(const ExportJob& job);
    void cancel(int jobId);   // cancela el trabajo en curso (mata FFmpeg)
    void cancelAll();         // vacía la cola y cancela el trabajo en curso
    bool isBusy() const { return m_process != nullptr; }
    int queueSize() const { return m_jobs.size(); }

    // --- Funciones puras (probadas en tests/export_test.cpp) ---
    // Construye el filter_complex completo para el proyecto del trabajo.
    static QString buildFilterGraph(const ExportJob& job);
    // Tamaño de salida según formato del proyecto y resolución elegida.
    static QSize resolutionFor(const QString& format, const QString& resolution);
    // Argumentos de la línea de comandos de FFmpeg para el trabajo.
    static QStringList buildArguments(const ExportJob& job, const QString& encoder);
    // Ejecutable de FFmpeg (PATH del sistema).
    static QString ffmpegExecutable() { return QStringLiteral("ffmpeg"); }
    // Prueba nvenc -> qsv -> amf y cae a libx264. Devuelve el nombre del
    // codificador que FFmpeg tiene disponible ("" si ni ffmpeg existe).
    static QString tryHardwareEncoder();

signals:
    void jobStarted(int jobId);
    // porcentaje 0..100, segundos restantes estimados, fps de FFmpeg.
    void jobProgress(int jobId, int percent, int remainingSeconds, double fps);
    void jobFinished(int jobId, const QString& outputPath);
    void jobFailed(int jobId, const QString& error);
    void queueEmpty();

private slots:
    void onReadyReadStdout();
    void onReadyReadStderr();
    void onProcessFinished(int exitCode, QProcess::ExitStatus status);

private:
    void startNext();
    void parseProgressLine(const QString& line);

    struct QueuedJob {
        int id;
        ExportJob job;
        QString encoder;  // codificador resuelto al arrancar
    };
    QList<QueuedJob> m_jobs;
    QProcess* m_process = nullptr;
    int m_currentId = -1;
    double m_totalSeconds = 0.0;
    QElapsedTimer m_elapsed;
    QString m_progressBuffer;
    QString m_errorTail;      // últimos bytes de stderr, para el error
    QString m_currentOutput;  // salida del trabajo en curso
    double m_lastFps = 0.0;
    int m_nextId = 1;
};
