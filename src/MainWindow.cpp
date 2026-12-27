// KeakonEdit — ventana principal.
#include "MainWindow.h"

#include <QDockWidget>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QInputDialog>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QCheckBox>
#include <QMenuBar>
#include <QMessageBox>
#include <QProcess>
#include <QPushButton>
#include <QShortcut>
#include <QSlider>
#include <QSplitter>
#include <QStandardPaths>
#include <QStatusBar>
#include <QTabWidget>
#include <QTimer>
#include <QToolBar>
#include <QUuid>
#include <QVBoxLayout>

#include "AudioMixer.h"
#include "Captions.h"
#include "Catalog.h"
#include "ClipUtils.h"
#include "ExportDialog.h"
#include "Exporter.h"
#include "PreviewWidget.h"
#include "TimelineWidget.h"

namespace {
QString newClipId() {
    return QStringLiteral("clip-%1").arg(
        QUuid::createUuid().toString(QUuid::WithoutBraces).left(8));
}
double trackEnd(const Track& track) {
    double end = 0.0;
    for (const Clip& c : track.clips)
        end = qMax(end, keakon::clipEndSec(c));
    return end;
}
}  // namespace

MainWindow::MainWindow(QWidget* parent)
    : QMainWindow(parent), m_project(Project::empty()) {
    setWindowTitle("KeakonEdit — Editor de video");
    resize(1280, 800);
    m_exportQueue = new ExportQueue(this);
    applyDarkTheme();
    buildUi();
    buildMenu();
    buildToolbar();
    buildToolPanel();
    buildInspector();
    buildShortcuts();
    refreshCatalogLists();
    m_timeline->setProject(&m_project);
    pushHistory();
    setStatus("KeakonEdit 0.1.0 — Windows • Qt 6 + C++20 • Autor: Deybi Diaz");

    m_autosaveTimer = new QTimer(this);
    connect(m_autosaveTimer, &QTimer::timeout, this,
            &MainWindow::onAutosaveTimer);
    m_autosaveTimer->start(60000);  // auto-guardado cada 60 s

    m_playTimer = new QTimer(this);
    connect(m_playTimer, &QTimer::timeout, this, &MainWindow::onPlayTimer);
}

void MainWindow::applyDarkTheme() {
    setStyleSheet(
        "QMainWindow, QDockWidget, QWidget { background: #121212; color: #e8eef2; }"
        "QToolBar { background: #1a1a1a; border: none; spacing: 6px; }"
        "QTabWidget::pane { border: 1px solid #2a3440; }"
        "QTabBar::tab { background: #1e1e1e; padding: 8px 12px; }"
        "QTabBar::tab:selected { background: #14e5c5; color: #04231d; }"
        "QListWidget { background: #1e1e1e; border: 1px solid #2a3440; }"
        "QListWidget::item:selected { background: #14e5c5; color: #04231d; }"
        "QComboBox, QPushButton, QLineEdit { background: #1e1e1e; border: 1px solid #2a3440; padding: 4px 8px; }"
        "QSlider::groove:horizontal { background: #2a3440; height: 4px; }"
        "QSlider::handle:horizontal { background: #14e5c5; width: 14px; margin: -5px 0; border-radius: 7px; }"
        "QStatusBar { background: #1a1a1a; color: #8a9aa8; }");
}

void MainWindow::buildUi() {
    auto* splitter = new QSplitter(Qt::Vertical, this);
    m_preview = new PreviewWidget(splitter);
    m_timeline = new TimelineWidget(splitter);
    splitter->addWidget(m_preview);
    splitter->addWidget(m_timeline);
    splitter->setStretchFactor(0, 3);
    splitter->setStretchFactor(1, 1);
    setCentralWidget(splitter);

    connect(m_timeline, &TimelineWidget::playheadChanged, this,
            [this](double s) { setStatus(QString("Cabezal: %1 s").arg(s, 0, 'f', 1)); });
    connect(m_timeline, &TimelineWidget::clipSelected, this,
            &MainWindow::onTimelineClipSelected);
    connect(m_timeline, &TimelineWidget::clipsChanged, this,
            &MainWindow::onTimelineClipsChanged);
}

