// KeakonEdit — modelo de proyecto v2 (.keakon JSON de intercambio).
// El almacenamiento local principal es SQLite (src/Database.h); aquí solo
// vive la serialización JSON v2 y la lectura compatible con v1.
#include "Project.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QUuid>
#include <cmath>

namespace {

// Los JSON guardan enteros de 64 bits como número (double). Para duraciones
// en microsegundos el rango es seguro: 2^53 µs son unos 285 años.
qint64 usFromJson(const QJsonValue& v) {
    return static_cast<qint64>(std::llround(v.toDouble()));
}

QJsonArray curveToJson(const std::vector<keakon::CurvePoint>& pts) {
    QJsonArray a;
    for (const keakon::CurvePoint& p : pts) {
        QJsonArray pair;
        pair.append(p.x);
        pair.append(p.y);
        a.append(pair);
    }
    return a;
}

std::vector<keakon::CurvePoint> curveFromJson(const QJsonArray& a) {
    std::vector<keakon::CurvePoint> pts;
    for (const QJsonValue& v : a) {
        const QJsonArray pair = v.toArray();
        if (pair.size() < 2) continue;
        pts.push_back(keakon::CurvePoint{pair[0].toDouble(),
                                         pair[1].toDouble()});
    }
    return pts;
}

QJsonObject wheelToJson(const keakon::ColorWheel& w) {
    QJsonObject o;
    o["hue"] = w.hue;
    o["saturation"] = w.saturation;
    o["luma"] = w.luma;
    return o;
}

keakon::ColorWheel wheelFromJson(const QJsonObject& o) {
    keakon::ColorWheel w;
    w.hue = o["hue"].toDouble();
    w.saturation = o["saturation"].toDouble();
    w.luma = o["luma"].toDouble();
    return w;
}

QJsonObject lumetriToJson(const keakon::Lumetri& l) {
    QJsonObject o;
    o["inputLut"] = QString::fromStdString(l.inputLutPath);
    o["exposure"] = l.exposure;
    o["temperature"] = l.temperature;
    o["tint"] = l.tint;
    o["contrast"] = l.contrast;
    o["highlights"] = l.highlights;
    o["shadows"] = l.shadows;
    o["whites"] = l.whites;
    o["blacks"] = l.blacks;
    o["saturation"] = l.saturation;
    o["vibrance"] = l.vibrance;
    o["fadedFilm"] = l.fadedFilm;
    o["creativeLut"] = QString::fromStdString(l.creativeLutPath);
    o["creativeIntensity"] = l.creativeIntensity;
    QJsonObject curves;
    curves["master"] = curveToJson(l.curves.master);
    curves["red"] = curveToJson(l.curves.red);
    curves["green"] = curveToJson(l.curves.green);
    curves["blue"] = curveToJson(l.curves.blue);
    o["curves"] = curves;
    o["shadowsWheel"] = wheelToJson(l.shadowsWheel);
    o["midtonesWheel"] = wheelToJson(l.midtonesWheel);
    o["highlightsWheel"] = wheelToJson(l.highlightsWheel);
    QJsonObject hsl;
    hsl["enabled"] = l.hsl.enabled;
    hsl["hueMin"] = l.hsl.hueMin;
    hsl["hueMax"] = l.hsl.hueMax;
    hsl["satMin"] = l.hsl.satMin;
    hsl["satMax"] = l.hsl.satMax;
    hsl["lumaMin"] = l.hsl.lumaMin;
    hsl["lumaMax"] = l.hsl.lumaMax;
    hsl["hueShift"] = l.hsl.hueShift;
    hsl["saturation"] = l.hsl.saturation;
    hsl["lightness"] = l.hsl.lightness;
    o["hsl"] = hsl;
    QJsonObject vig;
    vig["amount"] = l.vignette.amount;
    vig["midpoint"] = l.vignette.midpoint;
    vig["roundness"] = l.vignette.roundness;
    vig["feather"] = l.vignette.feather;
    o["vignette"] = vig;
    return o;
}

keakon::Lumetri lumetriFromJson(const QJsonObject& o) {
    keakon::Lumetri l;
    l.inputLutPath = o["inputLut"].toString().toStdString();
    l.exposure = o["exposure"].toDouble();
    l.temperature = o["temperature"].toDouble();
    l.tint = o["tint"].toDouble();
    l.contrast = o["contrast"].toDouble();
    l.highlights = o["highlights"].toDouble();
    l.shadows = o["shadows"].toDouble();
    l.whites = o["whites"].toDouble();
    l.blacks = o["blacks"].toDouble();
    l.saturation = o["saturation"].toDouble();
    l.vibrance = o["vibrance"].toDouble();
    l.fadedFilm = o["fadedFilm"].toDouble();
    l.creativeLutPath = o["creativeLut"].toString().toStdString();
    l.creativeIntensity = o["creativeIntensity"].toDouble(100.0);
    const QJsonObject curves = o["curves"].toObject();
    l.curves.master = curveFromJson(curves["master"].toArray());
    l.curves.red = curveFromJson(curves["red"].toArray());
    l.curves.green = curveFromJson(curves["green"].toArray());
    l.curves.blue = curveFromJson(curves["blue"].toArray());
    l.shadowsWheel = wheelFromJson(o["shadowsWheel"].toObject());
    l.midtonesWheel = wheelFromJson(o["midtonesWheel"].toObject());
    l.highlightsWheel = wheelFromJson(o["highlightsWheel"].toObject());
    const QJsonObject hsl = o["hsl"].toObject();
    l.hsl.enabled = hsl["enabled"].toBool();
    l.hsl.hueMin = hsl["hueMin"].toDouble();
    l.hsl.hueMax = hsl["hueMax"].toDouble(360.0);
    l.hsl.satMin = hsl["satMin"].toDouble();
    l.hsl.satMax = hsl["satMax"].toDouble(100.0);
    l.hsl.lumaMin = hsl["lumaMin"].toDouble();
    l.hsl.lumaMax = hsl["lumaMax"].toDouble(100.0);
    l.hsl.hueShift = hsl["hueShift"].toDouble();
    l.hsl.saturation = hsl["saturation"].toDouble();
    l.hsl.lightness = hsl["lightness"].toDouble();
    const QJsonObject vig = o["vignette"].toObject();
    l.vignette.amount = vig["amount"].toDouble();
    l.vignette.midpoint = vig["midpoint"].toDouble(50.0);
    l.vignette.roundness = vig["roundness"].toDouble();
    l.vignette.feather = vig["feather"].toDouble(50.0);
    return l;
}

QJsonObject easingToJson(const keakon::BezierEasing& e) {
    QJsonArray a;
    a.append(e.leftX);
    a.append(e.leftY);
    a.append(e.rightX);
    a.append(e.rightY);
    return QJsonObject{{"bezier", a}};
}

keakon::BezierEasing easingFromJson(const QJsonObject& o) {
    const QJsonArray a = o["bezier"].toArray();
    if (a.size() < 4) return keakon::BezierEasing::linear();
    return keakon::BezierEasing{a[0].toDouble(), a[1].toDouble(),
                                a[2].toDouble(), a[3].toDouble()};
}

QJsonObject trackToJson(const keakon::KeyframeTrack& t) {
    QJsonArray keys;
    for (const keakon::Keyframe& k : t.keyframes()) {
        QJsonObject ko;
        ko["t"] = static_cast<double>(k.timeUs);
        ko["v"] = k.value;
        ko["easing"] = easingToJson(k.easing);
        keys.append(ko);
    }
    return QJsonObject{{"keyframes", keys}};
}

keakon::KeyframeTrack trackFromJson(const QJsonObject& o) {
    keakon::KeyframeTrack t;
    for (const QJsonValue& v : o["keyframes"].toArray()) {
        const QJsonObject ko = v.toObject();
        keakon::Keyframe k;
        k.timeUs = usFromJson(ko["t"]);
        k.value = ko["v"].toDouble();
        k.easing = easingFromJson(ko["easing"].toObject());
        t.addKeyframe(k);
    }
    return t;
}

QJsonObject materialToJson(const Material& m) {
    QJsonObject o;
    o["id"] = m.id;
    o["kind"] = m.kind;
    o["source"] = m.source;
    o["name"] = m.name;
    o["durationUs"] = static_cast<double>(m.durationUs);
    o["width"] = m.width;
    o["height"] = m.height;
    o["fps"] = m.fps;
    return o;
}

Material materialFromJson(const QJsonObject& o) {
    Material m;
    m.id = o["id"].toString();
    m.kind = o["kind"].toString();
    m.source = o["source"].toString();
    m.name = o["name"].toString();
    m.durationUs = usFromJson(o["durationUs"]);
    m.width = o["width"].toInt();
    m.height = o["height"].toInt();
    m.fps = o["fps"].toDouble();
    return m;
}

QJsonObject clipToJson(const Clip& c) {
    QJsonObject o;
    o["id"] = c.id;
    o["materialId"] = c.materialId;
    o["name"] = c.name;
    o["type"] = c.type;
    o["startUs"] = static_cast<double>(c.startUs);
    o["durationUs"] = static_cast<double>(c.durationUs);
    o["inUs"] = static_cast<double>(c.inUs);
    o["outUs"] = static_cast<double>(c.outUs);
    o["filterId"] = c.filterId;
    o["effectId"] = c.effectId;
    o["transitionId"] = c.transitionId;
    o["speed"] = c.speed;
    o["opacity"] = c.opacity;
    o["volume"] = c.volume;
    o["fadeInUs"] = static_cast<double>(c.fadeInUs);
    o["fadeOutUs"] = static_cast<double>(c.fadeOutUs);
    o["reverse"] = c.reverse;
    o["freeze"] = c.freeze;
    QJsonObject ck;
    ck["enabled"] = c.chromaKey.enabled;
    ck["color"] = c.chromaKey.color;
    ck["tolerance"] = c.chromaKey.tolerance;
    ck["smoothness"] = c.chromaKey.smoothness;
    o["chromaKey"] = ck;
    o["lumetri"] = lumetriToJson(c.lumetri);
    QJsonObject keys;
    for (auto it = c.keyframes.constBegin(); it != c.keyframes.constEnd();
         ++it)
        keys[it.key()] = trackToJson(it.value());
    o["keyframes"] = keys;
    QJsonObject mask;
    mask["shape"] = c.mask.shape;
    mask["feather"] = c.mask.feather;
    mask["invert"] = c.mask.invert;
    o["mask"] = mask;
    o["textContent"] = c.textContent;
    o["textStyleId"] = c.textStyleId;
    return o;
}

Clip clipFromJson(const QJsonObject& o) {
    Clip c;
    c.id = o["id"].toString();
    c.materialId = o["materialId"].toString();
    c.name = o["name"].toString();
    c.type = o["type"].toString();
    c.startUs = usFromJson(o["startUs"]);
    c.durationUs = usFromJson(o["durationUs"]);
    c.inUs = usFromJson(o["inUs"]);
    c.outUs = usFromJson(o["outUs"]);
    c.filterId = o["filterId"].toString("original");
    c.effectId = o["effectId"].toString("none");
    c.transitionId = o["transitionId"].toString("none");
    c.speed = o["speed"].toDouble(1.0);
    c.opacity = o["opacity"].toDouble(1.0);
    c.volume = o["volume"].toDouble(1.0);
    c.fadeInUs = usFromJson(o["fadeInUs"]);
    c.fadeOutUs = usFromJson(o["fadeOutUs"]);
    c.reverse = o["reverse"].toBool();
    c.freeze = o["freeze"].toBool();
    const QJsonObject ck = o["chromaKey"].toObject();
    c.chromaKey.enabled = ck["enabled"].toBool();
    c.chromaKey.color = ck["color"].toString("#00ff00");
    c.chromaKey.tolerance = ck["tolerance"].toDouble();
    c.chromaKey.smoothness = ck["smoothness"].toDouble();
    c.lumetri = lumetriFromJson(o["lumetri"].toObject());
    const QJsonObject keys = o["keyframes"].toObject();
    for (auto it = keys.constBegin(); it != keys.constEnd(); ++it)
        c.keyframes[it.key()] = trackFromJson(it.value().toObject());
    const QJsonObject mask = o["mask"].toObject();
    c.mask.shape = mask["shape"].toString("none");
    c.mask.feather = mask["feather"].toDouble();
    c.mask.invert = mask["invert"].toBool();
    c.textContent = o["textContent"].toString();
    c.textStyleId = o["textStyleId"].toString();
    return c;
}

// Convierte segundos (double, formato v1) a microsegundos.
qint64 secondsToUs(double s) {
    return static_cast<qint64>(std::llround(s * 1'000'000.0));
}

QString newId(const QString& prefix) {
    return prefix + QUuid::createUuid().toString(QUuid::WithoutBraces).left(8);
}

}  // namespace

