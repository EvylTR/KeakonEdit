// KeakonEdit — corrección de color estilo Lumetri (C++ puro, sin Qt).
//
// Autor: Deybi Diaz.
// Implementación propia, desde cero: no se copia código ni parámetros de
// Adobe Premiere/Lumetri, solo la idea general de organizar la corrección
// en etapas (LUT de entrada, ajustes básicos, LUT creativa, curvas,
// ruedas de color, HSL secundario y viñeta), como hacen CapCut, Kdenlive
// y Shotcut con sus propios motores.
//
// ORDEN FIJO DE APLICACIÓN (el mismo en vista previa GLSL y exportación
// FFmpeg; cambiarlo cambiaría el resultado):
//   1. Input LUT  (.cube) — transforma el material tal como viene.
//   2. Basic — exposure, temperature, tint, contrast, highlights,
//      shadows, whites, blacks, saturation, vibrance, fadedFilm.
//   3. Creative LUT (.cube) con intensidad 0–200%.
//   4. Curvas RGB (master, rojo, verde, azul).
//   5. Ruedas de color (sombras / medios / luces) + HSL secundario.
//   6. Viñeta.
//
// El procesado es en float (0.0–1.0 por canal); los valores de los
// controles usan las escalas habituales de los editores (exposure en EV,
// temperature/tint en -100..100, el resto en -100..100 salvo que se diga).
#pragma once

#include <cmath>
#include <map>
#include <string>
#include <vector>

namespace keakon {

// Un punto de curva: x = entrada, y = salida, ambos en [0,1].
struct CurvePoint {
    double x = 0.0;
    double y = 0.0;
};

// Curvas por canal. Vacío = sin curva (identidad). Se ordenan por x.
struct RgbCurves {
    std::vector<CurvePoint> master;
    std::vector<CurvePoint> red;
    std::vector<CurvePoint> green;
    std::vector<CurvePoint> blue;
};

// Una rueda de color: giro de tono (grados, -180..180), saturación del
// giro (-100..100) y ajuste de luminancia (-100..100).
struct ColorWheel {
    double hue = 0.0;
    double saturation = 0.0;
    double luma = 0.0;
};

// HSL secundario: selecciona un rango de color y solo lo ajusta a él.
// Rangos en 0..360 (hue), 0..100 (sat/luma). Ajustes: hueShift en grados,
// saturation y lightness en -100..100.
struct HslSecondary {
    bool enabled = false;
    double hueMin = 0.0, hueMax = 360.0;
    double satMin = 0.0, satMax = 100.0;
    double lumaMin = 0.0, lumaMax = 100.0;
    double hueShift = 0.0;
    double saturation = 0.0;
    double lightness = 0.0;
};

struct Vignette {
    double amount = 0.0;    // 0..100 (0 = sin viñeta; >0 oscurece bordes)
    double midpoint = 50.0;  // 0..100
    double roundness = 0.0;  // -100..100
    double feather = 50.0;   // 0..100
};

// Uniforms para el shader GLSL de vista previa. Los floats van por nombre
// (u_exposure, u_temperature, ...) y las curvas como pares x,y aplanados.
struct ShaderUniforms {
    std::map<std::string, double> floats;
    std::string inputLutPath;
    std::string creativeLutPath;
    std::vector<double> curveMaster;  // x0,y0,x1,y1,...
    std::vector<double> curveRed;
    std::vector<double> curveGreen;
    std::vector<double> curveBlue;
};

struct Lumetri {
    // 1. Input LUT
    std::string inputLutPath;  // ruta a .cube; vacío = sin LUT

    // 2. Basic
    double exposure = 0.0;    // EV, -5..5
    double temperature = 0.0;  // -100..100 (negativo = frío, positivo = cálido)
    double tint = 0.0;         // -100..100 (negativo = verde, positivo = magenta)
    double contrast = 0.0;     // -100..100
    double highlights = 0.0;   // -100..100
    double shadows = 0.0;      // -100..100
    double whites = 0.0;       // -100..100
    double blacks = 0.0;       // -100..100
    double saturation = 0.0;   // -100..100
    double vibrance = 0.0;     // -100..100 (satura más los colores apagados)
    double fadedFilm = 0.0;    // 0..100 (levanta los negros, look desvanecido)

    // 3. Creative LUT
    std::string creativeLutPath;       // ruta a .cube; vacío = sin LUT
    double creativeIntensity = 100.0;  // 0..200 (%)

    // 4. Curvas RGB
    RgbCurves curves;

    // 5. Ruedas de color + HSL secundario
    ColorWheel shadowsWheel;
    ColorWheel midtonesWheel;
    ColorWheel highlightsWheel;
    HslSecondary hsl;

    // 6. Viñeta
    Vignette vignette;

    // True si ningún ajuste está activo (sin LUTs, todo a 0, sin curvas).
    bool isIdentity() const;

    // Cadena de filtros FFmpeg lista para el grafo de exportación, en el
    // orden fijo de aplicación. Vacía si isIdentity(). Los filtros usados
    // son: lut3d, eq, colorbalance, curves, hue y vignette.
    // Nota: la intensidad de la LUT creativa (creativeIntensity) se aplica
    // en el shader de vista previa; en FFmpeg la LUT se aplica al 100%
    // cuando hay ruta (FFmpeg no mezcla LUTs con intensidad de forma
    // directa). El HSL secundario se aproxima con el filtro hue global.
    std::string toFfmpegFilters() const;

    // Valores para el shader GLSL de vista previa (mismo orden de
    // aplicación, procesado en float en el shader).
    ShaderUniforms toShaderUniforms() const;

    // Aplica solo la etapa Basic a un píxel (float 0..1), en el orden
    // documentado. Sirve para previsualizar/testear sin GPU; la cadena
    // completa (LUTs, curvas, ruedas, viñeta) vive en el shader y en
    // FFmpeg. Modifica r, g, b in situ.
    void applyBasicToPixel(float& r, float& g, float& b) const;
};

}  // namespace keakon