void MainWindow::buildMenu() {
    QMenu* file = menuBar()->addMenu("Archivo");
    file->addAction("Nuevo proyecto", this, &MainWindow::newProject, QKeySequence::New);
    file->addAction("Abrir proyecto…", this, &MainWindow::openProject, QKeySequence::Open);
    file->addAction("Guardar proyecto", this, &MainWindow::saveProject, QKeySequence::Save);
    file->addAction("Guardar proyecto como…", this, &MainWindow::saveProjectAs,
                    QKeySequence::SaveAs);
    file->addSeparator();
    file->addAction("Importar medios…", this, &MainWindow::importMedia);
    file->addAction("Importar subtítulos (.srt)…", this, &MainWindow::importSubtitles);
    file->addSeparator();
    file->addAction("Exportar MP4…", this, &MainWindow::exportProject);
    file->addSeparator();
    file->addAction("Salir", this, &QWidget::close, QKeySequence::Quit);

    QMenu* edit = menuBar()->addMenu("Editar");
    edit->addAction("Deshacer", this, &MainWindow::undo, QKeySequence::Undo);
    edit->addAction("Rehacer", this, &MainWindow::redo, QKeySequence::Redo);
    edit->addSeparator();
    // Dividir/duplicar/borrar/copiar/pegar los gestiona la línea de tiempo
    // con el teclado (S, Ctrl+D, Supr, Ctrl+C/V); el menú los dispara igual.
    edit->addAction("Dividir en el cabezal (S)", this, &MainWindow::splitSelected);
    edit->addAction("Duplicar clip (Ctrl+D)", this, &MainWindow::duplicateSelected);
    edit->addAction("Borrar clip (Supr)", this, &MainWindow::deleteSelected);
    edit->addSeparator();
    edit->addAction("Añadir texto…", this, &MainWindow::addText);
    edit->addAction("Añadir sticker…", this, &MainWindow::addSticker);
    edit->addAction("Añadir fondo…", this, &MainWindow::addBackground);

    QMenu* exportMenu = menuBar()->addMenu("Exportar");
    exportMenu->addAction("Exportar MP4…", this, &MainWindow::exportProject);

    QMenu* help = menuBar()->addMenu("Ayuda");
    help->addAction("Acerca de KeakonEdit", this, [this] {
        QMessageBox::about(this, "KeakonEdit",
                           "KeakonEdit 0.1.0\n\n"
                           "Editor de video estilo CapCut para Windows.\n"
                           "Programa de escritorio nativo (Qt 6 + C++20).\n\n"
                           "Autor: Deybi Diaz\n\n"
                           "Control por IA (MCP): ver MCP.md — el servidor "
                           "MCP expone todos los controles por stdio y por "
                           "HTTP local (puerto 8931, solo localhost).");
    });
}

void MainWindow::buildToolbar() {
    QToolBar* bar = addToolBar("Principal");
    bar->addAction("Nuevo", this, &MainWindow::newProject);
    bar->addAction("Abrir", this, &MainWindow::openProject);
    bar->addAction("Guardar", this, &MainWindow::saveProject);
    bar->addSeparator();
    bar->addAction("Importar", this, &MainWindow::importMedia);
    bar->addAction("Texto", this, &MainWindow::addText);
    bar->addSeparator();
    bar->addAction("Exportar MP4", this, &MainWindow::exportProject);
    bar->addSeparator();
    m_formatBox = new QComboBox(this);
    m_formatBox->addItems({"9:16", "16:9", "1:1", "4:5"});
    connect(m_formatBox, &QComboBox::currentTextChanged, this,
            &MainWindow::onFormatChanged);
    bar->addWidget(m_formatBox);
    bar->addSeparator();
    bar->addWidget(new QLabel("Zoom línea de tiempo:", this));
    auto* zoom = new QSlider(Qt::Horizontal, this);
    zoom->setRange(5, 400);
    zoom->setValue(40);
    zoom->setFixedWidth(140);
    connect(zoom, &QSlider::valueChanged, m_timeline,
            &TimelineWidget::setPixelsPerSecond);
    bar->addWidget(zoom);
}

void MainWindow::buildToolPanel() {
    auto* dock = new QDockWidget("Herramientas", this);
    dock->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
    auto* tabs = new QTabWidget(dock);

    m_mediaList = new QListWidget(tabs);
    m_mediaList->addItem("Importar video, foto o audio…");
    tabs->addTab(m_mediaList, "Medios");
    connect(m_mediaList, &QListWidget::itemDoubleClicked, this,
            [this](QListWidgetItem*) { importMedia(); });

    auto* text = new QListWidget(tabs);
    for (const auto& s : keakon::textStyles())
        text->addItem(QString::fromStdString(s.name));
    tabs->addTab(text, "Texto");
    connect(text, &QListWidget::itemDoubleClicked, this,
            [this](QListWidgetItem* item) { Q_UNUSED(item); addText(); });

    m_filterList = new QListWidget(tabs);
    tabs->addTab(m_filterList, "Filtros");
    m_effectList = new QListWidget(tabs);
    tabs->addTab(m_effectList, "Efectos");
    m_transitionList = new QListWidget(tabs);
    tabs->addTab(m_transitionList, "Transiciones");

    auto* audio = new QListWidget(tabs);
    audio->addItem("Silencio: detectar y quitar (FFmpeg)");
    audio->addItem("Ducking: la música baja con la voz");
    audio->addItem("Normalización loudnorm (-16 LUFS)");
    tabs->addTab(audio, "Audio");

    auto* project = new QListWidget(tabs);
    project->addItem("Proyecto .keakon (JSON local)");
    project->addItem("Auto-guardado cada 60 s (.autosave.keakon)");
    tabs->addTab(project, "Proyecto");

    dock->setWidget(tabs);
    addDockWidget(Qt::LeftDockWidgetArea, dock);

    connect(m_filterList, &QListWidget::currentRowChanged, this,
            &MainWindow::onFilterSelected);
    connect(m_effectList, &QListWidget::currentRowChanged, this,
            &MainWindow::onEffectSelected);
    connect(m_transitionList, &QListWidget::currentRowChanged, this,
            &MainWindow::onTransitionSelected);
}