Clip Clip::adjustmentLayer(const QString& name, qint64 startUs,
                           qint64 durationUs, const keakon::Lumetri& lumetri) {
    Clip c;
    c.id = newId("clip_");
    c.name = name;
    c.type = "adjustment";
    c.startUs = startUs;
    c.durationUs = durationUs;
    c.lumetri = lumetri;
    return c;
}

Project Project::empty() {
    Project p;
    for (const QString kind :
         {"Texto", "Overlay", "Video", "Voz / Audio", "Música"}) {
        Track t;
        t.kind = kind;
        p.tracks.append(t);
    }
    return p;
}

double Project::duration() const {
    return static_cast<double>(durationUs()) / 1'000'000.0;
}

qint64 Project::durationUs() const {
    qint64 end = 0;
    for (const Track& t : tracks)
        for (const Clip& c : t.clips)
            end = qMax(end, c.startUs + c.durationUs);
    return end;
}

QString Project::addMaterial(const Material& mIn) {
    Material m = mIn;
    if (m.id.isEmpty()) m.id = newId("mat_");
    if (findMaterial(m.id)) return m.id;  // ya existe: no duplicar
    materials.append(m);
    return m.id;
}

const Material* Project::findMaterial(const QString& id) const {
    for (const Material& m : materials)
        if (m.id == id) return &m;
    return nullptr;
}

