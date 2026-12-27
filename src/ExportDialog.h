// KeakonEdit — diálogo de exportación (cola en segundo plano).
//
// Usa ExportQueue (patrón Media Encoder): los trabajos se encolan y
// FFmpeg corre en segundo plano sin bloquear el editor. El diálogo muestra
// la cola de trabajos con su progreso y su tiempo restante; cerrarlo NO
// cancela la exportación: la cola vive en MainWindow y sigue en segundo
// plano. Cada trabajo se puede cancelar con su botón.
//
// Licencia de FFmpeg: build LGPL del sistema (ver Exporter.h).
#pragma once

#include <QDialog>
#include <QMap>
#include <QPair>

#include "Project.h"

class QComboBox;
class QListWidget;
class QProgressBar;
class QLabel;
class ExportQueue;

class ExportDialog : public QDialog {
    Q_OBJECT

public:
    // `queue` es la cola de MainWindow (sigue viva al cerrar el diálogo).
    // `project` es el proyecto a exportar (se copia al encolar).
    explicit ExportDialog(ExportQueue* queue, const Project& project,
                          QWidget* parent = nullptr);

    void setRange(double trimStartSec, double trimEndSec);
    void setClipEqOverrides(const QMap<QString, QString>& overrides);
    void setTrackVolumes(const QMap<int, double>& volumes);

private slots:
    void enqueueCurrent();
    void onJobStarted(int jobId);
    void onJobProgress(int jobId, int percent, int remainingSeconds, double fps);
    void onJobFinished(int jobId, const QString& outputPath);
    void onJobFailed(int jobId, const QString& error);
    void onCancelCurrent();

private:
    void refreshQueueList();

    ExportQueue* m_queue = nullptr;
    Project m_project;
    double m_trimStart = -1.0;
    double m_trimEnd = -1.0;
    QMap<QString, QString> m_clipEqOverrides;
    QMap<int, double> m_trackVolumes;

    QComboBox* m_resolutionBox = nullptr;
    QComboBox* m_formatBox = nullptr;
    QComboBox* m_bitrateBox = nullptr;
    QComboBox* m_encoderBox = nullptr;
    QListWidget* m_queueList = nullptr;
    QProgressBar* m_progressBar = nullptr;
    QLabel* m_statusLabel = nullptr;
    QLabel* m_remainingLabel = nullptr;
    int m_currentJobId = -1;
};