void MainWindow::buildInspector() {
    auto* dock = new QDockWidget("Inspector", this);
    dock->setAllowedAreas(Qt::RightDockWidgetArea | Qt::LeftDockWidgetArea);
    auto* panel = new QWidget(dock);
    auto* form = new QFormLayout(panel);

    auto makeSlider = [this](int min, int max, int value) {
        auto* slider = new QSlider(Qt::Horizontal, this);
        slider->setRange(min, max);
        slider->setValue(value);
        connect(slider, &QSlider::valueChanged, this,
                &MainWindow::onInspectorChanged);
        return slider;
    };
    m_brightnessSlider = makeSlider(-100, 100, 0);    // brillo -1..1
    m_contrastSlider = makeSlider(0, 200, 100);       // contraste 0..2
    m_saturationSlider = makeSlider(0, 200, 100);     // saturación 0..2
    m_temperatureSlider = makeSlider(-100, 100, 0);   // temperatura -1..1
    m_speedSlider = makeSlider(25, 400, 100);         // velocidad 0.25..4x
    m_volumeSlider = makeSlider(0, 200, 100);         // volumen 0..2
    m_fadeInSlider = makeSlider(0, 200, 0);           // fundido entrada 0..2 s
    m_fadeOutSlider = makeSlider(0, 200, 0);          // fundido salida 0..2 s
    m_chromaToleranceSlider = makeSlider(0, 100, 30); // tolerancia 0..1

    form->addRow("Brillo:", m_brightnessSlider);
    form->addRow("Contraste:", m_contrastSlider);
    form->addRow("Saturación:", m_saturationSlider);
    form->addRow("Temperatura:", m_temperatureSlider);
    form->addRow("Velocidad:", m_speedSlider);
    form->addRow("Volumen:", m_volumeSlider);
    form->addRow("Fundido entrada:", m_fadeInSlider);
    form->addRow("Fundido salida:", m_fadeOutSlider);

    m_chromaEnabledBox = new QCheckBox("Chroma key (quitar fondo)", this);
    connect(m_chromaEnabledBox, &QCheckBox::toggled, this,
            &MainWindow::onInspectorChanged);
    form->addRow(m_chromaEnabledBox);
    m_chromaColorEdit = new QLineEdit("#00FF00", this);
    connect(m_chromaColorEdit, &QLineEdit::editingFinished, this,
            &MainWindow::onInspectorChanged);
    form->addRow("Color chroma:", m_chromaColorEdit);
    form->addRow("Tolerancia chroma:", m_chromaToleranceSlider);

    auto* hint = new QLabel(
        "Selecciona un clip en la línea de tiempo para ajustar sus "
        "propiedades. Los filtros se deshabilitan en clips de texto/audio.",
        panel);
    hint->setWordWrap(true);
    form->addRow(hint);

    dock->setWidget(panel);
    addDockWidget(Qt::RightDockWidgetArea, dock);
}

void MainWindow::buildShortcuts() {
    // Atajos globales de la ventana (la línea de tiempo gestiona S, Ctrl+D,
    // Supr, Ctrl+C/V cuando tiene el foco; aquí no se duplican).
    auto* playPause = new QShortcut(QKeySequence(Qt::Key_Space), this);
    connect(playPause, &QShortcut::activated, this, [this] {
        if (m_playing) pause(); else play();
    });
    auto* left = new QShortcut(QKeySequence(Qt::Key_Left), this);
    connect(left, &QShortcut::activated, this, [this] {
        seek(m_timeline->playhead() - 1.0);
    });
    auto* right = new QShortcut(QKeySequence(Qt::Key_Right), this);
    connect(right, &QShortcut::activated, this, [this] {
        seek(m_timeline->playhead() + 1.0);
    });
    auto* markIn = new QShortcut(QKeySequence(Qt::Key_I), this);
    connect(markIn, &QShortcut::activated, this, [this] {
        m_inPoint = m_timeline->playhead();
        setStatus(QString("Entrada marcada: %1 s").arg(m_inPoint, 0, 'f', 1));
    });
    auto* markOut = new QShortcut(QKeySequence(Qt::Key_O), this);
    connect(markOut, &QShortcut::activated, this, [this] {
        m_outPoint = m_timeline->playhead();
        setStatus(QString("Salida marcada: %1 s").arg(m_outPoint, 0, 'f', 1));
    });
}

void MainWindow::refreshCatalogLists() {
    for (const auto& f : keakon::filters())
        m_filterList->addItem(QString::fromStdString(f.name));
    for (const auto& e : keakon::effects())
        m_effectList->addItem(QString::fromStdString(e.name + " — " + e.desc));
    for (const auto& t : keakon::transitions())
        m_transitionList->addItem(QString::fromStdString(t.name));
}

void MainWindow::refreshTimeline() {
    m_timeline->update();
}

