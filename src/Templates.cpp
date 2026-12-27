// KeakonEdit — plantillas de proyecto.
#include "Templates.h"

#include <QUuid>

namespace {

constexpr qint64 kSecondUs = 1'000'000LL;

QString newId(const QString& prefix) {
    return prefix + QUuid::createUuid().toString(QUuid::WithoutBraces).left(8);
}

Clip textClip(const QString& text, const QString& styleId, qint64 startUs,
              qint64 durationUs) {
    Clip c;
    c.id = newId("clip_");
    c.type = "text";
    c.name = text;
    c.textContent = text;
    c.textStyleId = styleId;
    c.startUs = startUs;
    c.durationUs = durationUs;
    return c;
}

// Material marcador: sin archivo todavía (source vacío). La GUI lo marca
// como "falta importar" y pide el medio al usuario.
Material placeholder(const QString& kind, const QString& name,
                     qint64 durationUs) {
    Material m;
    m.id = newId("mat_");
    m.kind = kind;
    m.source = "";
    m.name = name;
    m.durationUs = durationUs;
    return m;
}

Clip mediaClip(const Material& m, const QString& name, qint64 startUs,
               qint64 durationUs) {
    Clip c;
    c.id = newId("clip_");
    c.materialId = m.id;
    c.type = m.kind;
    c.name = name;
    c.startUs = startUs;
    c.durationUs = durationUs;
    c.inUs = 0;
    c.outUs = durationUs;
    return c;
}

// Añade una pista "Ajuste" arriba con una capa de ajuste completa.
void addAdjustmentTrack(Project& p, qint64 durationUs,
                        const keakon::Lumetri& look) {
    Track t;
    t.kind = "Ajuste";
    t.clips.append(
        Clip::adjustmentLayer("Look base", 0, durationUs, look));
    p.tracks.prepend(t);
}

Project buildTikTok() {
    Project p = Project::empty();
    p.name = "TikTok 9:16";
    p.format = "9:16";
    const qint64 total = 30 * kSecondUs;

    // Intro (2 s): título grande.
    p.tracks[0].clips.append(
        textClip("TU TÍTULO AQUÍ", "title", 0, 2 * kSecondUs));
    // Final (3 s): llamada a suscribirse / seguir.
    p.tracks[0].clips.append(
        textClip("¡SÍGUEME PARA MÁS!", "tiktok", 27 * kSecondUs,
                 3 * kSecondUs));

    // Vídeo principal (marcador) y música (marcador).
    const Material video = placeholder("video", "Tu video aquí", total);
    p.addMaterial(video);
    p.tracks[2].clips.append(mediaClip(video, "Video principal", 0, total));
    const Material music = placeholder("audio", "Tu música aquí", total);
    p.addMaterial(music);
    p.tracks[4].clips.append(mediaClip(music, "Música", 0, total));

    // Look base: un poco más de vida para vertical.
    keakon::Lumetri look;
    look.saturation = 15.0;
    look.contrast = 5.0;
    look.vibrance = 10.0;
    addAdjustmentTrack(p, total, look);
    return p;
}

Project buildYouTubeGaming() {
    Project p = Project::empty();
    p.name = "YouTube Gaming 16:9";
    p.format = "16:9";
    const qint64 total = 60 * kSecondUs;

    // Intro (2 s): título del gameplay.
    p.tracks[0].clips.append(
        textClip("TÍTULO DEL GAMEPLAY", "title", 0, 2 * kSecondUs));
    // Final (3 s): suscríbete.
    p.tracks[0].clips.append(
        textClip("¡SUSCRÍBETE!", "tiktok", 57 * kSecondUs, 3 * kSecondUs));

    // Gameplay (marcador), voz (marcador) y música (marcador).
    const Material video = placeholder("video", "Tu gameplay aquí", total);
    p.addMaterial(video);
    p.tracks[2].clips.append(mediaClip(video, "Gameplay", 0, total));
    const Material voice = placeholder("audio", "Tu voz aquí", total);
    p.addMaterial(voice);
    p.tracks[3].clips.append(mediaClip(voice, "Voz", 0, total));
    const Material music = placeholder("audio", "Tu música aquí", total);
    p.addMaterial(music);
    p.tracks[4].clips.append(mediaClip(music, "Música de fondo", 0, total));

    // Look gaming: contraste y saturación altos.
    keakon::Lumetri look;
    look.contrast = 10.0;
    look.saturation = 20.0;
    look.vibrance = 10.0;
    addAdjustmentTrack(p, total, look);
    return p;
}

}  // namespace

const QVector<TemplateInfo>& templates() {
    static const QVector<TemplateInfo> kTemplates = {
        {"tiktok-9x16", "TikTok vertical", "9:16",
         "30 s vertical con intro de 2 s, final de 3 s para seguirte y "
         "look de color base."},
        {"youtube-gaming-16x9", "YouTube Gaming", "16:9",
         "60 s horizontal para gameplay con intro de 2 s, final de 3 s "
         "para suscribirse, pista de voz y look gaming."},
    };
    return kTemplates;
}

Project buildTemplate(const QString& id) {
    if (id == "tiktok-9x16") return buildTikTok();
    if (id == "youtube-gaming-16x9") return buildYouTubeGaming();
    return Project::empty();
}

Project Project::fromTemplate(const QString& id) {
    return buildTemplate(id);
}