Material* Project::findMaterial(const QString& id) {
    for (Material& m : materials)
        if (m.id == id) return &m;
    return nullptr;
}

QString Project::addNestedSequence(const QString& name,
                                   const Project& embedded) {
    NestedSequence seq;
    seq.id = newId("seq_");
    seq.name = name;
    seq.project = std::make_shared<Project>(embedded);
    sequences.append(seq);
    Material m;
    m.id = newId("mat_");
    m.kind = "sequence";
    m.source = seq.id;
    m.name = name;
    m.durationUs = embedded.durationUs();
    materials.append(m);
    return seq.id;
}

const NestedSequence* Project::findSequence(const QString& id) const {
    for (const NestedSequence& s : sequences)
        if (s.id == id) return &s;
    return nullptr;
}

int Project::clipIndexAt(int trackIndex, qint64 us) const {
    if (trackIndex < 0 || trackIndex >= tracks.size()) return -1;
    const QVector<Clip>& clips = tracks[trackIndex].clips;
    for (int i = 0; i < clips.size(); ++i)
        if (us >= clips[i].startUs &&
            us < clips[i].startUs + clips[i].durationUs)
            return i;
    return -1;
}

bool Project::splitClip(int trackIndex, int clipIndex, qint64 us) {
    if (trackIndex < 0 || trackIndex >= tracks.size()) return false;
    QVector<Clip>& clips = tracks[trackIndex].clips;
    if (clipIndex < 0 || clipIndex >= clips.size()) return false;
    Clip& left = clips[clipIndex];
    if (us <= left.startUs || us >= left.startUs + left.durationUs)
        return false;  // el corte debe caer dentro del clip
    const qint64 offset = us - left.startUs;

    Clip right = left;  // copia todo (efectos, Lumetri, keyframes...)
    right.id = newId("clip_");
    right.startUs = us;
    right.durationUs = left.durationUs - offset;
    right.inUs = left.inUs + offset;
    // Los keyframes son locales al clip: se desplazan en la mitad derecha
    // y se recortan en la izquierda.
    for (auto it = right.keyframes.begin(); it != right.keyframes.end();
         ++it) {
        keakon::KeyframeTrack shifted;
        for (const keakon::Keyframe& k : it.value().keyframes())
            if (k.timeUs >= offset)
                shifted.addKeyframe(
                    keakon::Keyframe{k.timeUs - offset, k.value, k.easing});
        it.value() = shifted;
    }
    for (auto it = left.keyframes.begin(); it != left.keyframes.end();
         ++it) {
        keakon::KeyframeTrack kept;
        for (const keakon::Keyframe& k : it.value().keyframes())
            if (k.timeUs <= offset) kept.addKeyframe(k);
        it.value() = kept;
    }
    left.durationUs = offset;
    if (left.outUs != 0) left.outUs = left.inUs + offset;
    clips.insert(clipIndex + 1, right);
    return true;
}