void MainWindow::setStatus(const QString& text) {
    statusBar()->showMessage(text);
}

// --- Historial deshacer/rehacer (instantáneas JSON del proyecto) ---
void MainWindow::pushHistory() {
    const QByteArray snapshot =
        QJsonDocument(m_project.toJson()).toJson(QJsonDocument::Compact);
    if (m_historyIndex >= 0 && m_historyIndex < m_history.size() &&
        m_history[m_historyIndex] == snapshot)
        return;  // sin cambios desde la última instantánea
    while (m_history.size() > m_historyIndex + 1) m_history.removeLast();
    m_history.append(snapshot);
    if (m_history.size() > 100) m_history.removeFirst();
    m_historyIndex = m_history.size() - 1;
    m_dirty = true;
}

void MainWindow::restoreHistory(int index) {
    if (index < 0 || index >= m_history.size()) return;
    const QJsonDocument doc = QJsonDocument::fromJson(m_history[index]);
    if (!doc.isObject()) return;
    m_project = Project::fromJson(doc.object());
    m_historyIndex = index;
    m_timeline->setProject(&m_project);  // el puntero no cambia de dirección
    m_preview->setFormat(m_project.format);
    m_formatBox->setCurrentText(m_project.format);
    m_dirty = true;
    refreshTimeline();
}

void MainWindow::undo() {
    if (m_historyIndex > 0) {
        restoreHistory(m_historyIndex - 1);
        setStatus("Deshecho.");
    }
}

void MainWindow::redo() {
    if (m_historyIndex + 1 < m_history.size()) {
        restoreHistory(m_historyIndex + 1);
        setStatus("Rehecho.");
    }
}

void MainWindow::onTimelineClipSelected(int track, int index) {
    Q_UNUSED(track);
    Q_UNUSED(index);
    updateInspectorFromSelection();
    updateFilterAvailability();
}

void MainWindow::onTimelineClipsChanged() {
    pushHistory();
    refreshTimeline();
}

void MainWindow::updateFilterAvailability() {
    Clip* clip = selectedClip();
    const bool applicable =
        clip && keakon::isFilterApplicableTo(clip->type.toStdString());
    // Pulido: Filtros deshabilitado en texto/audio.
    m_filterList->setEnabled(applicable);
    if (!applicable && clip)
        setStatus(QString("Filtros no disponibles para clips de %1.")
                      .arg(clip->type));
}

void MainWindow::updateInspectorFromSelection() {
    Clip* clip = selectedClip();
    const bool has = (clip != nullptr);
    for (QSlider* s : {m_brightnessSlider, m_contrastSlider, m_saturationSlider,
                       m_temperatureSlider, m_speedSlider, m_volumeSlider,
                       m_fadeInSlider, m_fadeOutSlider,
                       m_chromaToleranceSlider})
        s->setEnabled(has);
    m_chromaEnabledBox->setEnabled(has);
    m_chromaColorEdit->setEnabled(has);
    if (!has) return;
    // Refleja los valores guardados en el clip (Project.h v2: Lumetri,
    // velocidad, fundidos y chroma viven en el Clip).
    m_speedSlider->setValue(static_cast<int>(clip->speed * 100));
    m_brightnessSlider->setValue(static_cast<int>(clip->lumetri.exposure * 50.0));
    m_contrastSlider->setValue(static_cast<int>(clip->lumetri.contrast + 100.0));
    m_saturationSlider->setValue(static_cast<int>(clip->lumetri.saturation + 100.0));
    m_temperatureSlider->setValue(static_cast<int>(clip->lumetri.temperature));
    m_fadeInSlider->setValue(static_cast<int>(keakon::usToSec(clip->fadeInUs) * 100.0));
    m_fadeOutSlider->setValue(static_cast<int>(keakon::usToSec(clip->fadeOutUs) * 100.0));
    m_chromaEnabledBox->setChecked(clip->chromaKey.enabled);
    m_chromaColorEdit->setText(clip->chromaKey.color);
    m_chromaToleranceSlider->setValue(static_cast<int>(clip->chromaKey.tolerance));
}

void MainWindow::onInspectorChanged() {
    Clip* clip = selectedClip();
    if (!clip) return;
    const double brightness = m_brightnessSlider->value() / 100.0;
    const double contrast = m_contrastSlider->value() / 100.0;
    const double saturation = m_saturationSlider->value() / 100.0;
    const double temperature = m_temperatureSlider->value() / 100.0;
    setClipLumetri(clip->id, brightness, contrast, saturation, temperature);

    clip->speed = m_speedSlider->value() / 100.0;
    int trackIndex = -1;
    selectedClip(&trackIndex);
    if (trackIndex >= 0)
        setTrackVolume(trackIndex, m_volumeSlider->value() / 100.0);
    clip->fadeInUs = keakon::secToUs(m_fadeInSlider->value() / 100.0);
    clip->fadeOutUs = keakon::secToUs(m_fadeOutSlider->value() / 100.0);
    if (m_chromaEnabledBox->isChecked()) {
        setClipChromaKey(clip->id, m_chromaColorEdit->text(),
                         m_chromaToleranceSlider->value() / 100.0);
    } else {
        clip->chromaKey.enabled = false;
    }
    pushHistory();
    refreshTimeline();
}

