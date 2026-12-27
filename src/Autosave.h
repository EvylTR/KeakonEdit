// KeakonEdit — autoguardado y deshacer/rehacer por snapshots.
//
// Autor: Deybi Diaz.
// AutosaveManager escribe cada 60 s (la GUI lo dispara con un QTimer; aquí
// solo está la lógica de archivos) el proyecto en
//   <proyecto>.autosave.keakon
// y guarda una copia de versión con timestamp
//   <proyecto>.autosave.YYYYMMDD-hhmmss.keakon
// Se conservan como mucho 10 versiones; las más viejas se borran.
// `restoreLatest()` recupera la versión más reciente (o el autosave si no
// hay versiones). Los archivos .keakon son JSON v2 (formato de intercambio);
// el almacenamiento local principal es SQLite (src/Database.h).
//
// SnapshotStack es la pila de deshacer/rehacer del modelo: guarda snapshots
// JSON del proyecto (QString) con límite de 50. La GUI usa QUndoStack para
// sus comandos; esta pila es el respaldo simple del modelo y la que usan
// los tests. Cada push() descarta la rama de rehacer.
#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

#include "Project.h"

class AutosaveManager {
public:
    static constexpr int kIntervalSeconds = 60;
    static constexpr int kMaxVersions = 10;

    // `projectPath` es la ruta del .keakon del proyecto (o la ruta que
    // tendrá al guardarse por primera vez). El autosave vive junto a ella.
    explicit AutosaveManager(const QString& projectPath);

    QString projectPath() const { return m_projectPath; }
    QString autosavePath() const;
    bool hasAutosave() const;

    // Escribe el autosave y una copia de versión con timestamp. Devuelve
    // false si no se pudo escribir. Después poda versiones viejas.
    bool saveAutosave(const Project& project) const;

    // Copias de versión, de más reciente a más antigua.
    QStringList versionFiles() const;
    // Borra versiones sobrantes hasta dejar como mucho kMaxVersions.
    bool pruneVersions() const;

    // Restaura la versión más reciente; si no hay, el autosave; si no hay
    // nada, devuelve un proyecto vacío con *ok = false.
    Project restoreLatest(bool* ok) const;

private:
    QString versionFilePath(const QString& timestamp) const;
    QString m_projectPath;
};

class SnapshotStack {
public:
    static constexpr int kDefaultLimit = 50;

    explicit SnapshotStack(int limit = kDefaultLimit);

    // Guarda un snapshot (JSON del proyecto). Descarta la rama de rehacer
    // y, si se supera el límite, el snapshot más viejo.
    void push(const QString& json);
    bool canUndo() const;
    bool canRedo() const;
    // Devuelven el snapshot al que se mueve, o QString() si no se puede.
    QString undo();
    QString redo();
    QString current() const;
    int size() const { return m_history.size(); }
    void clear();

private:
    QVector<QString> m_history;
    int m_index = -1;  // posición del snapshot actual (-1 = vacío)
    int m_limit;
};
