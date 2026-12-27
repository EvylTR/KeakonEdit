// Test del mezclador de audio: cadena FFmpeg por pista, keyframes de
// volumen, ducking y normalización loudnorm. No ejecuta FFmpeg.
// Compilar (con Qt Core): ver CMakeLists.txt (ctest: audio).
// Ejecutar: ./audio_test
#include <cassert>
#include <cstdio>

#include "AudioMixer.h"
#include "Project.h"

namespace {

Project exampleProject() {
    Project p = Project::empty();
    Material voice;
    voice.kind = "audio";
    voice.source = "C:/Audio/voz.mp3";
    voice.name = "voz";
    voice.durationUs = 10'000'000;
    const QString matVoice = p.addMaterial(voice);
    Material music;
    music.kind = "audio";
    music.source = "C:/Audio/musica.mp3";
    music.name = "musica";
    music.durationUs = 10'000'000;
    const QString matMusic = p.addMaterial(music);

    Clip v;
    v.id = "clip-v";
    v.materialId = matVoice;
    v.name = "voz";
    v.type = "audio";
    v.startUs = 0;
    v.durationUs = 5'000'000;
    p.tracks[3].clips.append(v);  // Voz / Audio

    Clip m;
    m.id = "clip-m";
    m.materialId = matMusic;
    m.name = "musica";
    m.type = "audio";
    m.startUs = 0;
    m.durationUs = 5'000'000;
    p.tracks[4].clips.append(m);  // Música
    return p;
}

bool near(double a, double b, double eps = 1e-9) {
    const double d = a - b;
    return d >= -eps && d <= eps;
}

}  // namespace

int main() {
    AudioMixer mixer;

    // 1) Volumen por pista y keyframes interpolados.
    mixer.setTrackVolume(4, 0.5);
    assert(near(mixer.trackVolume(4), 0.5));
    assert(near(mixer.volumeAt(4, 0.0), 0.5));  // sin keyframes: base
    mixer.addVolumeKeyframe(4, 0.0, 0.0);
    mixer.addVolumeKeyframe(4, 2.0, 1.0);
    assert(near(mixer.volumeAt(4, 1.0), 0.5));  // punto medio lineal
    assert(near(mixer.volumeAt(4, 0.0), 0.0));
    assert(near(mixer.volumeAt(4, 2.0), 1.0));
    assert(near(mixer.volumeAt(4, 10.0), 1.0));  // después del último

    // 2) Expresión de volumen FFmpeg.
    assert(AudioMixer::volumeExpression({}, 1.0) == "volume=1.000");
    QVector<VolumeKeyframe> keys = {{0.0, 0.0}, {2.0, 1.0}};
    const QString expr = AudioMixer::volumeExpression(keys, 1.0);
    assert(expr.contains("eval=frame") && expr.contains("lt(t,"));

    // 3) Cadena de mezcla: voz + música, con ducking y loudnorm.
    const QString chain =
        mixer.buildAudioFilter(exampleProject(), true, true);
    assert(!chain.isEmpty());
    assert(chain.contains("amix"));
    assert(chain.contains("loudnorm"));           // normalización final
    assert(chain.contains("sidechaincompress"));  // ducking voz -> música
    assert(chain.contains("[aout]"));             // salida siempre [aout]

    // Sin normalización no hay loudnorm; sin audio no hay cadena.
    const QString chainNoNorm =
        mixer.buildAudioFilter(exampleProject(), false, false);
    assert(!chainNoNorm.contains("loudnorm"));
    assert(!chainNoNorm.contains("sidechaincompress"));
    assert(mixer.buildAudioFilter(Project::empty()).isEmpty());

    // 4) loudnorm es la cadena EBU R128 esperada.
    assert(AudioMixer::loudnormFilter().contains("loudnorm=I=-16"));

    // 5) silenceRanges con un archivo que no existe: vacío, sin colgar.
    const auto ranges =
        AudioMixer::silenceRanges("ffmpeg", "C:/no-existe/archivo.mp3");
    assert(ranges.isEmpty());

    std::printf("KeakonEdit audio_test OK: volumen, keyframes, ducking, "
                "loudnorm y silencios\n");
    return 0;
}
