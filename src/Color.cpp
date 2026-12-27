// KeakonEdit — corrección de color estilo Lumetri.
#include "Color.h"

#include <algorithm>
#include <cstdio>

namespace keakon {
namespace {

double clampd(double v, double lo, double hi) {
    return std::max(lo, std::min(hi, v));
}

bool curvesEmpty(const RgbCurves& c) {
    return c.master.empty() && c.red.empty() && c.green.empty() &&
           c.blue.empty();
}

bool wheelActive(const ColorWheel& w) {
    return w.hue != 0.0 || w.saturation != 0.0 || w.luma != 0.0;
}

// Escapa una ruta para el filtro lut3d de FFmpeg (comillas simples).
std::string escapeLutPath(const std::string& path) {
    std::string out;
    for (char ch : path) {
        if (ch == '\'')
            out += "'\\''";
        else
            out += ch;
    }
    return out;
}

// Formatea una curva para el filtro curves de FFmpeg: "0/0 0.5/0.6 1/1".
std::string formatCurve(const std::vector<CurvePoint>& pts) {
    if (pts.empty()) return "";
    std::string out;
    for (std::size_t i = 0; i < pts.size(); ++i) {
        if (i) out += " ";
        char buf[64];
        std::snprintf(buf, sizeof(buf), "%.4g/%.4g", pts[i].x, pts[i].y);
        out += buf;
    }
    return out;
}

// Convierte una rueda (hue en grados, saturation -100..100) a offsets RGB
// para colorbalance: el giro se proyecta sobre los ejes R/G/B separados
// 120°. La magnitud máxima es 0.3 por canal.
void wheelToRgb(const ColorWheel& w, double& r, double& g, double& b) {
    const double mag = (w.saturation / 100.0) * 0.3;
    const double rad = w.hue * 3.141592653589793 / 180.0;
    const double c120 = 2.0943951023931953;  // 120° en radianes
    r = std::cos(rad) * mag;
    g = std::cos(rad - c120) * mag;
    b = std::cos(rad + c120) * mag;
    const double luma = (w.luma / 100.0) * 0.3;
    r += luma;
    g += luma;
    b += luma;
}

std::vector<double> flattenCurve(const std::vector<CurvePoint>& pts) {
    std::vector<double> out;
    out.reserve(pts.size() * 2);
    for (const CurvePoint& p : pts) {
        out.push_back(p.x);
        out.push_back(p.y);
    }
    return out;
}

}  // namespace

bool Lumetri::isIdentity() const {
    return inputLutPath.empty() && exposure == 0.0 && temperature == 0.0 &&
           tint == 0.0 && contrast == 0.0 && highlights == 0.0 &&
           shadows == 0.0 && whites == 0.0 && blacks == 0.0 &&
           saturation == 0.0 && vibrance == 0.0 && fadedFilm == 0.0 &&
           creativeLutPath.empty() && curvesEmpty(curves) &&
           !wheelActive(shadowsWheel) && !wheelActive(midtonesWheel) &&
           !wheelActive(highlightsWheel) && !hsl.enabled &&
           vignette.amount == 0.0;
}

std::string Lumetri::toFfmpegFilters() const {
    if (isIdentity()) return "";
    std::vector<std::string> chain;
    char buf[256];

    // 1. Input LUT.
    if (!inputLutPath.empty()) {
        chain.push_back("lut3d=file='" + escapeLutPath(inputLutPath) +
                        "':interp=trilinear");
    }

    // 2. Basic: eq (exposure/contrast/saturación/vibrance) y colorbalance
    // (temperature/tint). Exposure en EV: brightness = EV * 0.2.
    const double satFactor =
        (1.0 + saturation / 100.0) * (1.0 + vibrance / 200.0);
    const bool eqActive = exposure != 0.0 || contrast != 0.0 ||
                          satFactor != 1.0;
    if (eqActive) {
        std::snprintf(buf, sizeof(buf),
                      "eq=brightness=%.4g:contrast=%.4g:saturation=%.4g",
                      clampd(exposure * 0.2, -1.0, 1.0),
                      clampd(1.0 + contrast / 100.0, 0.0, 2.0),
                      clampd(satFactor, 0.0, 3.0));
        chain.push_back(buf);
    }
    if (temperature != 0.0 || tint != 0.0) {
        // Cálido: más rojo, menos azul. Magenta: más verde en colorbalance
        // (gs positivo empuja a magenta en este filtro).
        std::snprintf(buf, sizeof(buf), "colorbalance=rs=%.4g:gs=%.4g:bs=%.4g",
                      clampd(temperature * 0.01, -1.0, 1.0),
                      clampd(tint * 0.01, -1.0, 1.0),
                      clampd(-temperature * 0.01, -1.0, 1.0));
        chain.push_back(buf);
    }

    // 2b. Highlights/shadows/whites/blacks/fadedFilm como curva master.
    // Puntos de control: 0 (negros), 0.25 (sombras), 0.75 (luces), 1 (blancos).
    if (highlights != 0.0 || shadows != 0.0 || whites != 0.0 ||
        blacks != 0.0 || fadedFilm != 0.0) {
        const double lift = fadedFilm * 0.0015 + blacks * 0.001;
        const double sh = 0.25 + shadows * 0.001;
        const double hi = 0.75 + highlights * 0.001;
        const double wh = 1.0 + whites * 0.001;
        std::snprintf(buf, sizeof(buf),
                      "curves=m='0/%.4g 0.25/%.4g 0.75/%.4g 1/%.4g'",
                      clampd(lift, 0.0, 1.0), clampd(sh, 0.0, 1.0),
                      clampd(hi, 0.0, 1.0), clampd(wh, 0.0, 1.0));
        chain.push_back(buf);
    }

    // 3. Creative LUT (al 100% en FFmpeg; la intensidad vive en el shader).
    if (!creativeLutPath.empty()) {
        chain.push_back("lut3d=file='" + escapeLutPath(creativeLutPath) +
                        "':interp=trilinear");
    }

    // 4. Curvas RGB.
    if (!curvesEmpty(curves)) {
        std::string f = "curves=";
        bool first = true;
        auto add = [&](char channel, const std::vector<CurvePoint>& pts) {
            const std::string s = formatCurve(pts);
            if (s.empty()) return;
            if (!first) f += ":";
            first = false;
            f += channel;
            f += "='";
            f += s;
            f += "'";
        };
        add('m', curves.master);
        add('r', curves.red);
        add('g', curves.green);
        add('b', curves.blue);
        if (!first) chain.push_back(f);
    }

    // 5. Ruedas de color -> colorbalance (sombras/medios/luces).
    if (wheelActive(shadowsWheel) || wheelActive(midtonesWheel) ||
        wheelActive(highlightsWheel)) {
        double rs, gs, bs, rm, gm, bm, rh, gh, bh;
        wheelToRgb(shadowsWheel, rs, gs, bs);
        wheelToRgb(midtonesWheel, rm, gm, bm);
        wheelToRgb(highlightsWheel, rh, gh, bh);
        std::snprintf(buf, sizeof(buf),
                      "colorbalance=rs=%.4g:gs=%.4g:bs=%.4g:rm=%.4g:gm=%.4g:"
                      "bm=%.4g:rh=%.4g:gh=%.4g:bh=%.4g",
                      rs, gs, bs, rm, gm, bm, rh, gh, bh);
        chain.push_back(buf);
    }

    // 5b. HSL secundario: aproximación con el filtro hue global.
    if (hsl.enabled && (hsl.hueShift != 0.0 || hsl.saturation != 0.0)) {
        std::snprintf(buf, sizeof(buf), "hue=h=%.4g:s=%.4g",
                      hsl.hueShift, clampd(1.0 + hsl.saturation / 100.0, 0.0, 3.0));
        chain.push_back(buf);
    }

    // 6. Viñeta. Ángulo mayor = viñeta más fuerte (aprox. PI/10..PI/3).
    if (vignette.amount != 0.0) {
        const double angle =
            3.141592653589793 * (0.1 + 0.233 * vignette.amount / 100.0);
        std::snprintf(buf, sizeof(buf), "vignette=angle=%.4g", angle);
        chain.push_back(buf);
    }

    std::string out;
    for (std::size_t i = 0; i < chain.size(); ++i) {
        if (i) out += ",";
        out += chain[i];
    }
    return out;
}

ShaderUniforms Lumetri::toShaderUniforms() const {
    ShaderUniforms u;
    u.inputLutPath = inputLutPath;
    u.creativeLutPath = creativeLutPath;
    auto& f = u.floats;
    f["u_exposure"] = exposure;
    f["u_temperature"] = temperature;
    f["u_tint"] = tint;
    f["u_contrast"] = contrast;
    f["u_highlights"] = highlights;
    f["u_shadows"] = shadows;
    f["u_whites"] = whites;
    f["u_blacks"] = blacks;
    f["u_saturation"] = saturation;
    f["u_vibrance"] = vibrance;
    f["u_fadedFilm"] = fadedFilm;
    f["u_creativeIntensity"] = creativeIntensity;
    f["u_shadowHue"] = shadowsWheel.hue;
    f["u_shadowSat"] = shadowsWheel.saturation;
    f["u_shadowLuma"] = shadowsWheel.luma;
    f["u_midHue"] = midtonesWheel.hue;
    f["u_midSat"] = midtonesWheel.saturation;
    f["u_midLuma"] = midtonesWheel.luma;
    f["u_highHue"] = highlightsWheel.hue;
    f["u_highSat"] = highlightsWheel.saturation;
    f["u_highLuma"] = highlightsWheel.luma;
    f["u_hslEnabled"] = hsl.enabled ? 1.0 : 0.0;
    f["u_hslHueMin"] = hsl.hueMin;
    f["u_hslHueMax"] = hsl.hueMax;
    f["u_hslSatMin"] = hsl.satMin;
    f["u_hslSatMax"] = hsl.satMax;
    f["u_hslLumaMin"] = hsl.lumaMin;
    f["u_hslLumaMax"] = hsl.lumaMax;
    f["u_hslHueShift"] = hsl.hueShift;
    f["u_hslSaturation"] = hsl.saturation;
    f["u_hslLightness"] = hsl.lightness;
    f["u_vignetteAmount"] = vignette.amount;
    f["u_vignetteMidpoint"] = vignette.midpoint;
    f["u_vignetteRoundness"] = vignette.roundness;
    f["u_vignetteFeather"] = vignette.feather;
    u.curveMaster = flattenCurve(curves.master);
    u.curveRed = flattenCurve(curves.red);
    u.curveGreen = flattenCurve(curves.green);
    u.curveBlue = flattenCurve(curves.blue);
    return u;
}

void Lumetri::applyBasicToPixel(float& r, float& g, float& b) const {
    // Procesado en float. Solo la etapa Basic; LUTs, curvas, ruedas y
    // viñeta se aplican en el shader / FFmpeg (mismo orden documentado).
    double dr = r, dg = g, db = b;

    // Exposure: ganancia 2^EV.
    const double gain = std::pow(2.0, exposure);
    dr *= gain;
    dg *= gain;
    db *= gain;

    // Temperature / tint: ganancias por canal.
    dr *= 1.0 + temperature * 0.005;
    db *= 1.0 - temperature * 0.005;
    dg *= 1.0 + tint * 0.003;
    dr *= 1.0 + tint * 0.003;
    db *= 1.0 + tint * 0.003;

    // Contrast alrededor de 0.5.
    const double c = 1.0 + contrast / 100.0;
    dr = (dr - 0.5) * c + 0.5;
    dg = (dg - 0.5) * c + 0.5;
    db = (db - 0.5) * c + 0.5;

    // Saturation (con vibrance como extra sobre colores apagados).
    const double luma = 0.2126 * dr + 0.7152 * dg + 0.0722 * db;
    const double sat = (1.0 + saturation / 100.0) *
                       (1.0 + vibrance / 200.0 * (1.0 - std::fabs(luma - 0.5) * 2.0));
    dr = luma + (dr - luma) * sat;
    dg = luma + (dg - luma) * sat;
    db = luma + (db - luma) * sat;

    // Faded film: levanta los negros.
    const double lift = fadedFilm * 0.0015;
    dr += lift * (1.0 - dr);
    dg += lift * (1.0 - dg);
    db += lift * (1.0 - db);

    r = static_cast<float>(clampd(dr, 0.0, 1.0));
    g = static_cast<float>(clampd(dg, 0.0, 1.0));
    b = static_cast<float>(clampd(db, 0.0, 1.0));
}

}  // namespace keakon
