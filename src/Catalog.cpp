// KeakonEdit — datos del catálogo. Portado exacto de keakonedit/catalogs.py
// (prototipo Python). No cambiar los ids: los proyectos .keakon guardan
// filterId/effectId/transitionId por id.
//
// Equivalencias FFmpeg (campo `ffmpeg` de Effect y `xfade` de Transition):
// verificadas contra la documentación de FFmpeg (filtros gblur, pixelize,
// hflip, zoompan, chromakey, negate, edgedetect, rotate, noise y el filtro
// xfade). Cuando un efecto solo existe como shader GLSL, `ffmpeg` queda
// vacío y la exportación lo omite (se registra en el log de exportación).
#include "Catalog.h"

namespace keakon {

// Los catálogos base son los del prototipo; las listas son mutables para
// que registerFilter/registerEffect/... puedan añadir efectos propios sin
// tocar el motor (ver Catalog.h). Los ids base nunca cambian.
const std::vector<Filter>& filters() {
    static std::vector<Filter> kFilters = {
        {"original", "Original", "", 0.0, 1.0, 1.0},
        {"cine", "Cine", "eq=brightness=0:contrast=1.15:saturation=1.1", 0.0, 1.15, 1.1},
        {"vintage", "Vintage", "eq=brightness=0.05:contrast=0.95:saturation=0.8", 0.05, 0.95, 0.8},
        {"frio", "Frío", "eq=brightness=0.02:contrast=1.0:saturation=1.2,hue=h=-15", 0.02, 1.0, 1.2},
        {"calido", "Cálido", "eq=brightness=0.03:contrast=1.0:saturation=1.25", 0.03, 1.0, 1.25},
        {"byn", "Blanco y negro", "eq=brightness=0:contrast=1.1:saturation=0", 0.0, 1.1, 0.0},
        {"neon", "Neón", "eq=brightness=0.1:contrast=1.2:saturation=2", 0.1, 1.2, 2.0},
        {"retro", "Retro", "eq=brightness=0:contrast=0.9:saturation=0.7", 0.0, 0.9, 0.7},
        {"vhs", "VHS", "eq=brightness=0:contrast=1.1:saturation=0.85", 0.0, 1.1, 0.85},
        {"amanecer", "Amanecer", "eq=brightness=0.08:contrast=1.0:saturation=1.4", 0.08, 1.0, 1.4},
        {"noche", "Noche", "eq=brightness=-0.2:contrast=1.2:saturation=1.1", -0.2, 1.2, 1.1},
        {"dramatico", "Dramático", "eq=brightness=-0.08:contrast=1.4:saturation=0.9", -0.08, 1.4, 0.9},
        {"vivido", "Vívido", "eq=brightness=0:contrast=1.15:saturation=1.8", 0.0, 1.15, 1.8},
        {"suave", "Suave", "eq=brightness=0.1:contrast=0.9:saturation=0.9", 0.1, 0.9, 0.9},
        {"documental", "Documental", "eq=brightness=0:contrast=1.05:saturation=0.75", 0.0, 1.05, 0.75},
        {"comida", "Comida", "eq=brightness=0.06:contrast=1.05:saturation=1.5", 0.06, 1.05, 1.5},
        {"viaje", "Viaje", "eq=brightness=0.04:contrast=1.1:saturation=1.3", 0.04, 1.1, 1.3},
        {"retrato", "Retrato", "eq=brightness=0.05:contrast=0.98:saturation=1.1", 0.05, 0.98, 1.1},
        {"faded", "Faded", "eq=brightness=0.08:contrast=0.85:saturation=0.85", 0.08, 0.85, 0.85},
        {"moody", "Moody", "eq=brightness=-0.1:contrast=1.25:saturation=0.8", -0.1, 1.25, 0.8},
    };
    return kFilters;
}

const std::vector<Effect>& effects() {
    static std::vector<Effect> kEffects = {
        // id, nombre, descripción, kind, ffmpeg equivalente, shader .frag
        {"none", "Ninguno", "Sin efecto", "none", "", ""},
        {"glitch", "Glitch", "Desplazamiento RGB", "shader",
         "noise=alls=15:allf=t", "glitch.frag"},
        {"blur", "Desenfoque", "Blur suave", "ffmpeg",
         "gblur=sigma=8", "blur.frag"},
        {"pixel", "Pixelado", "Mosaico retro", "shader",
         "pixelize=w=16:h=16", "pixel.frag"},
        {"mirror", "Espejo", "Reflejo horizontal", "ffmpeg",
         "hflip", "mirror.frag"},
        {"shake", "Sacudida", "Temblor de cámara", "shader",
         "crop=iw-20:ih-20:(sin(t*10)*10+10):(cos(t*7)*10+10)", "shake.frag"},
        {"zoom", "Zoom dinámico", "Acercamiento vivo", "ffmpeg",
         "zoompan=z='min(zoom+0.0015,1.5)':d=1:s=1280x720", "zoom.frag"},
        {"wave", "Onda", "Ondulación", "shader",
         "", "wave.frag"},  // sin equivalente directo en FFmpeg
        {"vhsfx", "VHS", "Ruido de cinta", "shader",
         "noise=alls=20:allf=t,eq=saturation=0.85", "vhs.frag"},
        {"flash", "Destello", "Flash blanco", "overlay",
         "", ""},  // overlay Qt en vista previa; fade a blanco en exportación
        {"zoom3d", "Zoom 3D", "Profundidad", "ffmpeg",
         "zoompan=z='1+0.1*sin(t)':d=1:s=1280x720", "zoom3d.frag"},
        {"spin", "Giro", "Rotación leve", "ffmpeg",
         "rotate=0.05*sin(t):fillcolor=black", "spin.frag"},
        {"chroma", "Chroma key", "Quita el verde", "ffmpeg",
         "chromakey=0x00FF00:0.3:0.2", "chroma.frag"},
        {"mask-circle", "Máscara círculo", "Recorte circular", "shader",
         "", "mask-circle.frag"},  // solo shader; en exportación se omite
        {"mask-rect", "Máscara rectángulo", "Recorte central", "shader",
         "", "mask-rect.frag"},  // solo shader; en exportación se omite
        {"invert", "Invertir", "Colores invertidos", "ffmpeg",
         "negate", "invert.frag"},
        {"edge", "Bordes", "Contorno", "ffmpeg",
         "edgedetect", "edge.frag"},
        {"slowzoom", "Zoom lento", "Ken Burns", "ffmpeg",
         "zoompan=z='1+0.001*t':d=1:s=1280x720", "slowzoom.frag"},
    };
    return kEffects;
}

const std::vector<Transition>& transitions() {
    static std::vector<Transition> kTransitions = {
        // id, nombre, nombre xfade de FFmpeg, modo shader de vista previa
        {"none", "Ninguna", "", ""},
        {"fade", "Fundido", "fade", "xfade"},
        {"slide", "Deslizar", "slideleft", "xfade"},
        {"zoom", "Zoom", "circlecrop", "xfade"},
        {"spin", "Giro", "radial", "xfade"},
        {"glitch", "Glitch", "pixelize", "xfade"},
        {"wipe", "Barrido", "wipeleft", "xfade"},
        {"black", "A negro", "fadeblack", "xfade"},
        {"white", "A blanco", "fadewhite", "xfade"},
        {"curtain", "Cortina", "wipeup", "xfade"},
        {"blur", "Desenfoque", "smoothleft", "xfade"},
        {"flash", "Destello", "diagtl", "xfade"},
        {"dissolve", "Disolver", "dissolve", "xfade"},
        {"push", "Empujar", "slideright", "xfade"},
        {"iris", "Iris", "circleopen", "xfade"},
    };
    return kTransitions;
}

const std::vector<TextStyle>& textStyles() {
    static std::vector<TextStyle> kTextStyles = {
        {"plain", "Simple", 48, "#ffffff", "#000000", "none"},
        {"neon", "Neón", 56, "#14e5c5", "#04231d", "glow"},
        {"tiktok", "TikTok", 64, "#ffffff", "#000000", "pop"},
        {"typewriter", "Máquina de escribir", 44, "#ffffff", "#000000", "type"},
        {"bounce", "Rebote", 56, "#ffe600", "#000000", "bounce"},
        {"slide", "Deslizar", 52, "#ffffff", "#000000", "slide"},
        {"subtitle", "Subtítulo", 36, "#ffffff", "#000000", "none"},
        {"title", "Título grande", 72, "#ffffff", "#111111", "pop"},
        {"outline", "Contorno", 56, "#ffffff", "#ffffff", "none"},
        {"shadow", "Sombra", 52, "#ffffff", "#000000", "none"},
    };
    return kTextStyles;
}

const Filter* findFilter(const std::string& id) {
    for (const auto& f : filters())
        if (f.id == id) return &f;
    return nullptr;
}

const Effect* findEffect(const std::string& id) {
    for (const auto& e : effects())
        if (e.id == id) return &e;
    return nullptr;
}

const Transition* findTransition(const std::string& id) {
    for (const auto& t : transitions())
        if (t.id == id) return &t;
    return nullptr;
}

const TextStyle* findTextStyle(const std::string& id) {
    for (const auto& s : textStyles())
        if (s.id == id) return &s;
    return nullptr;
}

bool isFilterApplicableTo(const std::string& clipType) {
    // Solo imagen en movimiento o fija: video, foto y overlay.
    // Texto y audio no tienen píxeles que corregir.
    return clipType == "video" || clipType == "image" || clipType == "overlay";
}

// Registro de efectos propios (ver Catalog.h): las listas base son
// `static` no-const a propósito, para poder ampliarlas en arranque sin
// tocar el motor. El const_cast es seguro aquí porque el objeto
// subyacente no es const (solo la vista que devuelven filters()/etc.).
bool registerFilter(const Filter& filter) {
    if (findFilter(filter.id)) return false;
    const_cast<std::vector<Filter>&>(filters()).push_back(filter);
    return true;
}

bool registerEffect(const Effect& effect) {
    if (findEffect(effect.id)) return false;
    const_cast<std::vector<Effect>&>(effects()).push_back(effect);
    return true;
}

bool registerTransition(const Transition& transition) {
    if (findTransition(transition.id)) return false;
    const_cast<std::vector<Transition>&>(transitions()).push_back(transition);
    return true;
}

bool registerTextStyle(const TextStyle& style) {
    if (findTextStyle(style.id)) return false;
    const_cast<std::vector<TextStyle>&>(textStyles()).push_back(style);
    return true;
}

}  // namespace keakon
