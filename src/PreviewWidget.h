// KeakonEdit — vista previa del video (área central superior).
// QOpenGLWidget que muestra el fotograma REAL del clip seleccionado en el
// cabezal: RenderGraph (QRhi, mismo grafo que la exportación) renderiza el
// fotograma con la cadena de efectos — filtro y efecto del clip, Lumetri y
// máscara — y el widget lo dibuja con QPainter junto con el marco del
// formato, las zonas seguras y el texto del clip.
//
// El fotograma de origen lo extrae Cache (ffmpeg) y el shader lo aplica
// QRhi con el backend nativo (D3D12 en Windows, Vulkan fuera); el widget
// solo presenta el QImage resultante. Sin clip, muestra un patrón de
// prueba con gradiente + texto del formato (no un rectángulo vacío).
//
// Limitación v1: cada fotograma nuevo se extrae con ffmpeg (proceso por
// fotograma), así que la reproducción en tiempo real depende de lo rápido
// que ffmpeg entregue fotogramas; el RenderGraph cachea los últimos 64
// fotogramas (ir y volver sobre lo ya visto es instantáneo). En v2 un
// decodificador libav por streaming sustituirá la extracción por proceso.
#pragma once

#include <QImage>
#include <QOpenGLWidget>
#include <QTimer>

#include "Project.h"
#include "RenderGraph.h"

class PreviewWidget : public QOpenGLWidget {
    Q_OBJECT

public:
    explicit PreviewWidget(QWidget* parent = nullptr);

    void setFormat(const QString& format);  // "9:16" | "16:9" | "1:1" | "4:5"
    void setClip(const Clip& clip);         // clip seleccionado en el cabezal
    // Proyecto del clip: el Clip v2 solo guarda materialId; el archivo se
    // resuelve en el pool de materiales del Project. Sin proyecto, los
    // clips de vídeo/imagen no tienen de dónde sacar el fotograma.
    void setProject(const Project& project);
    void setLook(const keakon::ClipLook& look);  // Lumetri/máscara/chroma del usuario
    void setTimeUs(qint64 timeUs);         // cabezal (microsegundos)
    void setDurationUs(qint64 durationUs); // duración total del proyecto
    void setProjectFps(double fps);        // fps del proyecto (por defecto 30)

    qint64 timeUs() const { return m_timeUs; }
    bool isPlaying() const { return m_playing; }

public slots:
    void play();
    void pause();
    void togglePlay();

signals:
    void playheadChanged(qint64 timeUs);

protected:
    void initializeGL() override;
    void paintGL() override;
    void mousePressEvent(QMouseEvent* event) override;

private slots:
    void onTick();  // avanza el cabezal a fps del proyecto

private:
    QRect frameRect() const;                 // marco del formato, centrado
    QString formatTime(qint64 timeUs) const; // "MM:SS.cc"
    void drawTestPattern(QPainter& painter, const QRect& frame);
    void drawSafeZones(QPainter& painter, const QRect& frame);

    QString m_format = "9:16";
    Clip m_clip;
    bool m_hasClip = false;
    Project m_project;
    bool m_hasProject = false;
    keakon::ClipLook m_look;
    qint64 m_timeUs = 0;
    qint64 m_durationUs = 0;
    double m_fps = 30.0;
    bool m_playing = false;
    QTimer m_timer;

    keakon::RenderGraph m_graph;
    QImage m_lastFrame;  // último fotograma renderizado (evita parpadeo)
    QString m_lastKey;   // clave del último fotograma
};
