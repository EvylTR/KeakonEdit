// Test del modelo de datos v2: Keyframes, Color (Lumetri) y —si hay Qt—
// Project v2, Templates, Autosave y Database (SQLite).
//
// Compilar la parte pura (sin Qt):
//   g++ -std=c++20 -I src src/Keyframes.cpp src/Color.cpp tests/model_test.cpp -o model_test
// Compilar con Qt (la parte de Project/Templates/Autosave/Database):
//   g++ -std=c++20 -I src $(pkg-config --cflags Qt6Core Qt6Sql) src/Keyframes.cpp src/Color.cpp src/Project.cpp src/Templates.cpp src/Autosave.cpp src/Database.cpp tests/model_test.cpp -o model_test $(pkg-config --libs Qt6Core Qt6Sql)
// Ejecutar: ./model_test
#include <cmath>
#include <cstdio>
#include <string>

#include "Color.h"
#include "Keyframes.h"

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    if (!ok) {
        ++failures;
        std::printf("FALLO: %s\n", what);
    }
}

bool near(double a, double b, double eps = 1e-6) {
    return std::fabs(a - b) <= eps;
}

void testKeyframes() {
    using namespace keakon;
    KeyframeTrack t;
    t.addKeyframe(Keyframe{0, 0.0, BezierEasing::linear()});
    t.addKeyframe(Keyframe{1'000'000, 1.0, BezierEasing::linear()});
    check(near(t.interpolate(500'000), 0.5), "keyframes lineal punto medio");
    check(near(t.interpolate(0), 0.0), "keyframes en el primer keyframe");
    check(near(t.interpolate(1'000'000), 1.0),
          "keyframes en el último keyframe");
    check(near(t.interpolate(-100), 0.0), "keyframes antes del primero");
    check(near(t.interpolate(2'000'000), 1.0),
          "keyframes después del último");
    // Reemplazo en el mismo instante.
    t.addKeyframe(Keyframe{500'000, 0.25, BezierEasing::linear()});
    check(t.size() == 3, "keyframes reemplazo no duplica");
    check(near(t.interpolate(500'000), 0.25), "keyframes valor reemplazado");

    // Ease-in-out es simétrico: en t=0.5 el progreso es 0.5.
    KeyframeTrack e;
    e.addKeyframe(Keyframe{0, 0.0, BezierEasing::easeInOut()});
    e.addKeyframe(Keyframe{1'000'000, 10.0, BezierEasing::linear()});
    check(near(e.interpolate(500'000), 5.0, 1e-3),
          "keyframes ease-in-out simétrico");
    // Ease-in: al principio avanza más lento que el lineal.
    KeyframeTrack ei;
    ei.addKeyframe(Keyframe{0, 0.0, BezierEasing::easeIn()});
    ei.addKeyframe(Keyframe{1'000'000, 1.0, BezierEasing::linear()});
    check(ei.interpolate(250'000) < 0.25, "keyframes ease-in lento al inicio");
    check(ei.interpolate(750'000) < 0.75, "keyframes ease-in bajo lineal");
    // Un solo keyframe = constante.
    KeyframeTrack one;
    one.addKeyframe(Keyframe{100, 7.5, BezierEasing::linear()});
    check(near(one.interpolate(999'999), 7.5), "keyframes único constante");
    check(one.removeKeyframe(100) && one.empty(), "keyframes borrar");

    // Rampa de velocidad lineal 2x: 1 s de timeline = 2 s de origen.
    SpeedRamp r = SpeedRamp::linear(2.0);
    check(near(r.factorAt(0), 2.0), "rampa lineal factor 2x");
    check(r.mapTimelineToSource(1'000'000) == 2'000'000,
          "rampa lineal mapeo 1s -> 2s");
    check(r.mapTimelineToSource(500'000) == 1'000'000,
          "rampa lineal mapeo 0.5s -> 1s");
    // Ida y vuelta.
    const int64_t back = r.mapSourceToTimeline(2'000'000);
    check(back >= 999'000 && back <= 1'001'000,
          "rampa lineal mapeo inverso");
    // Factores fuera de rango se limitan a 0.25x–4x.
    SpeedRamp fast = SpeedRamp::linear(10.0);
    check(near(fast.factorAt(0), 4.0), "rampa limita a 4x");
    SpeedRamp slow = SpeedRamp::linear(0.1);
    check(near(slow.factorAt(0), 0.25), "rampa limita a 0.25x");
    // Rampa suave: monótona y con el factor inicial/final correctos.
    SpeedRamp s = SpeedRamp::smooth(0.5, 2.0, 4'000'000);
    check(near(s.factorAt(0), 0.5), "rampa suave factor inicial");
    check(near(s.factorAt(4'000'000), 2.0), "rampa suave factor final");
    check(s.mapTimelineToSource(4'000'000) > 4'000'000 &&
              s.mapTimelineToSource(4'000'000) < 8'000'000,
          "rampa suave integral entre extremos");
    std::printf("keyframes OK\n");
}

void testColor() {
    using namespace keakon;
    Lumetri identity;
    check(identity.isIdentity(), "lumetri identidad detectada");
    check(identity.toFfmpegFilters().empty(),
          "lumetri identidad sin filtros FFmpeg");

    Lumetri l;
    l.exposure = 1.0;
    l.saturation = 20.0;
    check(!l.isIdentity(), "lumetri con ajustes no es identidad");
    const std::string ff = l.toFfmpegFilters();
    check(!ff.empty(), "lumetri genera cadena FFmpeg no vacía");
    check(ff.find("eq=") != std::string::npos,
          "lumetri FFmpeg incluye eq");
    check(ff.find("brightness=0.2") != std::string::npos,
          "lumetri FFmpeg exposure 1 EV -> brightness 0.2");

    Lumetri lut;
    lut.creativeLutPath = "looks/cine.cube";
    lut.creativeIntensity = 150.0;
    const std::string ffLut = lut.toFfmpegFilters();
    check(ffLut.find("lut3d=file='looks/cine.cube'") != std::string::npos,
          "lumetri FFmpeg incluye lut3d creativa");

    Lumetri vig;
    vig.vignette.amount = 60.0;
    check(vig.toFfmpegFilters().find("vignette=") != std::string::npos,
          "lumetri FFmpeg incluye viñeta");

    Lumetri temp;
    temp.temperature = 50.0;
    check(temp.toFfmpegFilters().find("colorbalance=") != std::string::npos,
          "lumetri FFmpeg temperatura usa colorbalance");

    Lumetri curves;
    curves.curves.master = {{0.0, 0.0}, {0.5, 0.6}, {1.0, 1.0}};
    check(curves.toFfmpegFilters().find("curves=") != std::string::npos,
          "lumetri FFmpeg incluye curvas");

    const ShaderUniforms u = l.toShaderUniforms();
    check(near(u.floats.at("u_exposure"), 1.0),
          "lumetri uniforms llevan exposure");
    check(near(u.floats.at("u_saturation"), 20.0),
          "lumetri uniforms llevan saturation");

    // Procesado en float: +1 EV duplica el valor (0.25 -> 0.5).
    float r = 0.25f, g = 0.25f, b = 0.25f;
    Lumetri exp;
    exp.exposure = 1.0;
    exp.applyBasicToPixel(r, g, b);
    check(std::fabs(r - 0.5f) < 1e-5f, "lumetri float +1 EV duplica");
    std::printf("color OK\n");
}

}  // namespace

#if __has_include(<QJsonObject>)
#define KEAKON_TEST_QT 1
#include <QDir>
#include <QJsonDocument>
#include <QTemporaryDir>

#include "Autosave.h"
#include "Database.h"
#include "Project.h"
#include "Templates.h"

namespace {

void testProject() {
    Project p = Project::empty();
    p.name = "Prueba v2";
    p.format = "16:9";

    Material m;
    m.kind = "video";
    m.source = "/videos/clip.mp4";
    m.name = "Clip";
    m.durationUs = 10'000'000;
    m.width = 1920;
    m.height = 1080;
    m.fps = 30.0;
    const QString matId = p.addMaterial(m);
    check(!matId.isEmpty(), "project material con id");

    Clip c;
    c.id = "clip_1";
    c.materialId = matId;
    c.type = "video";
    c.name = "Clip 1";
    c.startUs = 0;
    c.durationUs = 5'000'000;
    c.inUs = 1'000'000;
    c.outUs = 6'000'000;
    c.lumetri.exposure = 0.5;
    c.keyframes["opacity"].addKeyframe(
        keakon::Keyframe{0, 0.0, keakon::BezierEasing::linear()});
    c.keyframes["opacity"].addKeyframe(
        keakon::Keyframe{1'000'000, 1.0, keakon::BezierEasing::linear()});
    p.tracks[2].clips.append(c);
    check(p.durationUs() == 5'000'000, "project duración en microsegundos");
    check(near(p.duration(), 5.0), "project duración en segundos (compat)");

    // Round-trip JSON v2: conserva materiales, clips y tiempos en µs.
    const QJsonObject json = p.toJson();
    check(json["version"].toInt() == 2, "project JSON version 2");
    check(json["app"].toString() == "KeakonEdit", "project JSON app");
    const Project p2 = Project::fromJson(json);
    check(p2.materials.size() == 1, "project round-trip materiales");
    check(p2.materials[0].source == "/videos/clip.mp4",
          "project round-trip material source");
    check(p2.tracks[2].clips.size() == 1, "project round-trip clips");
    const Clip& c2 = p2.tracks[2].clips[0];
    check(c2.startUs == 0 && c2.durationUs == 5'000'000 &&
              c2.inUs == 1'000'000 && c2.outUs == 6'000'000,
          "project round-trip tiempos en microsegundos");
    check(near(c2.lumetri.exposure, 0.5), "project round-trip lumetri");
    check(c2.keyframes.contains("opacity") &&
              c2.keyframes.value("opacity").size() == 2,
          "project round-trip keyframes");

    // Split: corta a los 2 s.
    Project ps = p2;
    check(ps.splitClip(2, 0, 2'000'000), "project split aceptado");
    check(ps.tracks[2].clips.size() == 2, "project split crea dos clips");
    check(ps.tracks[2].clips[0].durationUs == 2'000'000,
          "project split izquierda 2s");
    check(ps.tracks[2].clips[1].startUs == 2'000'000 &&
              ps.tracks[2].clips[1].durationUs == 3'000'000,
          "project split derecha 3s");
    check(ps.tracks[2].clips[1].inUs == 3'000'000,
          "project split derecha inUs desplazado");
    check(!ps.splitClip(2, 0, 99'000'000), "project split fuera rechaza");

    // Duplicate: copia justo después del original.
    Project pd = p2;
    check(pd.duplicateClip(2, 0), "project duplicate aceptado");
    check(pd.tracks[2].clips.size() == 2, "project duplicate crea copia");
    check(pd.tracks[2].clips[1].startUs == 5'000'000,
          "project duplicate empieza al final del original");
    check(pd.tracks[2].clips[1].id != "clip_1",
          "project duplicate con id nuevo");
    check(pd.removeClip(2, 1) && pd.tracks[2].clips.size() == 1,
          "project removeClip");
    check(pd.moveClip(2, 0, 1, 1'000'000) &&
              pd.tracks[1].clips.size() == 1 &&
              pd.tracks[1].clips[0].startUs == 1'000'000,
          "project moveClip entre pistas");

    // Compatibilidad v1: segundos double + source por clip.
    const QByteArray v1 =
        R"({"app":"KeakonEdit","version":1,"name":"Viejo","format":"9:16","tracks":[{"kind":"Video","clips":[{"id":"c1","name":"A","type":"video","source":"/v/a.mp4","start":1.5,"duration":2.5,"filterId":"cine","effectId":"none","transitionId":"none","speed":1.0}]},{"kind":"Texto","clips":[{"id":"c2","name":"T","type":"text","source":"Hola","start":0.0,"duration":2.0}]}]})";
    const Project pv1 = Project::fromJson(
        QJsonDocument::fromJson(v1).object());
    check(pv1.tracks[0].clips[0].startUs == 1'500'000 &&
              pv1.tracks[0].clips[0].durationUs == 2'500'000,
          "project v1 segundos convertidos a microsegundos");
    check(pv1.materials.size() == 1 &&
              pv1.materials[0].source == "/v/a.mp4",
          "project v1 source convertido a material");
    check(pv1.tracks[1].clips[0].textContent == "Hola",
          "project v1 texto en textContent");

    // Capa de ajuste.
    keakon::Lumetri look;
    look.saturation = 10.0;
    const Clip adj = Clip::adjustmentLayer("Look", 0, 5'000'000, look);
    check(adj.isAdjustmentLayer() && adj.materialId.isEmpty(),
          "project capa de ajuste sin material");

    // Secuencia anidada como material.
    Project inner = Project::empty();
    inner.name = "Intro";
    Project pSeq = Project::empty();
    const QString seqId = pSeq.addNestedSequence("Intro", inner);
    check(pSeq.findSequence(seqId) != nullptr,
          "project secuencia anidada registrada");
    check(pSeq.findMaterial(pSeq.materials[0].id)->kind == "sequence",
          "project secuencia como material kind sequence");
    std::printf("project OK\n");
}

void testTemplates() {
    check(templates().size() == 2, "templates hay dos");
    const Project tik = Project::fromTemplate("tiktok-9x16");
    check(tik.format == "9:16", "template tiktok formato 9:16");
    check(tik.durationUs() == 30'000'000, "template tiktok dura 30 s");
    // Intro 2 s y final 3 s en la pista de texto.
    const Clip& intro = tik.tracks[1].clips[0];
    check(intro.durationUs == 2'000'000 && intro.startUs == 0,
          "template tiktok intro 2 s");
    const Clip& outro = tik.tracks[1].clips[1];
    check(outro.durationUs == 3'000'000 && outro.startUs == 27'000'000,
          "template tiktok final 3 s");
    // Capa de ajuste en la primera pista.
    check(!tik.tracks[0].clips.isEmpty() &&
              tik.tracks[0].clips[0].isAdjustmentLayer(),
          "template tiktok capa de ajuste");
    const Project yt = Project::fromTemplate("youtube-gaming-16x9");
    check(yt.format == "16:9" && yt.durationUs() == 60'000'000,
          "template youtube 16:9 y 60 s");
    check(Project::fromTemplate("no-existe").tracks.size() == 5,
          "template desconocido devuelve proyecto vacío");
    std::printf("templates OK\n");
}

void testAutosave() {
    // Pila de snapshots: deshacer/rehacer con límite.
    SnapshotStack st(3);
    st.push("{\"v\":1}");
    st.push("{\"v\":2}");
    st.push("{\"v\":3}");
    check(st.canUndo() && !st.canRedo(), "autosave pila undo/redo inicial");
    check(st.undo() == "{\"v\":2}", "autosave undo vuelve al 2");
    check(st.redo() == "{\"v\":3}", "autosave redo vuelve al 3");
    st.push("{\"v\":4}");  // descarta el más viejo (límite 3)
    check(st.size() == 3 && st.current() == "{\"v\":4}",
          "autosave pila respeta límite 50/3");

    // Autosave en disco: escribe .autosave.keakon y versiones.
    QTemporaryDir tmp;
    check(tmp.isValid(), "autosave dir temporal válido");
    const QString path = tmp.filePath("prueba.keakon");
    AutosaveManager am(path);
    Project p = Project::fromTemplate("tiktok-9x16");
    check(am.saveAutosave(p), "autosave guarda");
    check(am.hasAutosave(), "autosave existe");
    check(am.versionFiles().size() == 1, "autosave una versión");
    bool ok = false;
    const Project restored = am.restoreLatest(&ok);
    check(ok && restored.name == "TikTok 9:16",
          "autosave restaura la última versión");
    check(am.pruneVersions(), "autosave poda versiones");
    std::printf("autosave OK\n");
}

void testDatabase() {
    QTemporaryDir tmp;
    check(tmp.isValid(), "database dir temporal válido");
    Database db(tmp.filePath("keakonedit.db"));
    check(db.open(), "database abre y crea esquema");
    Project p = Project::fromTemplate("tiktok-9x16");
    const int id = db.saveProject(p);
    check(id > 0, "database guarda proyecto con id");
    bool ok = false;
    const Project loaded = db.loadProject(id, &ok);
    check(ok && loaded.name == "TikTok 9:16" &&
              loaded.durationUs() == 30'000'000,
          "database carga proyecto con duración en µs");
    check(db.listProjects().size() == 1, "database lista un proyecto");
    // Actualización del mismo id.
    Project p2 = loaded;
    p2.name = "TikTok editado";
    check(db.saveProject(p2, id) == id, "database actualiza por id");
    check(db.loadProject(id, &ok).name == "TikTok editado",
          "database lee la actualización");
    // Ajustes y recientes.
    check(db.setSetting("theme", "dark") &&
              db.getSetting("theme") == "dark",
          "database settings guarda y lee");
    check(db.getSetting("no-existe", "x") == "x",
          "database settings valor por defecto");
    check(db.addRecent("/proyectos/a.keakon") &&
              db.addRecent("/proyectos/b.keakon"),
          "database recientes añade");
    const QStringList recents = db.recentPaths();
    check(recents.size() == 2 && recents[0] == "/proyectos/b.keakon",
          "database recientes más reciente primero");
    check(db.addRecent("/proyectos/a.keakon") &&
              db.recentPaths()[0] == "/proyectos/a.keakon",
          "database recientes reabrir sube arriba");
    check(db.deleteProject(id) && db.listProjects().isEmpty(),
          "database borra proyecto");
    const Project gone = db.loadProject(id, &ok);
    check(!ok, "database cargar borrado falla");
    std::printf("database OK\n");
}

}  // namespace
#endif  // KEAKON_TEST_QT

int main() {
    testKeyframes();
    testColor();
#ifdef KEAKON_TEST_QT
    testProject();
    testTemplates();
    testAutosave();
    testDatabase();
#else
    std::printf("(sin Qt en este entorno: pruebas de Project/Templates/"
                "Autosave/Database omitidas)\n");
#endif
    if (failures == 0) {
        std::printf("model_test OK: todas las comprobaciones pasaron\n");
        return 0;
    }
    std::printf("model_test FALLO: %d comprobaciones fallaron\n", failures);
    return 1;
}
