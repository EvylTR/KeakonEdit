// KeakonEdit — persistencia local en SQLite.
#include "Database.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QStandardPaths>
#include <QUuid>
#include <QtSql/QSqlError>
#include <QtSql/QSqlQuery>

QString Database::defaultPath() {
    const QString dir = QStandardPaths::writableLocation(
        QStandardPaths::AppDataLocation);
    return QDir(dir).filePath("keakonedit.db");
}

Database::Database(const QString& path)
    : m_path(path),
      m_connectionName("keakon_" +
                       QUuid::createUuid().toString(QUuid::WithoutBraces)) {}

Database::~Database() { close(); }

bool Database::open() {
    if (m_db.isOpen()) return true;
    const QDir dir(QFileInfo(m_path).absolutePath());
    if (!dir.exists() && !dir.mkpath(".")) {
        m_lastError = "No se pudo crear la carpeta de datos: " + dir.path();
        return false;
    }
    m_db = QSqlDatabase::addDatabase("QSQLITE", m_connectionName);
    m_db.setDatabaseName(m_path);
    if (!m_db.open()) {
        m_lastError = m_db.lastError().text();
        return false;
    }
    // Llaves foráneas para que borrar un proyecto borre sus clips.
    QSqlQuery pragma(m_db);
    pragma.exec("PRAGMA foreign_keys = ON");
    return createSchema();
}

void Database::close() {
    if (m_db.isOpen()) m_db.close();
    // Soltar nuestra referencia ANTES de removeDatabase: si no, Qt avisa
    // "connection ... is still in use, all queries will cease to work".
    m_db = QSqlDatabase();
    if (QSqlDatabase::contains(m_connectionName))
        QSqlDatabase::removeDatabase(m_connectionName);
}

bool Database::isOpen() const { return m_db.isOpen(); }

bool Database::createSchema() {
    static const char* kStatements[] = {
        "CREATE TABLE IF NOT EXISTS projects ("
        "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  name TEXT NOT NULL,"
        "  format TEXT NOT NULL DEFAULT '9:16',"
        "  version INTEGER NOT NULL DEFAULT 2,"
        "  updated_at INTEGER NOT NULL,"
        "  payload TEXT NOT NULL)",
        "CREATE TABLE IF NOT EXISTS clips ("
        "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  project_id INTEGER NOT NULL REFERENCES projects(id) "
        "    ON DELETE CASCADE,"
        "  clip_id TEXT NOT NULL,"
        "  track_index INTEGER NOT NULL,"
        "  track_kind TEXT NOT NULL,"
        "  type TEXT NOT NULL,"
        "  name TEXT NOT NULL,"
        "  material_id TEXT,"
        // material_id PUEDE ser NULL: los clips de texto y las capas de
        // ajuste no tienen medio (antes era NOT NULL y guardar un
        // proyecto con clips de texto fallaba con "NOT NULL constraint
        // failed: clips.material_id").
        "  start_us INTEGER NOT NULL,"
        "  duration_us INTEGER NOT NULL)",
        "CREATE INDEX IF NOT EXISTS idx_clips_project "
        "  ON clips(project_id)",
        "CREATE TABLE IF NOT EXISTS settings ("
        "  key TEXT PRIMARY KEY,"
        "  value TEXT NOT NULL)",
        "CREATE TABLE IF NOT EXISTS recent ("
        "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  path TEXT UNIQUE NOT NULL,"
        "  last_opened INTEGER NOT NULL)",
    };
    QSqlQuery q(m_db);
    for (const char* sql : kStatements) {
        if (!q.exec(sql)) {
            m_lastError = q.lastError().text();
            return false;
        }
    }
    return true;
}

int Database::saveProject(const Project& project, int projectId) {
    if (!m_db.isOpen()) {
        m_lastError = "Base de datos no abierta";
        return -1;
    }
    const QString payload = QString::fromUtf8(
        QJsonDocument(project.toJson()).toJson(QJsonDocument::Compact));
    const qint64 now = QDateTime::currentMSecsSinceEpoch();

    if (!m_db.transaction()) {
        m_lastError = m_db.lastError().text();
        return -1;
    }
    int id = projectId;
    QSqlQuery q(m_db);
    if (id >= 0) {
        q.prepare(
            "UPDATE projects SET name=:name, format=:format, "
            "version=:version, updated_at=:updated, payload=:payload "
            "WHERE id=:id");
        q.bindValue(":id", id);
    } else {
        q.prepare(
            "INSERT INTO projects (name, format, version, updated_at, "
            "payload) VALUES (:name, :format, :version, :updated, :payload)");
    }
    q.bindValue(":name", project.name);
    q.bindValue(":format", project.format);
    q.bindValue(":version", project.version);
    q.bindValue(":updated", now);
    q.bindValue(":payload", payload);
    if (!q.exec()) {
        m_lastError = q.lastError().text();
        m_db.rollback();
        return -1;
    }
    if (id < 0) id = q.lastInsertId().toInt();
    if (!rebuildClipIndex(id, project)) {
        m_db.rollback();
        return -1;
    }
    if (!m_db.commit()) {
        m_lastError = m_db.lastError().text();
        return -1;
    }
    return id;
}

