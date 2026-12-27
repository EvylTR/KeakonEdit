// KeakonEdit — vista previa (fotograma real vía RenderGraph/QRhi).
#include "PreviewWidget.h"

#include <QDebug>
#include <QLinearGradient>
#include <QMouseEvent>
#include <QOpenGLFunctions>
#include <QPainter>

PreviewWidget::PreviewWidget(QWidget* parent) : QOpenGLWidget(parent) {
    m_timer.setTimerType(Qt::PreciseTimer);
    connect(&m_timer, &QTimer::timeout, this, &PreviewWidget::onTick);
}

void PreviewWidget::setFormat(const QString& format) {
    m_format = format;
    m_lastKey.clear();
    update();
}

void PreviewWidget::setClip(const Clip& clip) {
    m_clip = clip;
    m_hasClip = true;
    m_lastKey.clear();
    update();
}

void PreviewWidget::setProject(const Project& project) {
    m_project = project;
    m_hasProject = true;
    m_lastKey.clear();
    update();
}

void PreviewWidget::setLook(const keakon::ClipLook& look) {
    m_look = look;
    m_lastKey.clear();
    update();
}

void PreviewWidget::setTimeUs(qint64 timeUs) {
    m_timeUs = qMax<qint64>(0, timeUs);
    update();
}

void PreviewWidget::setDurationUs(qint64 durationUs) {
    m_durationUs = qMax<qint64>(0, durationUs);
    update();
}

void PreviewWidget::setProjectFps(double fps) {
    m_fps = fps > 0.0 ? fps : 30.0;
    if (m_playing) {
        m_timer.setInterval(static_cast<int>(1000.0 / m_fps));
    }
}

void PreviewWidget::play() {
    if (m_playing) return;
    m_playing = true;
    m_timer.start(static_cast<int>(1000.0 / m_fps));
}

void PreviewWidget::pause() {
    m_playing = false;
    m_timer.stop();
}

void PreviewWidget::togglePlay() {
    if (m_playing) pause();
    else play();
}

void PreviewWidget::onTick() {
    // Avanza el cabezal un fotograma a fps del proyecto.
    const qint64 stepUs = static_cast<qint64>(1000000.0 / m_fps);
    qint64 next = m_timeUs + stepUs;
    const qint64 total = m_durationUs > 0 ? m_durationUs : m_clip.durationUs;
    if (total > 0 && next >= total) {
        next = 0;  // bucle al inicio
    }
    m_timeUs = next;
    emit playheadChanged(m_timeUs);
    update();
}

void PreviewWidget::initializeGL() {
    // El grafo QRhi crea su propio backend (D3D12/Vulkan/OpenGL) y no
    // depende del contexto OpenGL de este widget: solo presenta QImages.
    // La ruta del medio se resuelve en el pool de materiales del Project.
    m_graph.setSourceResolver([this](const Clip& clip) {
        if (!m_hasProject) return QString();
        const Material* material = m_project.findMaterial(clip.materialId);
        return material ? material->source : QString();
    });
    if (!m_graph.isInitialized() && !m_graph.init()) {
        qWarning("PreviewWidget: RenderGraph no se pudo iniciar: %s",
                 qPrintable(m_graph.log()));
    }
}

QRect PreviewWidget::frameRect() const {
    double ratio = 9.0 / 16.0;
    if (m_format == "16:9") ratio = 16.0 / 9.0;
    if (m_format == "1:1") ratio = 1.0;
    if (m_format == "4:5") ratio = 4.0 / 5.0;

    const int margin = 24;
    const int labelH = 28;  // espacio para "00:00.00 / 00:12.00" debajo
    int w = width() - 2 * margin;
    int h = static_cast<int>(w / ratio);
    if (h > height() - 2 * margin - labelH) {
        h = height() - 2 * margin - labelH;
        w = static_cast<int>(h * ratio);
    }
    return QRect((width() - w) / 2, margin, w, h);
}

QString PreviewWidget::formatTime(qint64 timeUs) const {
    const qint64 totalCs = timeUs / 10000;  // centésimas de segundo
    const int cs = static_cast<int>(totalCs % 100);
    const int s = static_cast<int>((totalCs / 100) % 60);
    const int m = static_cast<int>(totalCs / 6000);
    return QStringLiteral("%1:%2.%3")
        .arg(m, 2, 10, QLatin1Char('0'))
        .arg(s, 2, 10, QLatin1Char('0'))
        .arg(cs, 2, 10, QLatin1Char('0'));
}