bool Project::duplicateClip(int trackIndex, int clipIndex) {
    if (trackIndex < 0 || trackIndex >= tracks.size()) return false;
    QVector<Clip>& clips = tracks[trackIndex].clips;
    if (clipIndex < 0 || clipIndex >= clips.size()) return false;
    Clip copy = clips[clipIndex];
    copy.id = newId("clip_");
    copy.startUs = clips[clipIndex].startUs + clips[clipIndex].durationUs;
    copy.name = clips[clipIndex].name + " (copia)";
    clips.insert(clipIndex + 1, copy);
    return true;
}

bool Project::removeClip(int trackIndex, int clipIndex) {
    if (trackIndex < 0 || trackIndex >= tracks.size()) return false;
    QVector<Clip>& clips = tracks[trackIndex].clips;
    if (clipIndex < 0 || clipIndex >= clips.size()) return false;
    clips.removeAt(clipIndex);
    return true;
}

bool Project::moveClip(int fromTrack, int clipIndex, int toTrack,
                       qint64 newStartUs) {
    if (fromTrack < 0 || fromTrack >= tracks.size() || toTrack < 0 ||
        toTrack >= tracks.size())
        return false;
    QVector<Clip>& from = tracks[fromTrack].clips;
    if (clipIndex < 0 || clipIndex >= from.size()) return false;
    Clip c = from[clipIndex];
    c.startUs = newStartUs;
    from.removeAt(clipIndex);
    // Inserta ordenado por startUs en la pista destino.
    QVector<Clip>& to = tracks[toTrack].clips;
    int pos = 0;
    while (pos < to.size() && to[pos].startUs < newStartUs) ++pos;
    to.insert(pos, c);
    return true;
}