// --- Proyectos ---
void MainWindow::setProject(const Project& project) {
    m_project = project;
    m_projectPath.clear();
    m_formatBox->setCurrentText(m_project.format);
    m_preview->setFormat(m_project.format);
    m_timeline->setProject(&m_project);
    m_history.clear();
    m_historyIndex = -1;
    pushHistory();
    refreshTimeline();
}

void MainWindow::newProject() {
    setProject(Project::empty());
    setStatus("Proyecto nuevo creado.");
}

void MainWindow::openProject() {
    const QString path = QFileDialog::getOpenFileName(
        this, "Abrir proyecto", QString(), "Proyecto KeakonEdit (*.keakon)");
    if (path.isEmpty()) return;
    bool ok = false;
    Project loaded = Project::load(path, &ok);
    if (!ok) {
        QMessageBox::warning(this, "KeakonEdit", "No se pudo abrir ese proyecto.");
        return;
    }
    m_projectPath = path;
    setProject(loaded);
    setStatus("Proyecto abierto: " + m_project.name);
}

bool MainWindow::saveProject() {
    if (m_projectPath.isEmpty()) return saveProjectAs();
    if (m_project.save(m_projectPath)) {
        m_dirty = false;
        setStatus("Proyecto guardado.");
        return true;
    }
    QMessageBox::warning(this, "KeakonEdit", "No se pudo guardar el proyecto.");
    return false;
}

bool MainWindow::saveCurrentProject() {
    return saveProject();
}

bool MainWindow::saveProjectAs() {    const QString path = QFileDialog::getSaveFileName(
        this, "Guardar proyecto", "proyecto.keakon",
        "Proyecto KeakonEdit (*.keakon)");
    if (path.isEmpty()) return false;
    if (m_project.save(path)) {
        m_projectPath = path;
        m_dirty = false;
        setStatus("Proyecto guardado.");
        return true;
    }
    QMessageBox::warning(this, "KeakonEdit", "No se pudo guardar el proyecto.");
    return false;
}

QString MainWindow::autosavePath() const {
    if (!m_projectPath.isEmpty()) return m_projectPath + ".autosave.keakon";
    const QString dir = QStandardPaths::writableLocation(
        QStandardPaths::AppDataLocation);
    return dir + "/autosave.keakon";
}

void MainWindow::onAutosaveTimer() {
    if (!m_dirty) return;
    if (m_project.save(autosavePath())) {
        m_dirty = false;
        setStatus("Auto-guardado: " + autosavePath());
    }
}

// --- Importar medios ---
QString MainWindow::probeDuration(const QString& filePath, bool* ok) {
    QProcess proc;
    proc.start("ffprobe", {"-v", "error", "-show_entries", "format=duration",
                           "-of", "csv=p=0", filePath});
    if (!proc.waitForFinished(10000)) {
        proc.kill();
        if (ok) *ok = false;
        return QString();
    }
    const QString out = QString::fromUtf8(proc.readAllStandardOutput()).trimmed();
    bool valid = false;
    const double seconds = out.toDouble(&valid);
    if (ok) *ok = valid && seconds > 0.0;
    return valid ? QString::number(seconds, 'f', 3) : QString();
}

QString MainWindow::importMediaFile(const QString& filePath) {
    const QFileInfo info(filePath);
    if (!info.exists()) return QString();
    const QString suffix = info.suffix().toLower();
    static const QStringList kVideo = {"mp4", "mov", "mkv", "avi", "webm", "m4v"};
    static const QStringList kImage = {"png", "jpg", "jpeg", "webp", "bmp"};
    static const QStringList kAudio = {"mp3", "wav", "m4a", "ogg", "flac", "aac"};

    QString type;
    int trackIndex = 2;  // Video por defecto
    if (kVideo.contains(suffix)) {
        type = "video";
        trackIndex = 2;
    } else if (kImage.contains(suffix)) {
        type = "image";
        trackIndex = 2;
    } else if (kAudio.contains(suffix)) {
        type = "audio";
        trackIndex = 3;  // Voz / Audio
    } else {
        return QString();  // formato no reconocido
    }
    if (trackIndex >= m_project.tracks.size()) return QString();

    bool ok = false;
    const QString probed = probeDuration(filePath, &ok);
    double duration = ok ? probed.toDouble() : 0.0;
    if (duration <= 0.0) duration = (type == "image") ? 5.0 : 0.0;
    if (duration <= 0.0) return QString();  // ffprobe no pudo leer el archivo

    // Project.h v2: el medio vive en el pool de materiales; el clip solo
    // referencia su id. Los tiempos son microsegundos.
    Material mat;
    mat.kind = type;
    mat.source = QDir::toNativeSeparators(filePath);
    mat.name = info.baseName();
    mat.durationUs = keakon::secToUs(duration);
    const QString materialId = m_project.addMaterial(mat);

    Clip clip;
    clip.id = newClipId();
    clip.materialId = materialId;
    clip.name = info.baseName();
    clip.type = type;
    clip.startUs = keakon::secToUs(trackEnd(m_project.tracks[trackIndex]));
    clip.durationUs = mat.durationUs;
    clip.inUs = 0;
    clip.outUs = mat.durationUs;
    m_project.tracks[trackIndex].clips.append(clip);
    m_mediaList->addItem(info.fileName());
    pushHistory();
    refreshTimeline();
    setStatus(QString("Importado: %1 (%2 s)").arg(info.fileName()).arg(duration, 0, 'f', 1));
    return clip.id;
}

