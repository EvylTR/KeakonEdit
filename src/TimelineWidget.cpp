// KeakonEdit — línea de tiempo (clips reales, arrastre, recorte, snap).
#include "TimelineWidget.h"

#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QWheelEvent>
#include <QUuid>
#include <QtMath>

#include "ClipUtils.h"

namespace {
const QStringList kTracks = {"Texto", "Overlay", "Video", "Voz / Audio",
                             "Música"};
const QColor kClipColors[] = {QColor("#7c5cd6"), QColor("#2f7d6d"),
                              QColor("#1f6fb2"), QColor("#8a6d1f"),
                              QColor("#1f8a4c")};
QString formatTime(double seconds) {
    const int totalMs = static_cast<int>(seconds * 1000.0 + 0.5);
    const int ms = totalMs % 1000;
    const int s = (totalMs / 1000) % 60;
    const int m = (totalMs / 60000) % 60;
    return QStringLiteral("%1:%2.%3")
        .arg(m, 2, 10, QLatin1Char('0'))
        .arg(s, 2, 10, QLatin1Char('0'))
        .arg(ms / 100, 1, 10, QLatin1Char('0'));
}
}  // namespace

TimelineWidget::TimelineWidget(QWidget* parent) : QWidget(parent) {
    setMinimumHeight(kRulerHeight + kTracks.size() * kTrackHeight + 24);
    setFocusPolicy(Qt::StrongFocus);
    m_scrollBar = new QScrollBar(Qt::Horizontal, this);
    connect(m_scrollBar, &QScrollBar::valueChanged, this, [this](int value) {
        m_scrollX = value;
        update();
    });
}

void TimelineWidget::setProject(Project* project) {
    m_project = project;
    m_selectedTrack = -1;
    m_selectedIndex = -1;
    m_playhead = 0.0;
    m_scrollX = 0.0;
    updateScrollBar();
    update();
}

void TimelineWidget::setPlayhead(double seconds) {
    m_playhead = qMax(0.0, seconds);
    ensurePlayheadVisible();
    update();
    emit playheadChanged(m_playhead);
}

void TimelineWidget::setPixelsPerSecond(double px) {
    const double oldTime = timeAtX(width() / 2);
    m_pxPerSec = qBound(5.0, px, 400.0);
    // Mantener el mismo instante en el centro al cambiar el zoom.
    m_scrollX = qMax(0.0, oldTime * m_pxPerSec - width() / 2.0);
    updateScrollBar();
    update();
}

void TimelineWidget::clearSelection() {
    m_selectedTrack = -1;
    m_selectedIndex = -1;
    update();
}

void TimelineWidget::selectClip(int track, int index) {
    if (!m_project || track < 0 || track >= m_project->tracks.size()) return;
    if (index < 0 || index >= m_project->tracks[track].clips.size()) return;
    m_selectedTrack = track;
    m_selectedIndex = index;
    emit clipSelected(track, index);
    update();
}

int TimelineWidget::trackAtY(int y) const {
    const int rel = y - kRulerHeight;
    if (rel < 0) return -1;
    const int track = rel / kTrackHeight;
    return (track >= 0 && track < kTracks.size()) ? track : -1;
}

double TimelineWidget::timeAtX(int x) const {
    return (x - kHeaderWidth + m_scrollX) / m_pxPerSec;
}

int TimelineWidget::xAtTime(double seconds) const {
    return kHeaderWidth + static_cast<int>(seconds * m_pxPerSec - m_scrollX);
}

QPair<int, int> TimelineWidget::clipAt(const QPoint& pos) const {
    if (!m_project) return {-1, -1};
    const int track = trackAtY(pos.y());
    if (track < 0 || track >= m_project->tracks.size()) return {-1, -1};
    const double t = timeAtX(pos.x());
    const auto& clips = m_project->tracks[track].clips;
    for (int i = 0; i < clips.size(); ++i) {
        if (t >= keakon::clipStartSec(clips[i]) &&
            t <= keakon::clipEndSec(clips[i]))
            return {track, i};
    }
    return {-1, -1};
}

double TimelineWidget::snapTime(double seconds) const {
    if (!m_project) return seconds;
    const double tolSec = kSnapPx / m_pxPerSec;
    double best = seconds;
    double bestDist = tolSec;
    auto consider = [&](double edge) {
        const double dist = qAbs(edge - seconds);
        if (dist <= bestDist) {
            bestDist = dist;
            best = edge;
        }
    };
    consider(0.0);
    for (const Track& track : m_project->tracks)
        for (const Clip& clip : track.clips) {
            consider(keakon::clipStartSec(clip));
            consider(keakon::clipEndSec(clip));
        }
    for (const double marker : m_markers) consider(marker);
    return best;
}

