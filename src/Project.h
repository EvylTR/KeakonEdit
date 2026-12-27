// KeakonEdit — modelo de proyecto v2 (.keakon JSON + SQLite local).
//
// Autor: Deybi Diaz.
// FORMATO v2: todos los tiempos son microsegundos (int64) para evitar
// errores de coma flotante. El proyecto guarda un pool de materiales por
// id y pistas con clips que referencian esos materiales. Los archivos de
// medios no se copian, solo se referencian por ruta. Edición no destructiva.
//
// PERSISTENCIA — dos formatos, con roles distintos:
//   * SQLite (src/Database.h): almacenamiento local principal. Tablas
//     projects / clips / settings / recent. `Database::saveProject()`
//     guarda el proyecto completo (JSON v2 en projects.payload + índice
//     de clips en la tabla clips) y `loadProject()` lo reconstruye.
//   * .keakon JSON (este archivo): formato de intercambio — exportar /
//     importar proyectos para compartirlos o respaldarlos. `save()` /
//     `load()` leen y escriben solo este formato.
//
// COMPATIBILIDAD v1: `fromJson()` acepta proyectos v1 (version 1 o sin
// version): tiempos en segundos (double) que se convierten a microsegundos
// y el campo `source` de cada clip, que se convierte en un Material del
// pool. Al guardar, siempre se escribe v2.
//
// NOTA: `duration()` sigue devolviendo segundos (double) por compatibilidad
// con la GUI existente; `durationUs()` es la versión en microsegundos.
#pragma once

#include <QJsonObject>
#include <QMap>
#include <QString>
#include <QVector>
#include <QtGlobal>
#include <memory>

#include "Color.h"
#include "Keyframes.h"

struct Material {
    QString id;      // único en el proyecto, p. ej. "mat_a1b2c3"
    QString kind;    // "video" | "audio" | "text" | "image" | "sticker" | "sequence"
    QString source;  // ruta al archivo; para kind "sequence", id de la NestedSequence
    QString name;
    qint64 durationUs = 0;
    int width = 0;
    int height = 0;
    double fps = 0.0;
};

struct ChromaKey {
    bool enabled = false;
    QString color = "#00ff00";
    double tolerance = 0.0;   // 0..100
    double smoothness = 0.0;  // 0..100
};

struct Mask {
    QString shape = "none";  // "none" | "rect" | "circle" | "ellipse"
    double feather = 0.0;    // 0..100
    bool invert = false;
};

// Secuencia anidada: un proyecto completo embebido que se usa como un
// material más (kind "sequence"). El clip que la usa referencia el
// Material con kind "sequence" y source = id de la secuencia.
struct NestedSequence {
    QString id;
    QString name;
    std::shared_ptr<struct Project> project;  // proyecto embebido
};

struct Clip {
    QString id;
    QString materialId;  // id en el pool de materiales; vacío para texto/ajuste
    QString name;
    QString type;  // "video" | "audio" | "text" | "image" | "sticker" | "adjustment"
    qint64 startUs = 0;     // inicio en la línea de tiempo
    qint64 durationUs = 0;  // duración en la línea de tiempo
    qint64 inUs = 0;        // punto de entrada dentro del material
    qint64 outUs = 0;       // punto de salida dentro del material (0 = hasta el final)
    QString filterId = "original";
    QString effectId = "none";
    QString transitionId = "none";
    double speed = 1.0;
    double opacity = 1.0;  // 0..1
    double volume = 1.0;   // 0..1
    qint64 fadeInUs = 0;
    qint64 fadeOutUs = 0;
    bool reverse = false;
    bool freeze = false;  // fotograma congelado
    ChromaKey chromaKey;
    keakon::Lumetri lumetri;
    // Keyframes por propiedad ("opacity", "scale", "volume", "lumetri.*"...).
    // Los tiempos de los keyframes son locales al clip, en microsegundos.
    QMap<QString, keakon::KeyframeTrack> keyframes;
    Mask mask;
    QString textContent;   // solo clips de texto
    QString textStyleId;   // id del catálogo de estilos de texto

    // Crea una capa de ajuste: tipo "adjustment", sin material, que aplica
    // su Lumetri a todo lo que hay debajo en la línea de tiempo.
    static Clip adjustmentLayer(const QString& name, qint64 startUs,
                                qint64 durationUs,
                                const keakon::Lumetri& lumetri);
    bool isAdjustmentLayer() const { return type == "adjustment"; }
};

struct Track {
    QString kind;  // "Texto" | "Overlay" | "Video" | "Voz / Audio" | "Música" | "Ajuste"
    QVector<Clip> clips;
};

struct Project {
    static constexpr int kCurrentVersion = 2;

    QString name = "Sin título";
    QString format = "9:16";  // "9:16" | "16:9" | "1:1" | "4:5"
    int version = kCurrentVersion;
    QString app = "KeakonEdit";
    QVector<Material> materials;             // pool por id
    QVector<Track> tracks;
    QVector<NestedSequence> sequences;       // secuencias anidadas

    static Project empty();  // 5 pistas vacías, como el editor web
    static Project fromTemplate(const QString& id);  // en Templates.cpp

    double duration() const;   // segundos (compatibilidad con la GUI v1)
    qint64 durationUs() const; // microsegundos

    // --- Materiales y secuencias ---
    QString addMaterial(const Material& m);  // genera id si viene vacío
    const Material* findMaterial(const QString& id) const;
    Material* findMaterial(const QString& id);
    // Embebe un proyecto como secuencia anidada y crea su Material
    // (kind "sequence"). Devuelve el id de la secuencia.
    QString addNestedSequence(const QString& name, const Project& embedded);
    const NestedSequence* findSequence(const QString& id) const;

    // --- Edición de clips (devuelven false si los índices son inválidos
    // o el punto de corte no cae dentro del clip) ---
    bool splitClip(int trackIndex, int clipIndex, qint64 us);
    bool duplicateClip(int trackIndex, int clipIndex);
    bool removeClip(int trackIndex, int clipIndex);
    bool moveClip(int fromTrack, int clipIndex, int toTrack, qint64 newStartUs);
    // Busca el clip que contiene el instante `us` en la pista dada.
    int clipIndexAt(int trackIndex, qint64 us) const;

    // --- JSON v2 (formato .keakon de intercambio) ---
    QJsonObject toJson() const;
    static Project fromJson(const QJsonObject& obj);  // lee v1 y v2

    // .keakon JSON: exportar / importar. El guardado local usa SQLite
    // (Database::saveProject). Ver el comentario del encabezado.
    bool save(const QString& path) const;  // exportar a .keakon
    static Project load(const QString& path, bool* ok);  // importar .keakon
};
