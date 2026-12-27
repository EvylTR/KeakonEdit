// KeakonEdit — grafo de render GPU sobre Qt 6 RHI (QRhi).
//
// Autor: Deybi Diaz. C++20.
//
// ARQUITECTURA OFICIAL (aprobada por el usuario): el render se abstrae con
// Qt 6 RHI. QRhi elige el backend nativo de cada sistema:
//   - Windows: Direct3D 12 (primero), Vulkan, OpenGL (respaldo)
//   - Linux/macOS: Vulkan (primero), OpenGL/Metal (respaldo)
// Los shaders se escriben UNA vez en GLSL estilo Vulkan (#version 440,
// bindings explícitos, bloques std140) y QShaderBaker los traduce a
// SPIR-V (Vulkan), HLSL/DXBC (Direct3D 12), MSL (Metal) y GLSL (OpenGL).
// Por eso el motor NO depende de NVIDIA ni de OpenGL crudo: funciona en
// AMD, Intel y NVIDIA, porque el backend lo abstrae QRhi, no el shader.
//
// Un solo grafo para la vista previa y para la exportación: la cadena de
// efectos es idéntica en ambos casos y solo cambia la resolución del
// fotograma de destino (preview a resolución reducida, export a resolución
// completa, sin saltar fotogramas). Así lo que se ve es lo que se exporta
// (regla de oro de CapCut/Premiere/RapidRAW, ver informe §5.3).
//
// Orden fijo de la cadena por clip (estilo Lumetri, §2.2 del informe):
//   1. filtro del catálogo (color_grade con los valores del filtro)
//   2. efecto del catálogo (resuelto desde EffectRegistry: cada efecto es
//      un shader GLSL + parámetros + keyframes, registrable sin tocar
//      este motor — ver EffectRegistry.h y EXAMPLE_effect_template.frag)
//   3. Lumetri del usuario (color_grade con exposición/temperatura/curvas)
//   4. máscara del usuario (si está activada y el efecto no es ya una máscara)
//
// Los efectos del catálogo de tipo "ffmpeg" (blur, mirror, zoom, spin,
// zoom3d, invert, edge, slowzoom) NO pasan por este grafo en la preview:
// en v1 se dejan sin aplicar en preview y los aplica FFmpeg en la
// exportación. Los de tipo "overlay" (flash) los dibuja la UI encima.
// El fotograma de origen se obtiene de Cache (que extrae el fotograma con
// ffmpeg); en v2 un decodificador libav por streaming sustituirá esa
// extracción fotograma a fotograma.
//
// El render es OFFSCREEN (sin ventana): QRhi renderiza a texturas y el
// resultado se lee de vuelta a QImage. Eso permite usar el MISMO RenderGraph
// en PreviewWidget (que dibuja el QImage) y en el exportador (que codifica
// el QImage fotograma a fotograma). Un futuro paso puede presentar con
// QQuickWindow + QRhiSwapChain sin tocar la cadena de efectos.
//
// Dependencias de build (las añade quien owns CMakeLists):
//   find_package(Qt6 REQUIRED COMPONENTS Gui ShaderTools)
//   target_link_libraries(... Qt6::GuiPrivate Qt6::ShaderToolsPrivate)
//   set(CMAKE_CXX_STANDARD 20)
// Los headers <rhi/...> son de los módulos privados de Qt (sin garantía de
// compatibilidad entre versiones de Qt: el código se valida contra la
// versión de Qt con la que se compila el proyecto).
#pragma once

#include <QColor>
#include <QHash>
#include <QImage>
#include <QList>
#include <QMatrix4x4>
#include <QObject>
#include <QOffscreenSurface>
#include <QPointF>
#include <QSize>
#include <QString>
#include <QVariant>
#include <QVector>
#include <QVector2D>
#include <QVector3D>
#include <QVector4D>
#include <functional>
#include <map>
#include <memory>

// QRhi vive en el módulo privado de QtGui; QShaderBaker, en ShaderTools.
// qrhi_platform.h declara los parámetros de inicio por backend
// (QRhiVulkanInitParams, QRhiD3D12InitParams, QRhiGles2InitParams).
// La API pública <rhi/...> existe desde Qt 6.6 (el workflow de Windows usa
// Qt 6.7.2); en Qt < 6.6 QRhi/QShader/QShaderBaker solo están en los
// headers privados, con la misma API, así que se incluyen esos.
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
#include <rhi/qrhi.h>
#include <rhi/qrhi_platform.h>
#include <rhi/qshader.h>
#include <rhi/qshaderbaker.h>
#else
#include <QtGui/private/qrhi_p.h>
#include <QtGui/private/qrhivulkan_p.h>
#include <QtGui/private/qrhigles2_p.h>
#include <QtGui/private/qshader_p.h>
#include <QtShaderTools/private/qshaderbaker_p.h>
#endif