void MainWindow::importMedia() {
    const QStringList paths = QFileDialog::getOpenFileNames(
        this, "Importar medios", QString(),
        "Medios (*.mp4 *.mov *.mkv *.avi *.webm *.png *.jpg *.jpeg *.webp "
        "*.mp3 *.wav *.m4a *.ogg *.flac);;Video (*.mp4 *.mov *.mkv *.avi "
        "*.webm);;Imágenes (*.png *.jpg *.jpeg *.webp);;Audio (*.mp3 *.wav "
        "*.m4a *.ogg *.flac)");
    for (const QString& path : paths) importMediaFile(path);
}

void MainWindow::importSubtitles() {
    const QString path = QFileDialog::getOpenFileName(
        this, "Importar subtítulos", QString(), "Subtítulos SRT (*.srt)");
    if (path.isEmpty()) return;
    bool ok = false;
    const QVector<Caption> captions = Captions::loadSrt(path, &ok);
    if (!ok || captions.isEmpty()) {
        QMessageBox::warning(this, "KeakonEdit",
                             "No se pudo leer ese archivo .srt.");
        return;
    }
    Captions::addToProject(m_project, captions);
    pushHistory();
    refreshTimeline();
    setStatus(QString("Subtítulos importados: %1 entradas.").arg(captions.size()));
}

QString MainWindow::addTextClip(const QString& text, const QString& styleId,
                                double startSec, double durationSec) {
    if (text.isEmpty() || m_project.tracks.isEmpty()) return QString();
    Clip clip;
    clip.id = newClipId();
    clip.name = text.left(30);
    clip.type = "text";
    clip.textContent = text;
    clip.textStyleId = styleId;  // Project.h v2: estilo en textStyleId
    clip.startUs = keakon::secToUs(startSec);
    clip.durationUs = keakon::secToUs(durationSec);
    m_project.tracks[0].clips.append(clip);
    pushHistory();
    refreshTimeline();
    return clip.id;
}

void MainWindow::addText() {
    bool ok = false;
    const QString text = QInputDialog::getText(this, "Añadir texto", "Texto:",
                                               QLineEdit::Normal, "", &ok);
    if (!ok || text.isEmpty()) return;
    QStringList styles;
    for (const auto& s : keakon::textStyles())
        styles << QString::fromStdString(s.name);
    const QString styleName = QInputDialog::getItem(
        this, "Estilo de texto", "Estilo:", styles, 0, false, &ok);
    QString styleId = "plain";
    if (ok) {
        for (const auto& s : keakon::textStyles())
            if (QString::fromStdString(s.name) == styleName)
                styleId = QString::fromStdString(s.id);
    }
    addTextClip(text, styleId, m_timeline->playhead());
    setStatus("Texto añadido: " + text.left(30));
}

void MainWindow::addSticker() {
    const QString path = QFileDialog::getOpenFileName(
        this, "Añadir sticker (imagen)", QString(),
        "Imágenes (*.png *.jpg *.jpeg *.webp)");
    if (path.isEmpty() || m_project.tracks.size() < 2) return;
    Material mat;
    mat.kind = "sticker";
    mat.source = QDir::toNativeSeparators(path);
    mat.name = QFileInfo(path).baseName();
    mat.durationUs = keakon::secToUs(3.0);
    Clip clip;
    clip.id = newClipId();
    clip.materialId = m_project.addMaterial(mat);
    clip.name = QFileInfo(path).baseName();
    clip.type = "sticker";
    clip.startUs = keakon::secToUs(m_timeline->playhead());
    clip.durationUs = mat.durationUs;
    clip.inUs = 0;
    clip.outUs = mat.durationUs;
    m_project.tracks[1].clips.append(clip);  // pista Overlay
    pushHistory();
    refreshTimeline();
    setStatus("Sticker añadido.");
}

void MainWindow::addBackground() {
    const QString path = QFileDialog::getOpenFileName(
        this, "Añadir fondo (imagen)", QString(),
        "Imágenes (*.png *.jpg *.jpeg *.webp)");
    if (path.isEmpty() || m_project.tracks.size() < 3) return;
    Material mat;
    mat.kind = "image";
    mat.source = QDir::toNativeSeparators(path);
    mat.name = QFileInfo(path).baseName();
    mat.durationUs = keakon::secToUs(5.0);
    Clip clip;
    clip.id = newClipId();
    clip.materialId = m_project.addMaterial(mat);
    clip.name = "Fondo: " + QFileInfo(path).baseName();
    clip.type = "image";
    clip.startUs = keakon::secToUs(m_timeline->playhead());
    clip.durationUs = mat.durationUs;
    clip.inUs = 0;
    clip.outUs = mat.durationUs;
    m_project.tracks[2].clips.append(clip);  // pista Video, como fondo
    pushHistory();
    refreshTimeline();
    setStatus("Fondo añadido.");
}

