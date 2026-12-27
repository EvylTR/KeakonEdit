// KeakonEdit — catálogo nativo (C++ puro, sin dependencias Qt).
//
// Autor: Deybi Diaz.
// Fuente única de verdad del catálogo: los mismos 20 filtros, 18 efectos,
// 15 transiciones y 10 estilos de texto del prototipo (keakonedit/catalogs.py).
// La GUI Qt, el motor de video (FFmpeg/shaders GLSL) y los tests leen de aquí.
// Ningún efecto se descarga de CapCut ni de ningún servicio: son parámetros
// nativos. Los filtros se aplican como shaders GLSL en la vista previa y
// como filtros FFmpeg (`ffmpeg`) en la exportación.
//
// Campos de exportación:
//  - Filter::ffmpeg: cadena eq/hue equivalente para FFmpeg.
//  - Effect::ffmpeg: filtro FFmpeg equivalente (vacío = solo shader, no
//    tiene equivalente directo en FFmpeg; en la exportación se omite y se
//    deja constancia en el registro). Effect::shader: nombre del .frag
//    en src/shaders/ que lo dibuja en la vista previa.
//  - Transition::xfade: nombre de transición del filtro xfade de FFmpeg
//    (vacío = "none", corte directo). Transition::shaderMode: modo del
//    shader de vista previa ("xfade" o vacío).
#pragma once

#include <string>
#include <vector>

namespace keakon {

struct Filter {
    std::string id;        // p. ej. "cine"
    std::string name;      // p. ej. "Cine"
    std::string ffmpeg;    // filtro eq equivalente para la exportación
    double brightness;     // -1.0 .. 1.0
    double contrast;       // 0.0 .. 2.0
    double saturation;     // 0.0 .. 2.0
};

// `kind` indica el motor: "shader" (GLSL por fotograma en la vista previa),
// "ffmpeg" (filtro en el grafo de exportación) u "overlay" (dibujo Qt).
// `ffmpeg` es el filtro FFmpeg equivalente para la exportación;
// `shader` es el archivo .frag de la vista previa (puede estar vacío si el
// efecto no tiene shader propio, p. ej. "none").
struct Effect {
    std::string id;
    std::string name;
    std::string desc;
    std::string kind;
    std::string ffmpeg;  // filtro FFmpeg equivalente ("" = sin equivalente)
    std::string shader;  // nombre del .frag en src/shaders/ ("" = ninguno)
};

struct Transition {
    std::string id;
    std::string name;
    std::string xfade;      // nombre xfade de FFmpeg ("" = corte directo)
    std::string shaderMode; // "xfade" para la vista previa, "" si no aplica
};

struct TextStyle {
    std::string id;
    std::string name;
    int fontSize;
    std::string color;
    std::string outline;
    std::string anim;  // none | glow | pop | type | bounce | slide
};

const std::vector<Filter>& filters();
const std::vector<Effect>& effects();
const std::vector<Transition>& transitions();
const std::vector<TextStyle>& textStyles();

// Búsqueda por id. Devuelven nullptr si el id no existe.
const Filter* findFilter(const std::string& id);
const Effect* findEffect(const std::string& id);
const Transition* findTransition(const std::string& id);
const TextStyle* findTextStyle(const std::string& id);

// --- Registro de efectos propios (extensible, sin tocar el motor) ---
//
// Un efecto nuevo NO exige cambiar el motor: se registra en el catálogo
// y el resto del programa lo usa solo (vista previa por su shader,
// exportación por su filtro FFmpeg, listas de la interfaz por su id).
// Pasos para añadir un efecto propio (ver también README.md):
//   1. Crear el shader GLSL en src/shaders/<id>.frag (vista previa).
//   2. Elegir el filtro FFmpeg equivalente (o "" si no tiene).
//   3. Registrarlo al arrancar (p. ej. en main.cpp o en un plugin):
//        keakon::registerEffect({"mi-efecto", "Mi efecto", "Descripción",
//                                "shader", "gblur=sigma=4", "mi-efecto.frag"});
//   4. Listo: aparece en Efectos, se guarda en el .keakon por id y se
//      exporta con su filtro FFmpeg. Sin tocar Exporter ni Timeline.
// Devuelven false si el id ya existe (no se duplica).
// Nota: los punteros que devuelven findFilter/findEffect/... pueden
// invalidarse al registrar (el vector puede reubicarse); busca de nuevo
// después de registrar.
bool registerFilter(const Filter& filter);
bool registerEffect(const Effect& effect);
bool registerTransition(const Transition& transition);
bool registerTextStyle(const TextStyle& style);

// ¿Se puede aplicar un filtro a un clip de este tipo?
// Los filtros son corrección de color de imagen: solo tienen sentido en
// video, foto (image) y overlay. En texto y audio están deshabilitados
// (la interfaz debe mostrar la lista de Filtros en gris en esos casos).
// `clipType` es el campo `type` de Clip: "video" | "audio" | "text" |
// "image" | "overlay".
bool isFilterApplicableTo(const std::string& clipType);

}  // namespace keakon
