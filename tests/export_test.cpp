// Test del exportador: verifica que Exporter construye un filtergraph
// no vacío para un proyecto de ejemplo y que el mapeo xfade existe para
// las 15 transiciones. No ejecuta FFmpeg: solo construye el grafo.
// Compilar (con Qt): ver CMakeLists.txt (ctest: export).
// Ejecutar: ./export_test
#include <cassert>
#include <cstdio>
#include <string>

#include "Catalog.h"
#include "Exporter.h"
#include "Project.h"

namespace {

// Proyecto de ejemplo v2: dos clips de video con transición, un texto y
// una música. Las rutas no tienen que existir: el grafo solo se construye,
// no se ejecuta FFmpeg.
Project exampleProject() {
    Project p = Project::empty();
    p.name = "Prueba";
    p.format = "9:16";

    Material video1;
    video1.kind = "video";
    video1.source = "C:/Videos/clip1.mp4";
    video1.name = "clip1";
    video1.durationUs = 10'000'000;
    const QString mat1 = p.addMaterial(video1);

    Material video2;
    video2.kind = "video";
    video2.source = "C:/Videos/clip2.mp4";
    video2.name = "clip2";
    video2.durationUs = 10'000'000;
    const QString mat2 = p.addMaterial(video2);

    Material music;
    music.kind = "audio";
    music.source = "C:/Musica/fondo.mp3";
    music.name = "fondo";
    music.durationUs = 20'000'000;
    const QString matMusic = p.addMaterial(music);

    Clip c1;
    c1.id = "clip-1";
    c1.materialId = mat1;
    c1.name = "clip1";
    c1.type = "video";
    c1.startUs = 0;
    c1.durationUs = 5'000'000;
    c1.inUs = 0;
    c1.outUs = 5'000'000;
    c1.filterId = "cine";
    c1.effectId = "blur";
    p.tracks[2].clips.append(c1);  // pista Video

    Clip c2;
    c2.id = "clip-2";
    c2.materialId = mat2;
    c2.name = "clip2";
    c2.type = "video";
    c2.startUs = 5'000'000;
    c2.durationUs = 5'000'000;
    c2.inUs = 0;
    c2.outUs = 5'000'000;
    c2.transitionId = "fade";
    p.tracks[2].clips.append(c2);

    Clip text;
    text.id = "clip-t1";
    text.name = "Título";
    text.type = "text";
    text.textContent = "Hola mundo";
    text.textStyleId = "neon";
    text.startUs = 0;
    text.durationUs = 3'000'000;
    p.tracks[0].clips.append(text);  // pista Texto

    Clip song;
    song.id = "clip-m1";
    song.materialId = matMusic;
    song.name = "fondo";
    song.type = "audio";
    song.startUs = 0;
    song.durationUs = 10'000'000;
    song.inUs = 0;
    song.outUs = 10'000'000;
    p.tracks[4].clips.append(song);  // pista Música

    return p;
}

}  // namespace

int main() {
    // 1) El filtergraph no es vacío y contiene las piezas del proyecto.
    ExportJob job;
    job.project = exampleProject();
    job.outputPath = "C:/Videos/salida.mp4";
    job.resolution = "1080p";
    job.bitrate = "10M";
    const QString graph = ExportQueue::buildFilterGraph(job);
    assert(!graph.isEmpty());
    assert(graph.contains("scale=1080:1920"));       // formato 9:16, 1080p
    assert(graph.contains("eq=brightness=0"));       // filtro Cine
    assert(graph.contains("gblur=sigma=8"));         // efecto blur
    assert(graph.contains("xfade=transition=fade")); // transición entre clips
    assert(graph.contains("drawtext"));              // texto encima
    assert(graph.contains("loudnorm"));              // normalización de audio
    assert(graph.contains("[vout]") && graph.contains("[aout]"));

    // 2) Resoluciones por formato.
    assert(ExportQueue::resolutionFor("9:16", "1080p") == QSize(1080, 1920));
    assert(ExportQueue::resolutionFor("16:9", "720p") == QSize(1280, 720));
    assert(ExportQueue::resolutionFor("1:1", "1080p") == QSize(1080, 1080));
    assert(ExportQueue::resolutionFor("4:5", "720p") == QSize(720, 900));

    // 3) Las 15 transiciones tienen mapeo xfade (salvo "none" = corte).
    const auto& transitions = keakon::transitions();
    assert(transitions.size() == 15);
    for (const auto& t : transitions) {
        if (t.id == "none") {
            assert(t.xfade.empty());
        } else {
            assert(!t.xfade.empty());
        }
        assert(keakon::findTransition(t.id) != nullptr);
    }
    // El mapeo concreto que usa la exportación.
    assert(std::string(keakon::findTransition("fade")->xfade) == "fade");
    assert(std::string(keakon::findTransition("dissolve")->xfade) == "dissolve");
    assert(std::string(keakon::findTransition("wipe")->xfade) == "wipeleft");

    // 4) Los argumentos de FFmpeg llevan el grafo, los mapas y la salida.
    const QStringList args = ExportQueue::buildArguments(job, "libx264");
    assert(args.contains("-filter_complex"));
    assert(args.contains("[vout]"));
    assert(args.contains("libx264"));
    assert(args.last() == "C:/Videos/salida.mp4");

    // 5) Sin video no hay grafo (proyecto vacío).
    ExportJob emptyJob;
    emptyJob.project = Project::empty();
    emptyJob.outputPath = "C:/Videos/vacio.mp4";
    assert(ExportQueue::buildFilterGraph(emptyJob).isEmpty());
    assert(ExportQueue().enqueue(emptyJob) == -1);

    std::printf("KeakonEdit export_test OK: filtergraph, xfade x15, "
                "resoluciones y argumentos\n");
    return 0;
}