#include "EffectRegistry.h"
#include "Project.h"

QT_BEGIN_NAMESPACE
class QVulkanInstance;
QT_END_NAMESPACE

namespace keakon {

// ---------------------------------------------------------------------------
// Parámetros de color estilo Lumetri (aplicados por color_grade.frag).
// ---------------------------------------------------------------------------
struct LumetriParams {
    float exposure = 0.0f;     // pasos (-5..5, EV del Lumetri v2)
    float temperature = 0.0f;  // -1 frío .. 1 cálido (v2: -100..100 / 100)
    float tint = 0.0f;         // -1 verde .. 1 magenta (v2: -100..100 / 100)
    float brightness = 0.0f;   // -1..1 (sin equivalente en el Lumetri v2)
    float contrast = 1.0f;     // 0..2 (v2: 1 + contrast/100)
    float saturation = 1.0f;   // 0..2 (v2: 1 + saturation/100)
    float highlights = 0.0f;   // -1..1 (v2: -100..100 / 100)
    float shadows = 0.0f;      // -1..1 (v2: -100..100 / 100)
    float whites = 0.0f;       // -1..1 (v2: -100..100 / 100)
    float blacks = 0.0f;       // -1..1 (v2: -100..100 / 100)
    float vignette = 0.0f;     // 0..1 (v2: amount 0..100 / 100)
    // Curva RGB: puntos de control (x = entrada 0..1, y = salida 0..1).
    // Vacía = identidad. Se convierte a textura 1D de 256 valores.
    QVector<QPointF> curve;
    bool useCurve = false;

    bool isIdentity() const {
        return exposure == 0.0f && temperature == 0.0f && tint == 0.0f &&
               brightness == 0.0f && contrast == 1.0f && saturation == 1.0f &&
               highlights == 0.0f && shadows == 0.0f && whites == 0.0f &&
               blacks == 0.0f && vignette == 0.0f && !useCurve;
    }
};

// ---------------------------------------------------------------------------
// Máscara de recorte (mask.frag). shape: 0 rect, 1 círculo, 2 elipse.
// ---------------------------------------------------------------------------
struct MaskParams {
    bool enabled = false;
    int shape = 0;
    QPointF center{0.5, 0.5};
    QSizeF size{0.8, 0.8};
    float feather = 0.05f;
    bool invert = false;
};

// ---------------------------------------------------------------------------
// Chroma key (chroma.frag).
// ---------------------------------------------------------------------------
struct ChromaParams {
    bool enabled = false;
    QColor keyColor{0, 255, 0};
    float tolerance = 0.10f;
    float smooth = 0.10f;
    float spill = 0.5f;
};

// ---------------------------------------------------------------------------
// "Look" completo de un clip: todo lo que define cómo se ve un fotograma.
// Forma parte de la clave de la caché de fotogramas.
// ---------------------------------------------------------------------------
struct ClipLook {
    LumetriParams lumetri;
    MaskParams mask;
    ChromaParams chroma;
    float effectAmount = 1.0f;  // intensidad del efecto del catálogo (0..1)
    // Keyframes del efecto del clip, por nombre de parámetro:
    // el motor interpola linealmente entre los dos keyframes vecinos
    // (ver EffectRegistry::evaluate). Vacío = valores por defecto.
    QHash<QString, QVector<ParamKeyframe>> effectKeyframes;
};

// ---------------------------------------------------------------------------
// UniformLayout: descripción std140 de un bloque `Params` de un shader.
// El orden de los campos DEBE coincidir con el orden del bloque en el
// archivo .frag correspondiente (ver su comentario de cabecera). Los
// offsets se calculan con las reglas std140 (vec3 ocupa 12 bytes pero
// alinea a 16; los escalares pueden empaquetarse en su cola).
// ---------------------------------------------------------------------------
enum class UniformType { Float, Int, Vec2, Vec3, Vec4, Mat4 };

struct UniformField {
    QString name;
    UniformType type;
};

struct UniformLayout {
    QVector<UniformField> fields;
    QVector<int> offsets;  // offset en bytes de cada campo, en orden
    int blockSize = 0;     // tamaño total redondeado a múltiplo de 16

