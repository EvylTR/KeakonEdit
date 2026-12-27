// KeakonEdit — autoguardado y pila de snapshots.
#include "Autosave.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <algorithm>
#include <functional>

AutosaveManager::AutosaveManager(const QString& projectPath)
    : m_projectPath(projectPath) {}

QString AutosaveManager::autosavePath() const {
    return m_projectPath + ".autosave.keakon";
}

bool AutosaveManager::hasAutosave() const {
    return QFile::exists(autosavePath());
}

QString AutosaveManager::versionFilePath(const QString& timestamp) const {
    return m_projectPath + ".autosave." + timestamp + ".keakon";
}

bool AutosaveManager::saveAutosave(const Project& project) const {
    if (!project.save(autosavePath())) return false;
    const QString stamp =
        QDateTime::currentDateTime().toString("yyyyMMdd-hhmmss");
    // Si ya existe una versión con este mismo segundo, no duplicar.
    const QString versionPath = versionFilePath(stamp);
    if (!QFile::exists(versionPath)) {
        if (!project.save(versionPath)) return false;
    }
    pruneVersions();
    return true;
}

QStringList AutosaveManager::versionFiles() const {
    const QFileInfo info(m_projectPath);
    const QDir dir(info.absolutePath());
    const QString base = info.fileName() + ".autosave.";
    QStringList files;
    for (const QFileInfo& f :
         dir.entryInfoList({base + "*.keakon"}, QDir::Files, QDir::Name)) {
        // Solo versiones con timestamp (no el autosave principal, que no
        // lleva fecha: "<base>keakon" no casa con "<base>*.keakon"... sí
        // casa; se filtra por el patrón de fecha).
        const QString name = f.fileName();
        const QString middle =
            name.mid(base.size(), name.size() - base.size() - 7);  // sin ".keakon"
        // Formato esperado: YYYYMMDD-hhmmss (15 caracteres).
        if (middle.size() == 15 && middle[8] == '-')
            files.append(f.absoluteFilePath());
    }
    // QDir::Name ya ordena por nombre; el timestamp ordena cronológico.
    std::sort(files.begin(), files.end(), std::greater<QString>());
    return files;
}

bool AutosaveManager::pruneVersions() const {
    const QStringList files = versionFiles();
    bool ok = true;
    for (int i = kMaxVersions; i < files.size(); ++i)
        if (!QFile::remove(files[i])) ok = false;
    return ok;
}

Project AutosaveManager::restoreLatest(bool* ok) const {
    const QStringList files = versionFiles();
    if (!files.isEmpty()) return Project::load(files.first(), ok);
    if (hasAutosave()) return Project::load(autosavePath(), ok);
    if (ok) *ok = false;
    return Project::empty();
}

SnapshotStack::SnapshotStack(int limit)
    : m_limit(limit > 0 ? limit : kDefaultLimit) {}

void SnapshotStack::push(const QString& json) {
    // Descarta la rama de rehacer.
    if (m_index + 1 < m_history.size())
        m_history.erase(m_history.begin() + m_index + 1, m_history.end());
    m_history.append(json);
    if (m_history.size() > m_limit) m_history.removeFirst();
    m_index = m_history.size() - 1;
}

bool SnapshotStack::canUndo() const { return m_index > 0; }
bool SnapshotStack::canRedo() const {
    return m_index >= 0 && m_index + 1 < m_history.size();
}

QString SnapshotStack::undo() {
    if (!canUndo()) return QString();
    --m_index;
    return m_history[m_index];
}

QString SnapshotStack::redo() {
    if (!canRedo()) return QString();
    ++m_index;
    return m_history[m_index];
}

QString SnapshotStack::current() const {
    if (m_index < 0 || m_index >= m_history.size()) return QString();
    return m_history[m_index];
}

void SnapshotStack::clear() {
    m_history.clear();
    m_index = -1;
}