// --- Clips (API pública) ---
Clip* MainWindow::findClip(const QString& clipId, int* trackOut, int* indexOut) {
    for (int ti = 0; ti < m_project.tracks.size(); ++ti) {
        auto& clips = m_project.tracks[ti].clips;
        for (int ci = 0; ci < clips.size(); ++ci) {
            if (clips[ci].id == clipId) {
                if (trackOut) *trackOut = ti;
                if (indexOut) *indexOut = ci;
                return &clips[ci];
            }
        }
    }
    return nullptr;
}

bool MainWindow::selectClip(const QString& clipId) {
    int track = -1, index = -1;
    if (!findClip(clipId, &track, &index)) return false;
    m_timeline->selectClip(track, index);
    return true;
}

Clip* MainWindow::selectedClip(int* trackOut, int* indexOut) {
    const auto [track, index] = m_timeline->selection();
    if (trackOut) *trackOut = track;
    if (indexOut) *indexOut = index;
    if (track < 0 || track >= m_project.tracks.size()) return nullptr;
    auto& clips = m_project.tracks[track].clips;
    if (index < 0 || index >= clips.size()) return nullptr;
    return &clips[index];
}

bool MainWindow::applyFilterToClip(const QString& clipId, const QString& filterId) {
    Clip* clip = findClip(clipId);
    if (!clip || !keakon::findFilter(filterId.toStdString())) return false;
    if (!keakon::isFilterApplicableTo(clip->type.toStdString())) return false;
    clip->filterId = filterId;
    pushHistory();
    refreshTimeline();
    return true;
}

bool MainWindow::applyEffectToClip(const QString& clipId, const QString& effectId) {
    Clip* clip = findClip(clipId);
    if (!clip || !keakon::findEffect(effectId.toStdString())) return false;
    clip->effectId = effectId;
    pushHistory();
    refreshTimeline();
    return true;
}

bool MainWindow::applyTransitionToClip(const QString& clipId,
                                       const QString& transitionId) {
    Clip* clip = findClip(clipId);
    if (!clip || !keakon::findTransition(transitionId.toStdString())) return false;
    clip->transitionId = transitionId;
    pushHistory();
    refreshTimeline();
    return true;
}

bool MainWindow::setClipSpeed(const QString& clipId, double speed) {
    Clip* clip = findClip(clipId);
    if (!clip || speed < 0.25 || speed > 4.0) return false;
    clip->speed = speed;
    pushHistory();
    refreshTimeline();
    return true;
}

bool MainWindow::setClipDuration(const QString& clipId, double durationSec) {
    Clip* clip = findClip(clipId);
    if (!clip || durationSec <= 0.0) return false;
    clip->durationUs = keakon::secToUs(durationSec);
    pushHistory();
    refreshTimeline();
    return true;
}

bool MainWindow::moveClip(const QString& clipId, double newStartSec) {
    Clip* clip = findClip(clipId);
    if (!clip || newStartSec < 0.0) return false;
    clip->startUs = keakon::secToUs(newStartSec);
    pushHistory();
    refreshTimeline();
    return true;
}

bool MainWindow::trimClip(const QString& clipId, double newStartSec,
                          double newDurationSec) {
    Clip* clip = findClip(clipId);
    if (!clip || newStartSec < 0.0 || newDurationSec <= 0.0) return false;
    clip->startUs = keakon::secToUs(newStartSec);
    clip->durationUs = keakon::secToUs(newDurationSec);
    pushHistory();
    refreshTimeline();
    return true;
}

bool MainWindow::setClipLumetri(const QString& clipId, double brightness,
                                double contrast, double saturation,
                                double temperature) {
    Clip* clip = findClip(clipId);
    if (!clip) return false;
    // Project.h v2: el color vive en Clip::lumetri (escalas de Color.h:
    // exposure en EV, temperature/contrast/saturation en -100..100).
    // El inspector usa brillo -1..1, contraste/saturación 0..2,
    // temperatura -1..1.
    clip->lumetri.exposure = qBound(-5.0, brightness * 2.0, 5.0);
    clip->lumetri.contrast = qBound(-100.0, (contrast - 1.0) * 100.0, 100.0);
    clip->lumetri.saturation =
        qBound(-100.0, (saturation - 1.0) * 100.0, 100.0);
    clip->lumetri.temperature = qBound(-100.0, temperature * 100.0, 100.0);
    pushHistory();
    refreshTimeline();
    return true;
}