double TimelineWidget::rulerStep() const {
    // Paso adaptativo: que las marcas queden separadas al menos ~60 px.
    static const double kSteps[] = {0.1, 0.2, 0.5, 1, 2, 5, 10, 15, 30, 60, 120};
    for (const double step : kSteps)
        if (step * m_pxPerSec >= 60.0) return step;
    return 300.0;
}

void TimelineWidget::updateScrollBar() {
    const double totalSec = m_project ? qMax(60.0, m_project->duration() + 10.0) : 60.0;
    const int contentWidth = static_cast<int>(totalSec * m_pxPerSec);
    const int viewWidth = qMax(1, width() - kHeaderWidth);
    m_scrollBar->setRange(0, qMax(0, contentWidth - viewWidth));
    m_scrollBar->setPageStep(viewWidth);
    m_scrollBar->setValue(static_cast<int>(m_scrollX));
    m_scrollBar->setGeometry(0, height() - m_scrollBar->sizeHint().height(),
                             width(), m_scrollBar->sizeHint().height());
}

void TimelineWidget::ensurePlayheadVisible() {
    const int px = xAtTime(m_playhead);
    const int viewWidth = width() - kHeaderWidth;
    if (px < kHeaderWidth + 10 || px > width() - 10) {
        m_scrollX = qMax(0.0, m_playhead * m_pxPerSec - viewWidth / 2.0);
        updateScrollBar();
    }
}

Clip* TimelineWidget::selectedClip() {
    if (!m_project || m_selectedTrack < 0 ||
        m_selectedTrack >= m_project->tracks.size())
        return nullptr;
    auto& clips = m_project->tracks[m_selectedTrack].clips;
    if (m_selectedIndex < 0 || m_selectedIndex >= clips.size()) return nullptr;
    return &clips[m_selectedIndex];
}

QString TimelineWidget::uniqueClipId() const {
    return QStringLiteral("clip-%1").arg(
        QUuid::createUuid().toString(QUuid::WithoutBraces).left(8));
}

