// KeakonEdit — persistencia local en SQLite (Qt Sql, driver QSQLITE).
//
// Autor: Deybi Diaz.
// PERSISTENCIA — dos formatos, con roles distintos:
//   * SQLite (este archivo): almacenamiento local principal. La base vive
//     en la carpeta de datos de la app (ver defaultPath(), normalmente
//     .../KeakonEdit/keakonedit.db) y guarda proyectos, clips, ajustes y
//     recientes. `saveProject()` / `loadProject()` son el guardar/abrir
//     normal del editor.
//   * .keakon JSON (src/Project.h, save()/load()): formato de intercambio
//     — exportar / importar proyectos para compartirlos o respaldarlos.
//
// ESQUEMA:
//   projects(id INTEGER PK, name TEXT, format TEXT, version INTEGER,
//            updated_at INTEGER (ms Unix), payload TEXT)
//     payload = proyecto completo serializado como JSON v2 (Project::toJson).
//     Es la fuente de verdad de la estructura; la tabla clips es un índice
//     consultable, no una segunda copia de la estructura.
//   clips(id INTEGER PK, project_id INTEGER FK -> projects, clip_id TEXT,
//         track_index INTEGER, track_kind TEXT, type TEXT, name TEXT,
//         material_id TEXT, start_us INTEGER, duration_us INTEGER)
//   settings(key TEXT PK, value TEXT)
//   recent(id INTEGER PK, path TEXT UNIQUE, last_opened INTEGER ms Unix)
//
// C++20. Requiere el módulo Qt Sql (Qt6::Sql) y el driver QSQLITE.
#pragma once

#include <QString>
#include <QStringList>
#include <QVector>
#include <QtSql/QSqlDatabase>

#include "Project.h"

class Database {
public:
    struct ProjectRow {
        int id = -1;
        QString name;
        QString format;
        int version = 0;
        qint64 updatedAt = 0;  // ms Unix
    };

    // Ruta por defecto de la base local (carpeta de datos de la app).
    static QString defaultPath();

    explicit Database(const QString& path = defaultPath());
    ~Database();

    Database(const Database&) = delete;
    Database& operator=(const Database&) = delete;

    bool open();   // crea el archivo y las tablas si no existen
    void close();
    bool isOpen() const;
    QString errorString() const { return m_lastError; }

    // --- Proyectos ---
    // Guarda el proyecto. Si projectId >= 0 actualiza esa fila; si no,
    // inserta una nueva. Devuelve el id de la fila o -1 si falló.
    // Escribe el payload JSON v2 completo y reescribe el índice de clips.
    int saveProject(const Project& project, int projectId = -1);
    Project loadProject(int projectId, bool* ok);
    QVector<ProjectRow> listProjects() const;
    bool deleteProject(int projectId);

    // --- Ajustes (clave/valor) ---
    bool setSetting(const QString& key, const QString& value);
    QString getSetting(const QString& key,
                       const QString& defaultValue = QString()) const;

    // --- Recientes (rutas de proyectos abiertos, más reciente primero) ---
    bool addRecent(const QString& path);
    QStringList recentPaths(int limit = 10) const;
    bool clearRecent();

private:
    bool createSchema();
    bool rebuildClipIndex(int projectId, const Project& project);

    QString m_path;
    QString m_connectionName;
    QSqlDatabase m_db;
    QString m_lastError;
};
