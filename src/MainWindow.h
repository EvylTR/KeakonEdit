// KeakonEdit — ventana principal.
// Diseño oscuro con acento turquesa, igual que el editor web: panel izquierdo
// de herramientas (Medios, Texto, Stickers, Filtros, Efectos, Transiciones,
// Audio, Proyecto), vista previa arriba, línea de tiempo de 5 pistas abajo
// e inspector a la derecha.
//
// Atajos (Premiere + CapCut): Espacio play/pausa, S dividir, Ctrl+Z/Y
// deshacer/rehacer, Ctrl+D duplicar, Ctrl+C/V copiar/pegar, flechas mover
// el cabezal, I/O marcar entrada/salida.
// Auto-guardado cada 60 s en `.autosave.keakon`.
//
// La API pública (sección "API para MCP y automatización") expone los
// controles del editor para el servidor MCP (src/McpServer.*) y para
// pruebas: importar medios, aplicar filtros/efectos, reproducir, exportar.
#pragma once

#include <QComboBox>
#include <QMainWindow>
#include <QMap>
#include <QPair>
#include <QVector>

#include "Project.h"

class QListWidget;
class QSlider;
class QLineEdit;
class QCheckBox;
class QTimer;
class TimelineWidget;
class PreviewWidget;
class ExportQueue;

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr);

    // --- API para MCP y automatización (ver MCP.md) ---
    const Project& project() const { return m_project; }
    void setProject(const Project& project);
    // Importa un archivo de medio (video/foto/audio) y devuelve el id del
    // clip creado (vacío si no se pudo). Hace probe con ffprobe.
    QString importMediaFile(const QString& filePath);
    QString addTextClip(const QString& text, const QString& styleId,
                        double startSec, double durationSec = 3.0);
    Clip* findClip(const QString& clipId, int* trackOut = nullptr,
                   int* indexOut = nullptr);
    // Selecciona un clip por id en la línea de tiempo (para MCP).
    bool selectClip(const QString& clipId);
    bool applyFilterToClip(const QString& clipId, const QString& filterId);
    bool applyEffectToClip(const QString& clipId, const QString& effectId);
    bool applyTransitionToClip(const QString& clipId,
                               const QString& transitionId);
    bool setClipSpeed(const QString& clipId, double speed);
    bool setClipDuration(const QString& clipId, double durationSec);
    bool moveClip(const QString& clipId, double newStartSec);
    bool trimClip(const QString& clipId, double newStartSec,
                  double newDurationSec);
    // Lumetri: brillo -1..1, contraste 0..2, saturación 0..2, temperatura
    // -1..1. Se guarda como ajuste del inspector y se aplica al exportar.
    bool setClipLumetri(const QString& clipId, double brightness,
                        double contrast, double saturation, double temperature);
    bool setClipChromaKey(const QString& clipId, const QString& colorHex,
                          double tolerance);
    bool setClipMask(const QString& clipId, const QString& maskId);
    void setTrackVolume(int trackIndex, double volume);

    // Reproducción (la vista previa real con FFmpeg es fase 2; el
    // cabezal avanza con un temporizador y la línea de tiempo lo muestra).
    void play();
    void pause();
    bool isPlaying() const { return m_playing; }
    void seek(double seconds);

    // Marcas de entrada/salida (teclas I/O); -1 = sin marca.
    double inPoint() const { return m_inPoint; }
    double outPoint() const { return m_outPoint; }
    void setInPoint(double seconds) { m_inPoint = seconds; }
    void setOutPoint(double seconds) { m_outPoint = seconds; }

    // Exporta con la cola en segundo plano. Devuelve el id del trabajo
    // o -1 si el proyecto no tiene video.
    int exportMp4(const QString& outputPath, const QString& resolution = "1080p");
    ExportQueue* exportQueue() const { return m_exportQueue; }

    // Guarda el proyecto actual (pide ruta si no tiene).
    bool saveCurrentProject();

    // Estado del proyecto como JSON (para MCP: keakon://project/state).
    QString projectStateJson() const;

public slots:
    void splitSelected();      // dividir en el cabezal (S)
    void duplicateSelected();  // duplicar clip (Ctrl+D)
    void deleteSelected();     // borrar clip (Supr)
    void onTimelineClipSelected(int track, int index);
    void onTimelineClipsChanged();

private slots:
    void newProject();
    void openProject();
    bool saveProject();
    bool saveProjectAs();
    void exportProject();
    void importMedia();
    void importSubtitles();
    void addText();
    void addSticker();
    void addBackground();
    void onFormatChanged(const QString& format);
    void onFilterSelected(int row);
    void onEffectSelected(int row);
    void onTransitionSelected(int row);
    void onInspectorChanged();
    void onPlayTimer();
    void onAutosaveTimer();
    void undo();
    void redo();

private:
    void buildUi();
    void buildMenu();
    void buildToolbar();
    void buildToolPanel();
    void buildInspector();
    void buildShortcuts();
    void applyDarkTheme();
    void refreshCatalogLists();
    void refreshTimeline();
    void setStatus(const QString& text);
    void pushHistory();
    void restoreHistory(int index);
    void updateInspectorFromSelection();
    void updateFilterAvailability();
    QString probeDuration(const QString& filePath, bool* ok = nullptr);
    QString autosavePath() const;
    Clip* selectedClip(int* trackOut = nullptr, int* indexOut = nullptr);

    Project m_project;
    QString m_projectPath;
    bool m_dirty = false;

    PreviewWidget* m_preview = nullptr;
    TimelineWidget* m_timeline = nullptr;
    ExportQueue* m_exportQueue = nullptr;
    QComboBox* m_formatBox = nullptr;
    QListWidget* m_filterList = nullptr;
    QListWidget* m_effectList = nullptr;
    QListWidget* m_transitionList = nullptr;
    QListWidget* m_mediaList = nullptr;

    // Inspector (derecha).
    QSlider* m_brightnessSlider = nullptr;
    QSlider* m_contrastSlider = nullptr;
    QSlider* m_saturationSlider = nullptr;
    QSlider* m_temperatureSlider = nullptr;
    QSlider* m_speedSlider = nullptr;
    QSlider* m_volumeSlider = nullptr;
    QSlider* m_fadeInSlider = nullptr;
    QSlider* m_fadeOutSlider = nullptr;
    QLineEdit* m_chromaColorEdit = nullptr;
    QSlider* m_chromaToleranceSlider = nullptr;
    QCheckBox* m_chromaEnabledBox = nullptr;

    // Volumen por pista (índice -> 0..2). Se aplica al exportar
    // (ExportJob::trackVolumes); el volumen por clip vive en Clip::volume.
    QMap<int, double> m_trackVolumes;

    QTimer* m_autosaveTimer = nullptr;
    QTimer* m_playTimer = nullptr;
    bool m_playing = false;
    double m_inPoint = -1.0;
    double m_outPoint = -1.0;

    QVector<QByteArray> m_history;
    int m_historyIndex = -1;
};
