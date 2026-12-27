// KeakonEdit — línea de tiempo de 5 pistas con los clips reales del Project.
//
// Pistas: Texto, Overlay, Video, Voz/Audio, Música.
// - Clips arrastrables (mover) y tiradores de recorte de 24 px en los bordes.
// - Dividir en el cabezal (tecla S), duplicar (Ctrl+D), borrar (Supr),
//   copiar/pegar (Ctrl+C/V).
// - Zoom con Ctrl+rueda y con slider externo (setPixelsPerSecond).
// - Ajuste magnético (snap) a bordes de clips y marcadores (8 px).
// - Regla con paso adaptativo al zoom; el tiempo bajo el cabezal siempre
//   visible; la duración del clip seleccionado se muestra junto a su nombre.
// - Scroll horizontal propio (barra inferior integrada).
//
// Project.h v2: los tiempos del Clip son microsegundos (startUs /
// durationUs); este widget trabaja en segundos internamente y convierte
// con ClipUtils.h. Dividir/duplicar/borrar usan Project::splitClip,
// Project::duplicateClip y Project::removeClip.
#pragma once

#include <QPair>
#include <QScrollBar>
#include <QVector>
#include <QWidget>

#include "Project.h"

class TimelineWidget : public QWidget {
    Q_OBJECT

public:
    explicit TimelineWidget(QWidget* parent = nullptr);

    void setProject(Project* project);
    Project* project() const { return m_project; }

    double playhead() const { return m_playhead; }
    void setPlayhead(double seconds);
    double pixelsPerSecond() const { return m_pxPerSec; }
    void setPixelsPerSecond(double px);

    // Marcadores de la línea de tiempo (segundos): el snap también se
    // pega a ellos.
    void setMarkers(const QVector<double>& markers) { m_markers = markers; }
    const QVector<double>& markers() const { return m_markers; }

    bool hasSelection() const { return m_selectedTrack >= 0; }
    QPair<int, int> selection() const { return {m_selectedTrack, m_selectedIndex}; }
    void clearSelection();
    // Selecciona un clip por pista/índice (lo usa MainWindow::selectClip,
    // y a través de él el servidor MCP).
    void selectClip(int track, int index);

public slots:
    void splitAtPlayhead();    // tecla S
    void duplicateSelected();  // Ctrl+D
    void deleteSelected();     // Supr
    void copySelected();       // Ctrl+C
    void pasteClipboard();     // Ctrl+V (pega en el cabezal)

signals:
    void playheadChanged(double seconds);
    void clipSelected(int track, int index);
    void clipsChanged();  // el proyecto cambió: guardar / auto-guardar

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private:
    enum class DragMode { None, MovePlayhead, MoveClip, TrimLeft, TrimRight };

    int trackAtY(int y) const;
    // Clip bajo el punto (coordenadas del widget). {-1,-1} si no hay.
    QPair<int, int> clipAt(const QPoint& pos) const;
    double timeAtX(int x) const;
    int xAtTime(double seconds) const;
    double snapTime(double seconds) const;  // magnético a bordes/marcadores
    double rulerStep() const;               // paso de la regla según el zoom
    void updateScrollBar();
    void ensurePlayheadVisible();
    Clip* selectedClip();
    QString uniqueClipId() const;

    Project* m_project = nullptr;
    double m_playhead = 0.0;   // segundos
    double m_pxPerSec = 40.0;  // zoom inicial
    double m_scrollX = 0.0;    // desplazamiento horizontal propio (px)

    int m_selectedTrack = -1;
    int m_selectedIndex = -1;
    Clip m_clipboard;
    bool m_hasClipboard = false;

    DragMode m_drag = DragMode::None;
    QPoint m_dragStartPos;
    double m_dragOrigStart = 0.0;
    double m_dragOrigDuration = 0.0;
    QVector<double> m_markers;

    QScrollBar* m_scrollBar = nullptr;

    static constexpr int kHeaderWidth = 90;
    static constexpr int kRulerHeight = 24;
    static constexpr int kTrackHeight = 44;
    static constexpr int kHandleWidth = 24;  // tiradores de recorte (táctil)
    static constexpr double kSnapPx = 8.0;   // tolerancia del snap en px
};