bool MainWindow::setClipChromaKey(const QString& clipId, const QString& colorHex,
                                  double tolerance) {
    Clip* clip = findClip(clipId);
    if (!clip) return false;
    QString hex = colorHex;
    hex.remove('#');
    if (hex.size() != 6) return false;
    // Project.h v2: chroma en Clip::chromaKey (tolerancia 0..100).
    clip->chromaKey.enabled = true;
    clip->chromaKey.color = "#" + hex.toLower();
    clip->chromaKey.tolerance = qBound(0.0, tolerance * 100.0, 100.0);
    pushHistory();
    refreshTimeline();
    return true;
}

bool MainWindow::setClipMask(const QString& clipId, const QString& maskId) {
    Clip* clip = findClip(clipId);
    if (!clip) return false;
    // Las máscaras del catálogo son efectos (mask-circle, mask-rect) y en
    // Project.h v2 también quedan en Clip::mask.shape.
    if (maskId == "mask-circle")
        clip->mask.shape = "circle";
    else if (maskId == "mask-rect")
        clip->mask.shape = "rect";
    else
        return false;
    return applyEffectToClip(clipId, maskId);
}

void MainWindow::setTrackVolume(int trackIndex, double volume) {
    if (trackIndex < 0 || trackIndex >= m_project.tracks.size()) return;
    m_trackVolumes[trackIndex] = qBound(0.0, volume, 2.0);
}

// --- Reproducción ---
void MainWindow::play() {
    if (m_project.duration() <= 0.0) return;
    m_playing = true;
    m_playTimer->start(40);  // ~25 fps de avance del cabezal
    setStatus("Reproduciendo…");
}

void MainWindow::pause() {
    m_playing = false;
    m_playTimer->stop();
    setStatus("Pausa.");
}

void MainWindow::seek(double seconds) {
    m_timeline->setPlayhead(seconds);
}

void MainWindow::onPlayTimer() {
    const double next = m_timeline->playhead() + 0.04;
    if (next >= m_project.duration()) {
        pause();
        seek(0.0);
        return;
    }
    m_timeline->setPlayhead(next);
}

// --- Exportación ---
int MainWindow::exportMp4(const QString& outputPath, const QString& resolution) {
    ExportJob job;
    job.project = m_project;
    job.outputPath = outputPath;
    job.resolution = resolution;
    job.trimStart = m_inPoint;
    job.trimEnd = m_outPoint;
    // El color/chroma vive en el Clip (Project.h v2): sin overrides.
    job.trackVolumes = m_trackVolumes;
    return m_exportQueue->enqueue(job);
}

void MainWindow::exportProject() {
    if (m_project.duration() <= 0.0) {
        QMessageBox::information(this, "KeakonEdit",
                                 "Primero añade un clip de video a la línea de tiempo.");
        return;
    }
    ExportDialog dialog(m_exportQueue, m_project, this);
    dialog.setRange(m_inPoint, m_outPoint);
    dialog.setTrackVolumes(m_trackVolumes);
    dialog.exec();
}

QString MainWindow::projectStateJson() const {
    return QString::fromUtf8(
        QJsonDocument(m_project.toJson()).toJson(QJsonDocument::Compact));
}

// --- Catálogo (listas de la izquierda) ---
void MainWindow::onFormatChanged(const QString& format) {
    m_project.format = format;
    m_preview->setFormat(format);
    pushHistory();
    setStatus("Formato: " + format);
}

void MainWindow::onFilterSelected(int row) {
    if (row < 0 || row >= static_cast<int>(keakon::filters().size())) return;
    Clip* clip = selectedClip();
    if (!clip) {
        setStatus("Selecciona un clip en la línea de tiempo para aplicarle un filtro.");
        return;
    }
    const auto& f = keakon::filters()[static_cast<size_t>(row)];
    if (applyFilterToClip(clip->id, QString::fromStdString(f.id)))
        setStatus(QString("Filtro aplicado: %1").arg(QString::fromStdString(f.name)));
}

void MainWindow::onEffectSelected(int row) {
    if (row < 0 || row >= static_cast<int>(keakon::effects().size())) return;
    Clip* clip = selectedClip();
    if (!clip) {
        setStatus("Selecciona un clip en la línea de tiempo para aplicarle un efecto.");
        return;
    }
    const auto& e = keakon::effects()[static_cast<size_t>(row)];
    if (applyEffectToClip(clip->id, QString::fromStdString(e.id)))
        setStatus(QString("Efecto aplicado: %1").arg(QString::fromStdString(e.name)));
}

void MainWindow::onTransitionSelected(int row) {
    if (row < 0 || row >= static_cast<int>(keakon::transitions().size())) return;
    Clip* clip = selectedClip();
    if (!clip) {
        setStatus("Selecciona un clip para aplicarle una transición.");
        return;
    }
    const auto& t = keakon::transitions()[static_cast<size_t>(row)];
    if (applyTransitionToClip(clip->id, QString::fromStdString(t.id)))
        setStatus(QString("Transición aplicada: %1").arg(QString::fromStdString(t.name)));
}

void MainWindow::splitSelected() { m_timeline->splitAtPlayhead(); }
void MainWindow::duplicateSelected() { m_timeline->duplicateSelected(); }
void MainWindow::deleteSelected() { m_timeline->deleteSelected(); }