void TimelineWidget::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.fillRect(rect(), QColor("#0b0f14"));

    const int contentBottom = height() - m_scrollBar->height();
    const double viewStart = m_scrollX / m_pxPerSec;
    const double viewEnd = viewStart + (width() - kHeaderWidth) / m_pxPerSec;

    // --- Regla de tiempo (paso adaptativo) ---
    p.setPen(QColor("#5a6b7c"));
    p.drawLine(kHeaderWidth, kRulerHeight, width(), kRulerHeight);
    const double step = rulerStep();
    const int firstMark = static_cast<int>(viewStart / step);
    for (int i = firstMark; i * step <= viewEnd + step; ++i) {
        const double t = i * step;
        if (t < 0) continue;
        const int x = xAtTime(t);
        const bool major = (i % 5 == 0) || step >= 5.0;
        p.drawLine(x, major ? 4 : 14, x, kRulerHeight);
        if (major) p.drawText(x + 3, 14, formatTime(t));
    }

    // --- Pistas y clips ---
    for (int ti = 0; ti < kTracks.size(); ++ti) {
        const int y = kRulerHeight + ti * kTrackHeight;
        if (y > contentBottom) break;
        p.fillRect(0, y, kHeaderWidth, kTrackHeight, QColor("#1e1e1e"));
        p.setPen(QColor("#c8d2dc"));
        p.drawText(8, y + kTrackHeight / 2 + 5, kTracks[ti]);
        p.setPen(QColor("#2a3440"));
        p.drawLine(0, y + kTrackHeight, width(), y + kTrackHeight);
        p.drawLine(kHeaderWidth, y, kHeaderWidth, y + kTrackHeight);

        if (!m_project || ti >= m_project->tracks.size()) continue;
        const auto& clips = m_project->tracks[ti].clips;
        for (int ci = 0; ci < clips.size(); ++ci) {
            const Clip& clip = clips[ci];
            const double startSec = keakon::clipStartSec(clip);
            const double durationSec = keakon::clipDurationSec(clip);
            const int x0 = xAtTime(startSec);
            const int x1 = xAtTime(startSec + durationSec);
            if (x1 < kHeaderWidth || x0 > width()) continue;
            const bool selected = (ti == m_selectedTrack && ci == m_selectedIndex);
            const QRect clipRect(x0, y + 4, qMax(4, x1 - x0), kTrackHeight - 8);
            p.fillRect(clipRect, kClipColors[ti % 5]);
            if (selected) {
                p.setPen(QPen(QColor("#14e5c5"), 2));
                p.drawRect(clipRect.adjusted(0, 0, -1, -1));
                // Tiradores de recorte de 24 px.
                p.fillRect(x0, y + 4, kHandleWidth, kTrackHeight - 8,
                           QColor(20, 229, 197, 90));
                p.fillRect(x1 - kHandleWidth, y + 4, kHandleWidth,
                           kTrackHeight - 8, QColor(20, 229, 197, 90));
            } else {
                p.setPen(QPen(QColor("#00000066"), 1));
                p.drawRect(clipRect.adjusted(0, 0, -1, -1));
            }
            p.setPen(Qt::white);
            QString label = clip.name.isEmpty() ? clip.type : clip.name;
            if (selected)
                label += QStringLiteral(" · %1s").arg(durationSec, 0, 'f', 1);
            p.drawText(clipRect.adjusted(6, 0, -6, 0),
                       Qt::AlignLeft | Qt::AlignVCenter,
                       p.fontMetrics().elidedText(label, Qt::ElideRight,
                                                  clipRect.width() - 12));
        }
    }

    // --- Marcadores ---
    p.setPen(QPen(QColor("#ffe600"), 1));
    for (const double marker : m_markers) {
        const int x = xAtTime(marker);
        if (x < kHeaderWidth || x > width()) continue;
        p.drawLine(x, kRulerHeight, x, contentBottom);
    }

    // --- Cabezal (tiempo siempre visible debajo, sin salirse) ---
    const int px = xAtTime(m_playhead);
    if (px >= kHeaderWidth - 5 && px <= width()) {
        p.setPen(QPen(QColor("#14e5c5"), 2));
        p.drawLine(px, 0, px, contentBottom);
        p.setBrush(QColor("#14e5c5"));
        p.drawRect(px - 5, 0, 10, 10);
        const QString timeText = formatTime(m_playhead);
        const int textW = p.fontMetrics().horizontalAdvance(timeText) + 10;
        int textX = qBound(kHeaderWidth, px - textW / 2, width() - textW);
        p.fillRect(textX, kRulerHeight + 2, textW, 16, QColor("#04231d"));
        p.setPen(QColor("#14e5c5"));
        p.drawText(textX + 5, kRulerHeight + 14, timeText);
    }
}

void TimelineWidget::mousePressEvent(QMouseEvent* event) {
    setFocus();
    if (!m_project) return;
    const auto [track, index] = clipAt(event->pos());
    m_dragStartPos = event->pos();
    if (track < 0) {
        // Clic en vacío: mueve el cabezal.
        m_drag = DragMode::MovePlayhead;
        setPlayhead(timeAtX(event->pos().x()));
        clearSelection();
        return;
    }
    m_selectedTrack = track;
    m_selectedIndex = index;
    emit clipSelected(track, index);
    const Clip& clip = m_project->tracks[track].clips[index];
    const int x0 = xAtTime(keakon::clipStartSec(clip));
    const int x1 = xAtTime(keakon::clipEndSec(clip));
    m_dragOrigStart = keakon::clipStartSec(clip);
    m_dragOrigDuration = keakon::clipDurationSec(clip);
    if (event->pos().x() - x0 <= kHandleWidth) {
        m_drag = DragMode::TrimLeft;
    } else if (x1 - event->pos().x() <= kHandleWidth) {
        m_drag = DragMode::TrimRight;
    } else {
        m_drag = DragMode::MoveClip;
    }
    update();
}

void TimelineWidget::mouseMoveEvent(QMouseEvent* event) {
    if (!m_project || m_drag == DragMode::None) return;
    Clip* clip = selectedClip();
    if (m_drag == DragMode::MovePlayhead) {
        setPlayhead(timeAtX(event->pos().x()));
        return;
    }
    if (!clip) return;
    const double dt = (event->pos().x() - m_dragStartPos.x()) / m_pxPerSec;
    if (m_drag == DragMode::MoveClip) {
        clip->startUs = keakon::secToUs(qMax(0.0, snapTime(m_dragOrigStart + dt)));
    } else if (m_drag == DragMode::TrimLeft) {
        const double newStart = snapTime(m_dragOrigStart + dt);
        const double end = m_dragOrigStart + m_dragOrigDuration;
        const double clamped = qBound(0.0, newStart, end - 0.1);
        clip->durationUs = keakon::secToUs(end - clamped);
        clip->startUs = keakon::secToUs(clamped);
    } else if (m_drag == DragMode::TrimRight) {
        clip->durationUs = keakon::secToUs(
            qMax(0.1, snapTime(m_dragOrigStart + m_dragOrigDuration + dt) -
                            m_dragOrigStart));
    }
    update();
}