QJsonObject Project::toJson() const {
    QJsonObject root;
    root["app"] = app;
    root["version"] = version;
    root["name"] = name;
    root["format"] = format;
    QJsonArray matsJson;
    for (const Material& m : materials) matsJson.append(materialToJson(m));
    root["materials"] = matsJson;
    QJsonArray seqsJson;
    for (const NestedSequence& s : sequences) {
        QJsonObject so;
        so["id"] = s.id;
        so["name"] = s.name;
        so["project"] = s.project ? s.project->toJson() : QJsonObject();
        seqsJson.append(so);
    }
    root["sequences"] = seqsJson;
    QJsonArray tracksJson;
    for (const Track& t : tracks) {
        QJsonObject to;
        to["kind"] = t.kind;
        QJsonArray clipsJson;
        for (const Clip& c : t.clips) clipsJson.append(clipToJson(c));
        to["clips"] = clipsJson;
        tracksJson.append(to);
    }
    root["tracks"] = tracksJson;
    return root;
}

Project Project::fromJson(const QJsonObject& obj) {
    Project p;
    p.name = obj["name"].toString("Sin título");
    p.format = obj["format"].toString("9:16");
    p.app = obj["app"].toString("KeakonEdit");
    const int version = obj["version"].toInt(1);
    p.version = kCurrentVersion;

    if (version >= 2) {
        for (const QJsonValue& v : obj["materials"].toArray())
            p.materials.append(materialFromJson(v.toObject()));
        for (const QJsonValue& v : obj["sequences"].toArray()) {
            const QJsonObject so = v.toObject();
            NestedSequence s;
            s.id = so["id"].toString();
            s.name = so["name"].toString();
            s.project =
                std::make_shared<Project>(fromJson(so["project"].toObject()));
            p.sequences.append(s);
        }
        for (const QJsonValue& tv : obj["tracks"].toArray()) {
            const QJsonObject to = tv.toObject();
            Track t;
            t.kind = to["kind"].toString();
            for (const QJsonValue& cv : to["clips"].toArray())
                t.clips.append(clipFromJson(cv.toObject()));
            p.tracks.append(t);
        }
    } else {
        // --- Compatibilidad v1: tiempos en segundos (double) y `source`
        // por clip. Cada `source` distinto se convierte en un Material.
        QMap<QString, QString> materialBySource;
        for (const QJsonValue& tv : obj["tracks"].toArray()) {
            const QJsonObject to = tv.toObject();
            Track t;
            t.kind = to["kind"].toString();
            for (const QJsonValue& cv : to["clips"].toArray()) {
                const QJsonObject co = cv.toObject();
                Clip c;
                c.id = co["id"].toString();
                if (c.id.isEmpty()) c.id = newId("clip_");
                c.name = co["name"].toString();
                c.type = co["type"].toString();
                c.startUs = secondsToUs(co["start"].toDouble());
                c.durationUs = secondsToUs(co["duration"].toDouble());
                c.inUs = 0;
                c.outUs = c.durationUs;
                c.filterId = co["filterId"].toString("original");
                c.effectId = co["effectId"].toString("none");
                c.transitionId = co["transitionId"].toString("none");
                c.speed = co["speed"].toDouble(1.0);
                const QString source = co["source"].toString();
                if (c.type == "text") {
                    c.textContent = source;
                } else if (!source.isEmpty()) {
                    if (!materialBySource.contains(source)) {
                        Material m;
                        m.id = newId("mat_");
                        m.kind = c.type;
                        m.source = source;
                        m.name = c.name;
                        m.durationUs = c.durationUs;
                        p.materials.append(m);
                        materialBySource[source] = m.id;
                    }
                    c.materialId = materialBySource[source];
                }
                t.clips.append(c);
            }
            p.tracks.append(t);
        }
    }

    if (p.tracks.isEmpty()) p = Project::empty();
    return p;
}

bool Project::save(const QString& path) const {
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
    file.write(QJsonDocument(toJson()).toJson(QJsonDocument::Indented));
    return true;
}

Project Project::load(const QString& path, bool* ok) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (ok) *ok = false;
        return Project::empty();
    }
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isObject()) {
        if (ok) *ok = false;
        return Project::empty();
    }
    if (ok) *ok = true;
    return Project::fromJson(doc.object());
}