    void compute();  // calcula offsets y blockSize con reglas std140
    // Construye los bytes del bloque a partir de valores por nombre.
    // Valores aceptados: float/double, int, QVector2D/3D/4D, QMatrix4x4.
    QByteArray build(const QVariantMap& values) const;
};

// ---------------------------------------------------------------------------
// ShaderProgram: un vertex + un fragment horneados con QShaderBaker desde
// los GLSL de :/shaders/ a QShader (SPIR-V/HLSL/MSL/GLSL según el backend).
// El horneado se cachea en disco (QShader serializado) para no repetirlo
// en cada arranque. En producción se recomienda el horneado OFFLINE con la
// herramienta `qsb` en el build (CMake: qt_add_shaders); el horneado en
// tiempo de ejecución queda como respaldo porque los shaders se cargan
// desde recursos y sus parámetros se generan dinámicamente.
// ---------------------------------------------------------------------------
class ShaderProgram {
public:
    ShaderProgram() = default;
    // Hornea ":/shaders/<fragBase>.frag" + ":/shaders/fullscreen.vert".
    // Devuelve false y guarda el log si falla.
    bool bake(const QString& fragBase);
    bool isValid() const { return m_vertex.isValid() && m_fragment.isValid(); }
    QString log() const { return m_log; }
    const QShader& vertexShader() const { return m_vertex; }
    const QShader& fragmentShader() const { return m_fragment; }
    const UniformLayout& fragmentLayout() const { return m_fragLayout; }

private:
    static QShader bakeStage(const QByteArray& source, QShader::Stage stage,
                             const QString& fileName, QString* error);
    static QString diskCachePath(const QByteArray& source, QShader::Stage stage);

    QShader m_vertex;
    QShader m_fragment;
    UniformLayout m_fragLayout;
    QString m_log;
};

// ---------------------------------------------------------------------------
// FrameCache: fotogramas ya renderizados, clave =
// materialId + tiempo + look + tamaño. LRU de 64 fotogramas: volver a un
// fotograma ya visto no vuelve a procesarlo (informe §3.2, paso 4).
// Guarda QImage (readback del render target); la caché de texturas GPU
// queda para v2.
// ---------------------------------------------------------------------------
class FrameCache {
public:
    static constexpr int kMaxFrames = 64;

    bool contains(const QString& key) const { return m_frames.contains(key); }
    QImage get(const QString& key);
    void put(const QString& key, const QImage& frame);
    void clear();
    int size() const { return m_frames.size(); }

private:
    QHash<QString, QImage> m_frames;
    QList<QString> m_order;  // LRU: el más reciente al final
};

// ---------------------------------------------------------------------------
// RenderGraph: cadena de efectos + render offscreen con QRhi.
// ---------------------------------------------------------------------------
class RenderGraph : public QObject {
    Q_OBJECT

public:
    explicit RenderGraph(QObject* parent = nullptr);
    ~RenderGraph() override;

    // Crea el QRhi (backend nativo: D3D12 en Windows, Vulkan fuera,
    // OpenGL como respaldo), hornea los shaders y crea el quad y el
    // búfer de uniforms. Llamar una vez, con QGuiApplication ya creado.
    // Devuelve false si no hay backend gráfico disponible (ver log()).
    bool init();
    bool isInitialized() const { return m_initialized; }
    QString log() const { return m_log; }
    // Nombre del backend activo ("Direct3D 12", "Vulkan", "OpenGL", ...).
    QString backendName() const { return m_backendName; }
    QRhi* rhi() const { return m_rhi.get(); }

    // Renderiza el fotograma del clip en el instante timeUs (microsegundos
    // de timeline) a targetSize. El tiempo de origen dentro del material se
    // calcula con clip.startUs, clip.inUs y clip.speed (con freeze/reverse).
    // La ruta del medio se resuelve con el SourceResolver: el Clip v2 solo
    // guarda materialId y el archivo vive en el pool de materiales del
    // Project (ver setSourceResolver; PreviewWidget lo conecta a su
    // Project). Sin resolver no hay fotograma.
    // El look efectivo mezcla el ClipLook del panel con los ajustes
    // guardados en el propio clip (clip.lumetri, clip.chromaKey,
    // clip.mask y keyframes "effect.<param>"): el panel manda cuando
    // está activo; si no, manda lo guardado en el clip.
    // Usa FrameCache: mismo clip + tiempo + look + tamaño = caché.
    QImage renderFrame(const Clip& clip, qint64 timeUs, const QSize& targetSize,
                       const ClipLook& look = ClipLook());

    // Resuelve la ruta del archivo de un clip (normalmente buscando su
    // materialId en el pool de materiales del Project). Sin resolver,
    // renderFrame no puede obtener fotogramas.
    using SourceResolver = std::function<QString(const Clip& clip)>;
    void setSourceResolver(SourceResolver resolver) {
        m_sourceResolver = std::move(resolver);
    }