void TimelineWidget::mouseReleaseEvent(QMouseEvent*) {
    if (m_drag == DragMode::MoveClip || m_drag == DragMode::TrimLeft ||
        m_drag == DragMode::TrimRight) {
        emit clipsChanged();
    }
    m_drag = DragMode::None;
}

void TimelineWidget::wheelEvent(QWheelEvent* event) {
    if (event->modifiers() & Qt::ControlModifier) {
        // Ctrl+rueda: zoom centrado en el cursor.
        const double factor = event->angleDelta().y() > 0 ? 1.2 : 1.0 / 1.2;
        setPixelsPerSecond(m_pxPerSec * factor);
        event->accept();
        return;
    }
    // Rueda normal: desplazamiento horizontal propio.
    const int delta = event->angleDelta().y() != 0 ? event->angleDelta().y()
                                                   : event->angleDelta().x();
    m_scrollX = qBound(0.0, m_scrollX - delta, static_cast<double>(m_scrollBar->maximum()));
    m_scrollBar->setValue(static_cast<int>(m_scrollX));
    update();
    event->accept();
}

void TimelineWidget::keyPressEvent(QKeyEvent* event) {
    const bool ctrl = event->modifiers() & Qt::ControlModifier;
    if (event->key() == Qt::Key_S && !ctrl) {
        splitAtPlayhead();
        event->accept();
        return;
    }
    if (ctrl && event->key() == Qt::Key_D) {
        duplicateSelected();
        event->accept();
        return;
    }
    if (event->key() == Qt::Key_Delete) {
        deleteSelected();
        event->accept();
        return;
    }
    if (ctrl && event->key() == Qt::Key_C) {
        copySelected();
        event->accept();
        return;
    }
    if (ctrl && event->key() == Qt::Key_V) {
        pasteClipboard();
        event->accept();
        return;
    }
    QWidget::keyPressEvent(event);
}

void TimelineWidget::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    updateScrollBar();
}

void TimelineWidget::splitAtPlayhead() {
    if (!m_project || m_selectedTrack < 0 || m_selectedIndex < 0) return;
    // Project::splitClip corta el clip en el instante dado (microsegundos)
    // y deja las dos mitades en la pista.
    if (!m_project->splitClip(m_selectedTrack, m_selectedIndex,
                              keakon::secToUs(m_playhead)))
        return;
    m_selectedIndex = m_selectedIndex + 1;
    emit clipSelected(m_selectedTrack, m_selectedIndex);
    emit clipsChanged();
    update();
}

void TimelineWidget::duplicateSelected() {
    if (!m_project || m_selectedTrack < 0 || m_selectedIndex < 0) return;
    if (!m_project->duplicateClip(m_selectedTrack, m_selectedIndex)) return;
    m_selectedIndex = m_selectedIndex + 1;
    emit clipSelected(m_selectedTrack, m_selectedIndex);
    emit clipsChanged();
    update();
}

void TimelineWidget::deleteSelected() {
    if (!m_project || m_selectedTrack < 0) return;
    if (!m_project->removeClip(m_selectedTrack, m_selectedIndex)) return;
    clearSelection();
    emit clipsChanged();
    update();
}

void TimelineWidget::copySelected() {
    Clip* clip = selectedClip();
    if (!clip) return;
    m_clipboard = *clip;
    m_hasClipboard = true;
}

void TimelineWidget::pasteClipboard() {
    if (!m_hasClipboard || !m_project || m_selectedTrack < 0) return;
    Clip copy = m_clipboard;
    copy.id = uniqueClipId();
    copy.startUs = keakon::secToUs(snapTime(m_playhead));
    auto& clips = m_project->tracks[m_selectedTrack].clips;
    clips.append(copy);
    m_selectedIndex = clips.size() - 1;
    emit clipSelected(m_selectedTrack, m_selectedIndex);
    emit clipsChanged();
    update();
}
