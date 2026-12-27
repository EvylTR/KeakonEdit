// KeakonEdit — diálogo de exportación (cola en segundo plano).
#include "ExportDialog.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QVBoxLayout>

#include "Exporter.h"

ExportDialog::ExportDialog(ExportQueue* queue, const Project& project,
                           QWidget* parent)
    : QDialog(parent), m_queue(queue), m_project(project) {
    setWindowTitle("Exportar — KeakonEdit");
    setMinimumSize(620, 480);

    auto* layout = new QVBoxLayout(this);
    auto* form = new QFormLayout();

    m_resolutionBox = new QComboBox(this);
    m_resolutionBox->addItems({"720p", "1080p"});
    m_resolutionBox->setCurrentText("1080p");
    form->addRow("Resolución:", m_resolutionBox);

    m_formatBox = new QComboBox(this);
    m_formatBox->addItems({"9:16", "16:9", "1:1", "4:5"});
    m_formatBox->setCurrentText(m_project.format);
    form->addRow("Formato:", m_formatBox);

    m_bitrateBox = new QComboBox(this);
    m_bitrateBox->addItems({"5 Mbps", "10 Mbps", "16 Mbps", "24 Mbps"});
    m_bitrateBox->setCurrentIndex(1);
    form->addRow("Bitrate:", m_bitrateBox);

    m_encoderBox = new QComboBox(this);
    m_encoderBox->addItem("Automático (hardware si hay, si no libx264)", "");
    m_encoderBox->addItem("h264_nvenc (NVIDIA)", "h264_nvenc");
    m_encoderBox->addItem("h264_qsv (Intel Quick Sync)", "h264_qsv");
    m_encoderBox->addItem("h264_amf (AMD)", "h264_amf");
    m_encoderBox->addItem("libx264 (software)", "libx264");
    form->addRow("Codificador:", m_encoderBox);

    layout->addLayout(form);

    auto* enqueueBtn = new QPushButton("Añadir a la cola de exportación", this);
    connect(enqueueBtn, &QPushButton::clicked, this,
            &ExportDialog::enqueueCurrent);
    layout->addWidget(enqueueBtn);

    layout->addWidget(new QLabel("Cola de exportación:", this));
    m_queueList = new QListWidget(this);
    layout->addWidget(m_queueList);

    m_progressBar = new QProgressBar(this);
    m_progressBar->setRange(0, 100);
    m_progressBar->setValue(0);
    layout->addWidget(m_progressBar);

    m_statusLabel = new QLabel("Sin trabajos en curso.", this);
    layout->addWidget(m_statusLabel);
    m_remainingLabel = new QLabel("", this);
    layout->addWidget(m_remainingLabel);

    auto* buttons = new QDialogButtonBox(this);
    auto* cancelBtn = buttons->addButton("Cancelar trabajo en curso",
                                         QDialogButtonBox::ActionRole);
    connect(cancelBtn, &QPushButton::clicked, this,
            &ExportDialog::onCancelCurrent);
    buttons->addButton("Cerrar (la exportación sigue en segundo plano)",
                       QDialogButtonBox::RejectRole);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    if (m_queue) {
        connect(m_queue, &ExportQueue::jobStarted, this,
                &ExportDialog::onJobStarted);
        connect(m_queue, &ExportQueue::jobProgress, this,
                &ExportDialog::onJobProgress);
        connect(m_queue, &ExportQueue::jobFinished, this,
                &ExportDialog::onJobFinished);
        connect(m_queue, &ExportQueue::jobFailed, this,
                &ExportDialog::onJobFailed);
    }
}

void ExportDialog::setRange(double trimStartSec, double trimEndSec) {
    m_trimStart = trimStartSec;
    m_trimEnd = trimEndSec;
}

void ExportDialog::setClipEqOverrides(const QMap<QString, QString>& overrides) {
    m_clipEqOverrides = overrides;
}

void ExportDialog::setTrackVolumes(const QMap<int, double>& volumes) {
    m_trackVolumes = volumes;
}

void ExportDialog::enqueueCurrent() {
    if (!m_queue) return;
    const QString output = QFileDialog::getSaveFileName(
        this, "Guardar video", "keakonedit.mp4", "Video MP4 (*.mp4)");
    if (output.isEmpty()) return;

    ExportJob job;
    job.project = m_project;
    job.project.format = m_formatBox->currentText();
    job.outputPath = output;
    job.resolution = m_resolutionBox->currentText();
    job.bitrate = m_bitrateBox->currentText().split(' ').first() + "M";
    job.encoder = m_encoderBox->currentData().toString();
    job.trimStart = m_trimStart;
    job.trimEnd = m_trimEnd;
    job.clipEqOverrides = m_clipEqOverrides;
    job.trackVolumes = m_trackVolumes;

    const int id = m_queue->enqueue(job);
    if (id < 0) {
        QMessageBox::warning(this, "KeakonEdit",
                             "No se pudo encolar: el proyecto no tiene "
                             "video que exportar.");
        return;
    }
    m_currentJobId = id;
    m_queueList->addItem(QString("Trabajo %1: %2 (%3, %4)")
                             .arg(id)
                             .arg(output, job.resolution, job.bitrate));
    m_statusLabel->setText(QString("Trabajo %1 en cola…").arg(id));
}

void ExportDialog::onJobStarted(int jobId) {
    if (jobId != m_currentJobId) return;
    m_progressBar->setValue(0);
    m_statusLabel->setText(QString("Exportando trabajo %1…").arg(jobId));
}

void ExportDialog::onJobProgress(int jobId, int percent, int remainingSeconds,
                                 double fps) {
    if (jobId != m_currentJobId) return;
    m_progressBar->setValue(percent);
    m_statusLabel->setText(
        QString("Exportando… %1% (%2 fps)").arg(percent).arg(fps, 0, 'f', 1));
    if (remainingSeconds > 0) {
        const int minutes = remainingSeconds / 60;
        const int seconds = remainingSeconds % 60;
        m_remainingLabel->setText(
            QString("Tiempo restante estimado: %1:%2")
                .arg(minutes, 2, 10, QLatin1Char('0'))
                .arg(seconds, 2, 10, QLatin1Char('0')));
    } else {
        m_remainingLabel->setText("");
    }
}

void ExportDialog::onJobFinished(int jobId, const QString& outputPath) {
    if (jobId != m_currentJobId) return;
    m_progressBar->setValue(100);
    m_statusLabel->setText(QString("Terminado: %1").arg(outputPath));
    m_remainingLabel->setText("");
    refreshQueueList();
}

void ExportDialog::onJobFailed(int jobId, const QString& error) {
    if (jobId != m_currentJobId) return;
    m_statusLabel->setText(QString("Falló: %1").arg(error));
    m_remainingLabel->setText("");
    QMessageBox::warning(this, "KeakonEdit",
                         QString("La exportación falló:\n%1").arg(error));
    refreshQueueList();
}

void ExportDialog::onCancelCurrent() {
    if (m_queue && m_currentJobId >= 0) {
        m_queue->cancel(m_currentJobId);
        m_statusLabel->setText("Cancelando…");
    }
}

void ExportDialog::refreshQueueList() {
    // La lista muestra el historial de esta sesión del diálogo; la cola
    // real vive en MainWindow y sigue aunque se cierre el diálogo.
    if (m_queue && m_queue->queueSize() == 0 && !m_queue->isBusy())
        m_statusLabel->setText(m_statusLabel->text() + " (cola vacía)");
}