void PreviewWidget::drawTestPattern(QPainter& painter, const QRect& frame) {
    QLinearGradient grad(frame.topLeft(), frame.bottomRight());
    grad.setColorAt(0.0, QColor("#0b1e3a"));
    grad.setColorAt(0.5, QColor("#0e3a34"));
    grad.setColorAt(1.0, QColor("#123a5e"));
    painter.fillRect(frame, grad);

    // Barras de color (patrón de prueba clásico) en la parte inferior.
    static const QColor kBars[] = {Qt::white, Qt::yellow, Qt::cyan, Qt::green,
                                   Qt::magenta, Qt::red, Qt::blue};
    const int barH = 18;
    const int barW = frame.width() / 7;
    for (int i = 0; i < 7; ++i) {
        painter.fillRect(frame.left() + i * barW, frame.bottom() - barH, barW, barH,
                         kBars[i]);
    }

    painter.setPen(Qt::white);
    QFont font = painter.font();
    font.setPointSize(16);
    font.setBold(true);
    painter.setFont(font);
    painter.drawText(frame.adjusted(0, 0, 0, -barH), Qt::AlignCenter,
                     QStringLiteral("Sin clip\n%1").arg(m_format));
}

void PreviewWidget::drawSafeZones(QPainter& painter, const QRect& frame) {
    // Acción segura (95%) y títulos seguros (90%), en discontinuo.
    const QPen actionPen(QColor("#14e5c5"), 1, Qt::DashLine);
    const QPen titlePen(QColor("#ffe600"), 1, Qt::DashLine);
    auto inset = [](const QRect& r, double f) {
        const int dx = static_cast<int>(r.width() * (1.0 - f) / 2.0);
        const int dy = static_cast<int>(r.height() * (1.0 - f) / 2.0);
        return r.adjusted(dx, dy, -dx, -dy);
    };
    painter.setPen(actionPen);
    painter.drawRect(inset(frame, 0.95));
    painter.setPen(titlePen);
    painter.drawRect(inset(frame, 0.90));
}

void PreviewWidget::paintGL() {
    QOpenGLFunctions* gl = context()->functions();
    gl->glClearColor(0.04f, 0.06f, 0.08f, 1.0f);
    gl->glClear(GL_COLOR_BUFFER_BIT);

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);

    const QRect frame = frameRect();
    if (frame.isEmpty()) return;

    // --- Fotograma real del clip en el cabezal (solo vídeo/imagen) ---
    QImage shown;
    const bool isMedia = m_hasClip && (m_clip.type == "video" || m_clip.type == "image");
    if (isMedia && !m_clip.materialId.isEmpty() && m_graph.isInitialized()) {
        const QSize renderSize = frame.size() * devicePixelRatioF();
        const QString key = keakon::RenderGraph::frameKey(m_clip, m_timeUs,
                                                          renderSize, m_look);
        if (key != m_lastKey) {
            QImage rendered = m_graph.renderFrame(m_clip, m_timeUs, renderSize, m_look);
            if (!rendered.isNull()) {
                rendered.setDevicePixelRatio(devicePixelRatioF());
                m_lastFrame = rendered;
                m_lastKey = key;
            }
        }
        shown = m_lastFrame;
    }

    painter.setPen(QPen(QColor("#14e5c5"), 2));
    if (!shown.isNull()) {
        painter.drawImage(frame, shown);
        painter.drawRect(frame);
    } else {
        drawTestPattern(painter, frame);
        painter.drawRect(frame);
    }

    // --- Zonas seguras ---
    drawSafeZones(painter, frame);

    // --- Texto del clip (clips de texto) dibujado encima ---
    if (m_hasClip && m_clip.type == "text" && !m_clip.textContent.isEmpty()) {
        QFont font = painter.font();
        font.setPointSize(28);
        font.setBold(true);
        painter.setFont(font);
        // Contorno negro + texto blanco (estilo subtítulo).
        painter.setPen(QPen(Qt::black, 4));
        painter.drawText(frame.adjusted(4, 4, 4, 4), Qt::AlignCenter, m_clip.textContent);
        painter.setPen(Qt::white);
        painter.drawText(frame, Qt::AlignCenter, m_clip.textContent);
    }

    // --- Efecto flash (overlay del catálogo): velo blanco breve ---
    // (El grafo no lo aplica; la UI lo dibuja encima del fotograma.)
    if (m_hasClip && m_clip.effectId == "flash") {
        painter.fillRect(frame, QColor(255, 255, 255, 90));
    }

    // --- Tiempo actual siempre visible debajo del cabezal ---
    const qint64 total = m_durationUs > 0 ? m_durationUs : m_clip.durationUs;
    QFont timeFont = painter.font();
    timeFont.setPointSize(11);
    painter.setFont(timeFont);
    painter.setPen(Qt::white);
    const QRect labelRect(frame.left(), frame.bottom() + 4, frame.width(), 24);
    painter.drawText(labelRect, Qt::AlignLeft | Qt::AlignVCenter,
                     QStringLiteral("%1 / %2")
                         .arg(formatTime(m_timeUs), formatTime(total)));
}

void PreviewWidget::mousePressEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) togglePlay();
    QOpenGLWidget::mousePressEvent(event);
}