bool Database::rebuildClipIndex(int projectId, const Project& project) {
    QSqlQuery del(m_db);
    del.prepare("DELETE FROM clips WHERE project_id=:pid");
    del.bindValue(":pid", projectId);
    if (!del.exec()) {
        m_lastError = del.lastError().text();
        return false;
    }
    QSqlQuery ins(m_db);
    ins.prepare(
        "INSERT INTO clips (project_id, clip_id, track_index, track_kind, "
        "type, name, material_id, start_us, duration_us) "
        "VALUES (:pid, :cid, :ti, :tk, :type, :name, :mid, :start, :dur)");
    for (int ti = 0; ti < project.tracks.size(); ++ti) {
        const Track& t = project.tracks[ti];
        for (const Clip& c : t.clips) {
            ins.bindValue(":pid", projectId);
            ins.bindValue(":cid", c.id);
            ins.bindValue(":ti", ti);
            ins.bindValue(":tk", t.kind);
            ins.bindValue(":type", c.type);
            ins.bindValue(":name", c.name);
            ins.bindValue(":mid", c.materialId);
            ins.bindValue(":start", static_cast<qlonglong>(c.startUs));
            ins.bindValue(":dur", static_cast<qlonglong>(c.durationUs));
            if (!ins.exec()) {
                m_lastError = ins.lastError().text();
                return false;
            }
        }
    }
    return true;
}

Project Database::loadProject(int projectId, bool* ok) {
    if (!m_db.isOpen()) {
        if (ok) *ok = false;
        return Project::empty();
    }
    QSqlQuery q(m_db);
    q.prepare("SELECT payload FROM projects WHERE id=:id");
    q.bindValue(":id", projectId);
    if (!q.exec() || !q.next()) {
        m_lastError = q.lastError().text();
        if (ok) *ok = false;
        return Project::empty();
    }
    const QJsonDocument doc =
        QJsonDocument::fromJson(q.value(0).toString().toUtf8());
    if (!doc.isObject()) {
        if (ok) *ok = false;
        return Project::empty();
    }
    if (ok) *ok = true;
    return Project::fromJson(doc.object());
}

QVector<Database::ProjectRow> Database::listProjects() const {
    QVector<ProjectRow> rows;
    if (!m_db.isOpen()) return rows;
    QSqlQuery q(m_db);
    if (!q.exec("SELECT id, name, format, version, updated_at FROM "
                "projects ORDER BY updated_at DESC"))
        return rows;
    while (q.next()) {
        ProjectRow r;
        r.id = q.value(0).toInt();
        r.name = q.value(1).toString();
        r.format = q.value(2).toString();
        r.version = q.value(3).toInt();
        r.updatedAt = q.value(4).toLongLong();
        rows.append(r);
    }
    return rows;
}

bool Database::deleteProject(int projectId) {
    if (!m_db.isOpen()) return false;
    QSqlQuery q(m_db);
    q.prepare("DELETE FROM projects WHERE id=:id");
    q.bindValue(":id", projectId);
    if (!q.exec()) {
        m_lastError = q.lastError().text();
        return false;
    }
    return q.numRowsAffected() > 0;
}

bool Database::setSetting(const QString& key, const QString& value) {
    if (!m_db.isOpen()) return false;
    QSqlQuery q(m_db);
    q.prepare(
        "INSERT INTO settings (key, value) VALUES (:key, :value) "
        "ON CONFLICT(key) DO UPDATE SET value=excluded.value");
    q.bindValue(":key", key);
    q.bindValue(":value", value);
    if (!q.exec()) {
        m_lastError = q.lastError().text();
        return false;
    }
    return true;
}

QString Database::getSetting(const QString& key,
                             const QString& defaultValue) const {
    if (!m_db.isOpen()) return defaultValue;
    QSqlQuery q(m_db);
    q.prepare("SELECT value FROM settings WHERE key=:key");
    q.bindValue(":key", key);
    if (!q.exec() || !q.next()) return defaultValue;
    return q.value(0).toString();
}

bool Database::addRecent(const QString& path) {
    if (!m_db.isOpen()) return false;
    // Borrar y reinsertar (en vez de UPDATE): así un reciente reabierto
    // consigue un id nuevo y sube arriba aunque caiga en el mismo
    // milisegundo que el anterior (last_opened empataría y el orden
    // por id lo dejaría abajo).
    QSqlQuery del(m_db);
    del.prepare("DELETE FROM recent WHERE path=:path");
    del.bindValue(":path", path);
    if (!del.exec()) {
        m_lastError = del.lastError().text();
        return false;
    }
    QSqlQuery q(m_db);
    q.prepare("INSERT INTO recent (path, last_opened) VALUES (:path, :when)");
    q.bindValue(":path", path);
    q.bindValue(":when", QDateTime::currentMSecsSinceEpoch());
    if (!q.exec()) {
        m_lastError = q.lastError().text();
        return false;
    }
    return true;
}

QStringList Database::recentPaths(int limit) const {
    QStringList paths;
    if (!m_db.isOpen()) return paths;
    QSqlQuery q(m_db);
    // Desempate por id: dos recientes añadidos en el mismo milisegundo
    // empatan en last_opened y el orden sería arbitrario.
    q.prepare("SELECT path FROM recent ORDER BY last_opened DESC, id DESC LIMIT :n");
    q.bindValue(":n", limit);
    if (!q.exec()) return paths;
    while (q.next()) paths.append(q.value(0).toString());
    return paths;
}

bool Database::clearRecent() {
    if (!m_db.isOpen()) return false;
    QSqlQuery q(m_db);
    if (!q.exec("DELETE FROM recent")) {
        m_lastError = q.lastError().text();
        return false;
    }
    return true;
}