    // Mezcla dos clips con una transición (transition_mix.frag).
    // progress 0..1, mode: 0 fade, 1 dissolve, 2 wipe, 3 slide, 4 push,
    // 5 zoom, 6 iris, 7 circle. Ambos clips se muestrean en timeUs.
    QImage renderTransition(const Clip& clipA, const Clip& clipB, qint64 timeUs,
                            float progress, int mode, const QSize& targetSize);

    void clearCache() { m_cache.clear(); }
    int cacheSize() const { return m_cache.size(); }

    // Clave de caché pública para tests/herramientas.
    static QString frameKey(const Clip& clip, qint64 timeUs, const QSize& size,
                            const ClipLook& look);

private:
    // Una pasada de la cadena: aplica el shader `name` sobre `srcTex` y
    // deja el resultado en `dstRt`. `secondTex` es la segunda textura del
    // shader (curva 1D de color_grade, clip B de transition_mix) o nullptr.
    // `values` son los uniforms del bloque Params, por nombre.
    void runPass(QRhiCommandBuffer* cb, const QString& name, QRhiTexture* srcTex,
                 QRhiTexture* secondTex, QRhiTextureRenderTarget* dstRt,
                 const QVariantMap& values);
    QRhiGraphicsPipeline* pipelineFor(const QString& name,
                                      QRhiRenderPassDescriptor* rpDesc,
                                      QRhiShaderResourceBindings* srb);
    QRhiTexture* uploadTexture(const QImage& image, QRhiResourceUpdateBatch* rub);
    void ensureRenderTargets(const QSize& size);
    void destroyRenderTargets();
    bool ensurePrograms();
    QImage sourceFrame(const Clip& clip, qint64 timeUs, const QSize& size);
    static QString lookSignature(const ClipLook& look);
    static QImage buildCurveImage(const QVector<QPointF>& points);
    // Esquema de bindings (único en todo el grafo, ver shaders):
    //   0 = bloque VertParams (mat4 u_mvp, etapa vértice)
    //   1 = bloque Params del fragment shader
    //   2 = sampler u_texture / u_texA
    //   3 = sampler u_curve / u_texB
    static constexpr int kVertBlockBinding = 0;
    static constexpr int kFragBlockBinding = 1;
    static constexpr int kTex0Binding = 2;
    static constexpr int kTex1Binding = 3;
    // Búfer dinámico de uniforms: [0,64) = MVP del vértice,
    // [64,256) = bloque Params del fragmento.
    static constexpr int kUniformBufferSize = 256;
    static constexpr int kFragUniformOffset = 64;

    bool m_initialized = false;
    QString m_log;
    QString m_backendName;
    std::unique_ptr<QRhi> m_rhi;
    std::unique_ptr<QOffscreenSurface> m_glSurface;  // solo backend OpenGL
    // Instancia Vulkan propia: QRhi exige una QVulkanInstance válida
    // (inst == nullptr hace segfault en QRhi::create en Qt 6.4). Debe
    // vivir tanto como el QRhi; si create() falla no hay driver Vulkan
    // y se pasa al siguiente backend.
    std::unique_ptr<QVulkanInstance> m_vulkanInstance;
    // std::map (no QHash): QHash::detach() copia los nodos al mutar y
    // unique_ptr no es copiable; std::map sí admite valores move-only.
    std::map<QString, std::unique_ptr<ShaderProgram>> m_programs;
    QHash<QString, QRhiGraphicsPipeline*> m_pipelines;
    QRhiBuffer* m_vbo = nullptr;       // quad a pantalla completa
    QRhiBuffer* m_uniformBuffer = nullptr;
    QRhiSampler* m_sampler = nullptr;
    // Ping-pong de render targets (se recrean al cambiar el tamaño).
    QRhiTexture* m_rtTexA = nullptr;
    QRhiTexture* m_rtTexB = nullptr;
    QRhiTextureRenderTarget* m_rtA = nullptr;
    QRhiTextureRenderTarget* m_rtB = nullptr;
    QRhiRenderPassDescriptor* m_rpDesc = nullptr;
    QSize m_rtSize;
    FrameCache m_cache;
    SourceResolver m_sourceResolver;  // clip -> ruta del archivo (pool v2)
    // Recursos transitorios del fotograma en curso (texturas de origen,
    // SRBs por pasada): se destruyen al terminar el offscreen frame,
    // cuando el readback ya está completo y la GPU no los usa.
    QVector<QRhiResource*> m_frameTrash;
};

}  // namespace keakon
