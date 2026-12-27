// KeakonEdit — grafo de render GPU sobre Qt 6 RHI.
// Ver RenderGraph.h para el diseño (backend nativo por SO, mismo grafo en
// preview y exportación, shaders GLSL estilo Vulkan horneados con
// QShaderBaker).
#include "RenderGraph.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QStandardPaths>
#include <QVulkanInstance>
#include <tuple>

#include "Cache.h"
#include "Catalog.h"

namespace keakon {

// ---------------------------------------------------------------------------
// UniformLayout (std140)
// ---------------------------------------------------------------------------
namespace {
int std140Align(UniformType t) {
    switch (t) {
        case UniformType::Float:
        case UniformType::Int: return 4;
        case UniformType::Vec2: return 8;
        case UniformType::Vec3:
        case UniformType::Vec4:
        case UniformType::Mat4: return 16;
    }
    return 4;
}

int std140Size(UniformType t) {
    switch (t) {
        case UniformType::Float:
        case UniformType::Int: return 4;
        case UniformType::Vec2: return 8;
        case UniformType::Vec3: return 12;
        case UniformType::Vec4: return 16;
        case UniformType::Mat4: return 64;
    }
    return 4;
}

int alignUp(int v, int a) { return (v + a - 1) / a * a; }

void writeFloat(char* dst, float v) { memcpy(dst, &v, sizeof(float)); }
}  // namespace

void UniformLayout::compute() {
    offsets.clear();
    int cursor = 0;
    for (const UniformField& f : fields) {
        cursor = alignUp(cursor, std140Align(f.type));
        offsets.append(cursor);
        cursor += std140Size(f.type);
    }
    blockSize = alignUp(cursor, 16);
}

QByteArray UniformLayout::build(const QVariantMap& values) const {
    QByteArray data(blockSize, 0);
    char* base = data.data();
    for (int i = 0; i < fields.size(); ++i) {
        const UniformField& f = fields[i];
        const QVariant v = values.value(f.name);
        if (!v.isValid()) continue;
        char* dst = base + offsets[i];
        switch (f.type) {
            case UniformType::Float:
                writeFloat(dst, static_cast<float>(v.toDouble()));
                break;
            case UniformType::Int: {
                const int iv = v.toInt();
                memcpy(dst, &iv, sizeof(int));
                break;
            }
            case UniformType::Vec2: {
                const QVector2D vec = v.value<QVector2D>();
                writeFloat(dst, vec.x());
                writeFloat(dst + 4, vec.y());
                break;
            }
            case UniformType::Vec3: {
                const QVector3D vec = v.value<QVector3D>();
                writeFloat(dst, vec.x());
                writeFloat(dst + 4, vec.y());
                writeFloat(dst + 8, vec.z());
                break;
            }
            case UniformType::Vec4: {
                const QVector4D vec = v.value<QVector4D>();
                writeFloat(dst, vec.x());
                writeFloat(dst + 4, vec.y());
                writeFloat(dst + 8, vec.z());
                writeFloat(dst + 12, vec.w());
                break;
            }
            case UniformType::Mat4: {
                const QMatrix4x4 m = v.value<QMatrix4x4>();
                memcpy(dst, m.constData(), sizeof(float) * 16);
                break;
            }
        }
    }
    return data;
}

// ---------------------------------------------------------------------------
// Layout std140 derivado del registro de efectos: la lista de parámetros
// de cada EffectDef (en el orden del bloque Params de su .frag) es la
// única fuente de verdad del layout de uniforms. Añadir un efecto nuevo
// no exige tocar esta tabla: basta con registrarlo (ver EffectRegistry).
// ---------------------------------------------------------------------------
namespace {
UniformLayout layoutFromDef(const EffectDef& def) {
    UniformLayout layout;
    for (const EffectParamDef& p : def.params) {
        UniformType type = UniformType::Float;
        switch (p.type) {
            case EffectParamType::Float: type = UniformType::Float; break;
            case EffectParamType::Int: type = UniformType::Int; break;
            case EffectParamType::Vec2: type = UniformType::Vec2; break;
            case EffectParamType::Vec3: type = UniformType::Vec3; break;
            case EffectParamType::Vec4: type = UniformType::Vec4; break;
        }
        layout.fields.append({p.name, type});
    }
    layout.compute();
    return layout;
}
}  // namespace

// ---------------------------------------------------------------------------
// ShaderProgram (QShaderBaker + caché en disco)
// ---------------------------------------------------------------------------
QString ShaderProgram::diskCachePath(const QByteArray& source, QShader::Stage stage) {
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) +
                        QStringLiteral("/KeakonEdit/shaders");
    QDir().mkpath(dir);
    const QByteArray key = QCryptographicHash::hash(
        source + QT_VERSION_STR + (stage == QShader::VertexStage ? "|vert" : "|frag"),
        QCryptographicHash::Sha1).toHex();
    return dir + QStringLiteral("/") + QString::fromLatin1(key) + QStringLiteral(".qsb");
}

QShader ShaderProgram::bakeStage(const QByteArray& source, QShader::Stage stage,
                                 const QString& fileName, QString* error) {
    // 1. Caché en disco: el QShader serializado es válido para esta versión
    //    de Qt (la clave incluye QT_VERSION_STR).
    const QString cachePath = diskCachePath(source, stage);
    QFile cached(cachePath);
    if (cached.open(QIODevice::ReadOnly)) {
        QShader shader = QShader::fromSerialized(cached.readAll());
        if (shader.isValid()) return shader;
    }
    // 2. Horneado en tiempo de ejecución con QShaderBaker (QtShaderTools):
    //    GLSL estilo Vulkan -> SPIR-V + traducciones (HLSL, MSL, GLSL).
    //    En producción se prefiere el horneado offline con `qsb` en el
    //    build; esto es el respaldo para shaders cargados desde recursos.
    QShaderBaker baker;
    baker.setSourceString(source, stage, fileName);
    baker.setGeneratedShaderVariants({QShader::StandardShader});
    // OBLIGATORIO: sin setGeneratedShaders el QShader sale vacío e
    // inválido sin mensaje de error (Qt 6.4: "nothing is generated by
    // default"). SPIR-V para Vulkan; GLSL 150 (core, OpenGL 3.2+) para
    // el backend OpenGL de escritorio — 120/ES 100 no sirven porque
    // algunos shaders usan textureSize() (GLSL 1.30+). QRhi elige la
    // variante del backend. HLSL/DXBC para D3D12 los genera la
    // herramienta `qsb` offline, no la API runtime (ver RenderGraph.h).
    baker.setGeneratedShaders({{QShader::SpirvShader, QShaderVersion(100)},
                               {QShader::GlslShader, QShaderVersion(150)}});
    QShader shader = baker.bake();
    if (!shader.isValid()) {
        if (error) *error = baker.errorMessage();
        return shader;
    }
    QFile out(cachePath);
    if (out.open(QIODevice::WriteOnly)) out.write(shader.serialized());
    return shader;
}

bool ShaderProgram::bake(const QString& fragBase) {
    QFile vertFile(QStringLiteral(":/shaders/fullscreen.vert"));
    QFile fragFile(QStringLiteral(":/shaders/%1.frag").arg(fragBase));
    if (!vertFile.open(QIODevice::ReadOnly) || !fragFile.open(QIODevice::ReadOnly)) {
        m_log = QStringLiteral("no se pudo leer el shader :/shaders/%1").arg(fragBase);
        return false;
    }
    QString error;
    m_vertex = bakeStage(vertFile.readAll(), QShader::VertexStage,
                         QStringLiteral("fullscreen.vert"), &error);
    if (!m_vertex.isValid()) {
        m_log = QStringLiteral("vertex fullscreen.vert: %1").arg(error);
        return false;
    }
    m_fragment = bakeStage(fragFile.readAll(), QShader::FragmentStage,
                           fragBase + QStringLiteral(".frag"), &error);
    if (!m_fragment.isValid()) {
        m_log = QStringLiteral("fragment %1.frag: %2").arg(fragBase, error);
        return false;
    }
    const EffectDef* def = EffectRegistry::findByShader(fragBase);
    if (def) {
        m_fragLayout = layoutFromDef(*def);
    } else {
        m_log = QStringLiteral("shader %1 sin registrar en EffectRegistry").arg(fragBase);
        return false;
    }
    return true;
}

// ---------------------------------------------------------------------------
// FrameCache (LRU, 64 fotogramas)
// ---------------------------------------------------------------------------
QImage FrameCache::get(const QString& key) {
    if (!m_frames.contains(key)) return QImage();
    m_order.removeAll(key);
    m_order.append(key);
    return m_frames.value(key);
}

void FrameCache::put(const QString& key, const QImage& frame) {
    if (m_frames.contains(key)) {
        m_order.removeAll(key);
    } else if (m_frames.size() >= kMaxFrames) {
        const QString oldest = m_order.takeFirst();
        m_frames.remove(oldest);
    }
    m_frames.insert(key, frame);
    m_order.append(key);
}

void FrameCache::clear() {
    m_frames.clear();
    m_order.clear();
}

// ---------------------------------------------------------------------------
// RenderGraph
// ---------------------------------------------------------------------------
RenderGraph::RenderGraph(QObject* parent) : QObject(parent) {}

RenderGraph::~RenderGraph() {
    // Los recursos QRhi se destruyen ANTES que la instancia QRhi.
    qDeleteAll(m_frameTrash);
    qDeleteAll(m_pipelines);
    m_pipelines.clear();
    destroyRenderTargets();
    delete m_vbo;
    delete m_uniformBuffer;
    delete m_sampler;
    m_rhi.reset();
}

void RenderGraph::destroyRenderTargets() {
    auto destroyRt = [](QRhiTextureRenderTarget* rt) {
        if (!rt) return;
        delete rt->renderPassDescriptor();
        delete rt;
    };
    destroyRt(m_rtA);
    destroyRt(m_rtB);
    m_rtA = m_rtB = nullptr;
    delete m_rtTexA;
    delete m_rtTexB;
    m_rtTexA = m_rtTexB = nullptr;
    m_rpDesc = nullptr;
    m_rtSize = QSize();
}

bool RenderGraph::init() {
    if (m_initialized) return true;
    if (!QGuiApplication::instance()) {
        m_log = QStringLiteral("RenderGraph::init necesita QGuiApplication");
        return false;
    }

    // --- Backend RHI: D3D12 en Windows, Vulkan fuera, OpenGL de respaldo.
    // QRhi abstrae la API: el mismo grafo y los mismos shaders funcionan
    // en AMD, Intel y NVIDIA sin código por fabricante.
    struct BackendAttempt {
        QRhi::Implementation impl;
        const char* name;
    };
#ifdef Q_OS_WIN
    // Direct3D 12 existe como backend QRhi desde Qt 6.6; en Qt anterior
    // ni el enum ni QRhiD3D12InitParams existen, así que va bajo #ifdef.
    const BackendAttempt kBackends[] = {
        {QRhi::D3D12, "Direct3D 12"}, {QRhi::Vulkan, "Vulkan"},
        {QRhi::OpenGLES2, "OpenGL"},
    };
#else
    const BackendAttempt kBackends[] = {
        {QRhi::Vulkan, "Vulkan"}, {QRhi::OpenGLES2, "OpenGL"},
    };
#endif
    for (const BackendAttempt& b : kBackends) {
        QRhiInitParams* params = nullptr;
        QRhiVulkanInitParams vulkanParams;
#ifdef Q_OS_WIN
        QRhiD3D12InitParams d3d12Params;
#endif
        QRhiGles2InitParams glesParams;
        if (b.impl == QRhi::Vulkan) {
            // Vulkan necesita una QVulkanInstance válida y viva mientras
            // exista el QRhi; sin driver Vulkan, create() es false y se
            // pasa al siguiente backend (OpenGL).
            m_vulkanInstance = std::make_unique<QVulkanInstance>();
            // apiVersion 0 hace que la capa de validación se queje
            // (VUID-VkApplicationInfo-apiVersion); Vulkan 1.0 es el mínimo.
            m_vulkanInstance->setApiVersion(QVersionNumber(1, 0));
            if (!m_vulkanInstance->create()) {
                m_vulkanInstance.reset();
                continue;
            }
            vulkanParams.inst = m_vulkanInstance.get();
            params = &vulkanParams;
#ifdef Q_OS_WIN
        } else if (b.impl == QRhi::D3D12) {
            params = &d3d12Params;  // adapter == nullptr: adaptador por defecto
#endif
        } else if (b.impl == QRhi::OpenGLES2) {
            // OpenGL necesita una superficie offscreen para su contexto.
            QSurfaceFormat fmt;
            fmt.setDepthBufferSize(0);
            fmt.setStencilBufferSize(0);
            m_glSurface = std::make_unique<QOffscreenSurface>();
            m_glSurface->setFormat(fmt);
            m_glSurface->create();
            glesParams.fallbackSurface = m_glSurface.get();
            params = &glesParams;
        }
        std::unique_ptr<QRhi> rhi(QRhi::create(b.impl, params));
        if (rhi) {
            m_rhi = std::move(rhi);
            m_backendName = QString::fromLatin1(b.name);
            break;
        }
        m_glSurface.reset();
    }
    if (!m_rhi) {
        m_log = QStringLiteral("no hay backend gráfico disponible "
                               "(ni D3D12, ni Vulkan, ni OpenGL)");
        return false;
    }

    // Registro de efectos propios (incluye la plantilla de ejemplo):
    // a partir de aquí cada efecto se resuelve por id, sin tocar el motor.
    EffectRegistry::registerBuiltins();

    if (!ensurePrograms()) return false;

    // --- Quad a pantalla completa (posiciones NDC + UV).
    // UV fijas: v=0 es la fila superior de la imagen (QRhi sube el QImage
    // con la fila superior primero); el eje Y del clip space se iguala
    // entre backends con u_mvp = clipSpaceCorrMatrix().
    static const float kQuad[] = {
        // x, y, u, v
        -1.0f, -1.0f, 0.0f, 1.0f,
         1.0f, -1.0f, 1.0f, 1.0f,
        -1.0f,  1.0f, 0.0f, 0.0f,
         1.0f,  1.0f, 1.0f, 0.0f,
    };
    m_vbo = m_rhi->newBuffer(QRhiBuffer::Immutable, QRhiBuffer::VertexBuffer,
                             sizeof(kQuad));
    m_vbo->create();
    QRhiResourceUpdateBatch* rub = m_rhi->nextResourceUpdateBatch();
    rub->uploadStaticBuffer(m_vbo, 0, sizeof(kQuad), kQuad);
    QRhiCommandBuffer* cb = nullptr;
    if (m_rhi->beginOffscreenFrame(&cb) != QRhi::FrameOpSuccess) {
        m_log = QStringLiteral("no se pudo iniciar el fotograma offscreen");
        return false;
    }
    cb->resourceUpdate(rub);
    m_rhi->endOffscreenFrame();

    // --- Búfer dinámico de uniforms (256 B: [0,64) MVP, [64,256) Params).
    m_uniformBuffer = m_rhi->newBuffer(QRhiBuffer::Dynamic, QRhiBuffer::UniformBuffer,
                                       kUniformBufferSize);
    if (!m_uniformBuffer->create()) {
        m_log = QStringLiteral("no se pudo crear el búfer de uniforms");
        return false;
    }

    m_sampler = m_rhi->newSampler(QRhiSampler::Linear, QRhiSampler::Linear,
                                  QRhiSampler::None, QRhiSampler::ClampToEdge,
                                  QRhiSampler::ClampToEdge);
    if (!m_sampler->create()) {
        m_log = QStringLiteral("no se pudo crear el sampler");
        return false;
    }

    m_initialized = true;
    return true;
}

bool RenderGraph::ensurePrograms() {
    static const char* kPrograms[] = {
        "color_grade", "glitch", "pixel", "shake", "wave",
        "vhs", "chroma", "mask", "transition_mix", "EXAMPLE_effect_template",
    };
    for (const char* name : kPrograms) {
        if (m_programs.find(QString::fromLatin1(name)) != m_programs.end()) continue;
        auto prog = std::make_unique<ShaderProgram>();
        if (!prog->bake(QString::fromLatin1(name))) {
            m_log = prog->log();
            return false;
        }
        // operator[] + move-assign: válido con valores move-only.
        m_programs[QString::fromLatin1(name)] = std::move(prog);
    }
    return true;
}

void RenderGraph::ensureRenderTargets(const QSize& size) {
    if (m_rtTexA && m_rtSize == size) return;
    // Al recrear los targets, los pipelines cacheados quedan inválidos
    // (apuntan al descriptor de render pass anterior): se descartan.
    qDeleteAll(m_pipelines);
    m_pipelines.clear();
    destroyRenderTargets();

    auto makeRt = [this](const QSize& s) {
        // UsedAsTransferSource: el readback copia la textura a un búfer
        // (TRANSFER_SRC_OPTIMAL); sin este flag Vulkan rechaza la copia
        // (VUID-vkCmdCopyImageToBuffer-srcImage-00186). Existe desde
        // Qt 6.4; en D3D12/OpenGL no tiene efecto.
        QRhiTexture* tex = m_rhi->newTexture(
            QRhiTexture::RGBA8, s, 1,
            QRhiTexture::RenderTarget | QRhiTexture::UsedAsTransferSource);
        tex->create();
        QRhiTextureRenderTargetDescription desc;
        desc.setColorAttachments({QRhiColorAttachment(tex)});
        QRhiTextureRenderTarget* rt = m_rhi->newTextureRenderTarget(desc);
        QRhiRenderPassDescriptor* rp = rt->newCompatibleRenderPassDescriptor();
        rt->setRenderPassDescriptor(rp);
        return std::pair<QRhiTexture*, QRhiTextureRenderTarget*>(tex, rt);
    };
    std::tie(m_rtTexA, m_rtA) = makeRt(size);
    std::tie(m_rtTexB, m_rtB) = makeRt(size);
    // Un solo descriptor de render pass (mismo formato en ambos targets).
    m_rpDesc = m_rtA->renderPassDescriptor();
    m_rtSize = size;
}

QRhiGraphicsPipeline* RenderGraph::pipelineFor(const QString& name,
                                               QRhiRenderPassDescriptor* rpDesc,
                                               QRhiShaderResourceBindings* srb) {
    if (m_pipelines.contains(name)) return m_pipelines.value(name);
    auto it = m_programs.find(name);
    const ShaderProgram* prog = it != m_programs.end() ? it->second.get() : nullptr;
    if (!prog) return nullptr;

    QRhiGraphicsPipeline* ps = m_rhi->newGraphicsPipeline();
    ps->setShaderStages({
        {QRhiShaderStage::Vertex, prog->vertexShader()},
        {QRhiShaderStage::Fragment, prog->fragmentShader()},
    });
    // Qt 6.4: el pipeline NO se puede crear sin SRB ("Cannot build a
    // graphics pipeline without QRhiShaderResourceBindings"). El SRB que
    // se pasa aquí define el layout; en cada pasada se dibuja con otro
    // SRB de mismo layout (otra textura) vía setShaderResources().
    ps->setShaderResourceBindings(srb);
    QRhiVertexInputLayout inputLayout;
    inputLayout.setBindings({{4 * sizeof(float)}});
    // QRhiVertexInputAttribute(binding, location, formato, offset):
    // el primer argumento es el binding, no la location.
    inputLayout.setAttributes({
        {0, 0, QRhiVertexInputAttribute::Float2, 0},
        {0, 1, QRhiVertexInputAttribute::Float2, 2 * sizeof(float)},
    });
    ps->setVertexInputLayout(inputLayout);
    ps->setRenderPassDescriptor(rpDesc);
    ps->setTopology(QRhiGraphicsPipeline::TriangleStrip);
    ps->setCullMode(QRhiGraphicsPipeline::None);
    ps->setDepthTest(false);
    ps->setDepthWrite(false);
    ps->setSampleCount(1);
    if (!ps->create()) {
        delete ps;
        return nullptr;
    }
    m_pipelines.insert(name, ps);
    return ps;
}

QRhiTexture* RenderGraph::uploadTexture(const QImage& image,
                                        QRhiResourceUpdateBatch* rub) {
    QRhiTexture* tex = m_rhi->newTexture(QRhiTexture::RGBA8, image.size());
    tex->create();
    rub->uploadTexture(tex, image.convertToFormat(QImage::Format_RGBA8888));
    m_frameTrash.append(tex);
    return tex;
}

void RenderGraph::runPass(QRhiCommandBuffer* cb, const QString& name,
                          QRhiTexture* srcTex, QRhiTexture* secondTex,
                          QRhiTextureRenderTarget* dstRt,
                          const QVariantMap& values) {
    auto progIt = m_programs.find(name);
    const ShaderProgram* prog =
        progIt != m_programs.end() ? progIt->second.get() : nullptr;
    if (!prog) return;

    // Búfer de uniforms: MVP del vértice + bloque Params del fragmento.
    QRhiResourceUpdateBatch* rub = m_rhi->nextResourceUpdateBatch();
    const QMatrix4x4 mvp = m_rhi->clipSpaceCorrMatrix();
    rub->updateDynamicBuffer(m_uniformBuffer, 0, sizeof(float) * 16, mvp.constData());
    const QByteArray fragData = prog->fragmentLayout().build(values);
    if (!fragData.isEmpty()) {
        rub->updateDynamicBuffer(m_uniformBuffer, kFragUniformOffset,
                                 fragData.size(), fragData.constData());
    }

    // Shader resource bindings (se crean por pasada: la textura cambia).
    // Se construyen ANTES que el pipeline: en Qt 6.4 el pipeline toma su
    // layout del SRB en create() y no se puede crear sin él.
    QRhiShaderResourceBindings* srb = m_rhi->newShaderResourceBindings();
    const QRhiShaderResourceBinding vertBlock =
        QRhiShaderResourceBinding::uniformBuffer(
            kVertBlockBinding, QRhiShaderResourceBinding::VertexStage,
            m_uniformBuffer, 0, sizeof(float) * 16);
    const QRhiShaderResourceBinding fragBlock =
        QRhiShaderResourceBinding::uniformBuffer(
            kFragBlockBinding, QRhiShaderResourceBinding::FragmentStage,
            m_uniformBuffer, kFragUniformOffset,
            static_cast<quint32>(prog->fragmentLayout().blockSize));
    const QRhiShaderResourceBinding tex0 =
        QRhiShaderResourceBinding::sampledTexture(
            kTex0Binding, QRhiShaderResourceBinding::FragmentStage, srcTex, m_sampler);
    if (secondTex) {
        const QRhiShaderResourceBinding tex1 =
            QRhiShaderResourceBinding::sampledTexture(
                kTex1Binding, QRhiShaderResourceBinding::FragmentStage, secondTex,
                m_sampler);
        srb->setBindings({vertBlock, fragBlock, tex0, tex1});
    } else {
        srb->setBindings({vertBlock, fragBlock, tex0});
    }
    srb->create();
    m_frameTrash.append(srb);

    QRhiGraphicsPipeline* ps = pipelineFor(name, dstRt->renderPassDescriptor(), srb);
    if (!ps) return;

    cb->beginPass(dstRt, QColor(0, 0, 0, 255), {1.0f, 0}, rub);
    cb->setGraphicsPipeline(ps);
    cb->setViewport(QRhiViewport(0, 0, static_cast<float>(dstRt->pixelSize().width()),
                                 static_cast<float>(dstRt->pixelSize().height())));
    cb->setShaderResources(srb);
    const QRhiCommandBuffer::VertexInput vbufBinding(m_vbo, 0);
    cb->setVertexInput(0, 1, &vbufBinding);
    cb->draw(4);
    cb->endPass();
}

QString RenderGraph::lookSignature(const ClipLook& look) {
    const LumetriParams& l = look.lumetri;
    QString curve;
    if (l.useCurve) {
        for (const QPointF& p : l.curve) curve += QString::number(p.x(), 'f', 3) + "," +
                                                  QString::number(p.y(), 'f', 3) + ";";
    }
    return QStringLiteral("e%1|t%2|ti%3|b%4|c%5|s%6|hi%7|sh%8|w%9|bl%10|v%11|curve:%12|"
                          "mask:%13,%14,%15,%16,%17,%18,%19,%20|"
                          "chroma:%21,%22,%23,%24,%25|amt:%26")
        .arg(l.exposure, 0, 'f', 3).arg(l.temperature, 0, 'f', 3)
        .arg(l.tint, 0, 'f', 3).arg(l.brightness, 0, 'f', 3)
        .arg(l.contrast, 0, 'f', 3).arg(l.saturation, 0, 'f', 3)
        .arg(l.highlights, 0, 'f', 3).arg(l.shadows, 0, 'f', 3)
        .arg(l.whites, 0, 'f', 3).arg(l.blacks, 0, 'f', 3)
        .arg(l.vignette, 0, 'f', 3).arg(curve)
        .arg(look.mask.enabled ? 1 : 0).arg(look.mask.shape)
        .arg(look.mask.center.x(), 0, 'f', 3).arg(look.mask.center.y(), 0, 'f', 3)
        .arg(look.mask.size.width(), 0, 'f', 3).arg(look.mask.size.height(), 0, 'f', 3)
        .arg(look.mask.feather, 0, 'f', 3).arg(look.mask.invert ? 1 : 0)
        .arg(look.chroma.enabled ? 1 : 0).arg(look.chroma.keyColor.name())
        .arg(look.chroma.tolerance, 0, 'f', 3).arg(look.chroma.smooth, 0, 'f', 3)
        .arg(look.chroma.spill, 0, 'f', 3).arg(look.effectAmount, 0, 'f', 3);
}

// Firma de los keyframes de efecto: sin ella, editar un keyframe no
// invalidaría la caché de fotogramas y se devolvería un fotograma viejo.
// Se ordenan las claves para que la firma no dependa del orden de QHash.
QString keyframesSignature(const Clip& clip, const ClipLook& look) {
    QString sig;
    QStringList names = look.effectKeyframes.keys();
    names.sort();
    for (const QString& name : names) {
        sig += name + QLatin1Char(':');
        for (const ParamKeyframe& kf : look.effectKeyframes.value(name)) {
            sig += QString::number(kf.timeUs) + QLatin1Char('=') +
                   kf.value.toString() + QLatin1Char(';');
        }
    }
    QStringList clipNames = clip.keyframes.keys();
    clipNames.sort();
    for (const QString& name : clipNames) {
        if (!name.startsWith(QStringLiteral("effect."))) continue;
        sig += name + QLatin1Char(':');
        for (const keakon::Keyframe& kf : clip.keyframes.value(name).keyframes()) {
            sig += QString::number(kf.timeUs) + QLatin1Char('=') +
                   QString::number(kf.value, 'f', 6) + QLatin1Char(',') +
                   QString::number(kf.easing.leftX, 'f', 3) + QLatin1Char(',') +
                   QString::number(kf.easing.leftY, 'f', 3) + QLatin1Char(',') +
                   QString::number(kf.easing.rightX, 'f', 3) + QLatin1Char(',') +
                   QString::number(kf.easing.rightY, 'f', 3) + QLatin1Char(';');
        }
    }
    return sig;
}

QString RenderGraph::frameKey(const Clip& clip, qint64 timeUs, const QSize& size,
                              const ClipLook& look) {
    // La clave debe incluir TODO lo que cambia los píxeles del fotograma:
    // sin filterId/effectId, dos renders del mismo clip con distinto
    // filtro colisionaban y el segundo devolvía el fotograma del primero.
    // speed/inUs/outUs/reverse/freeze cambian el fotograma de origen.
    return QStringLiteral("%1|%2|%3|%4x%5|%6|kf:%7|f:%8|e:%9|t:%10|sp:%11|in:%12|out:%13|r:%14|fr:%15")
        .arg(clip.id, clip.materialId, QString::number(timeUs))
        .arg(size.width()).arg(size.height()).arg(lookSignature(look))
        .arg(keyframesSignature(clip, look))
        .arg(clip.filterId, clip.effectId, clip.transitionId)
        .arg(clip.speed, 0, 'f', 3)
        .arg(clip.inUs).arg(clip.outUs)
        .arg(clip.reverse ? 1 : 0).arg(clip.freeze ? 1 : 0);
}

QImage RenderGraph::buildCurveImage(const QVector<QPointF>& points) {
    QImage img(256, 1, QImage::Format_RGB888);
    if (points.isEmpty()) {
        for (int x = 0; x < 256; ++x) img.setPixel(x, 0, qRgb(x, x, x));
        return img;
    }
    QVector<QPointF> pts = points;
    std::sort(pts.begin(), pts.end(),
              [](const QPointF& a, const QPointF& b) { return a.x() < b.x(); });
    for (int x = 0; x < 256; ++x) {
        const double in = x / 255.0;
        double out = in;
        if (in <= pts.first().x()) {
            out = pts.first().y();
        } else if (in >= pts.last().x()) {
            out = pts.last().y();
        } else {
            for (int i = 0; i + 1 < pts.size(); ++i) {
                if (in >= pts[i].x() && in <= pts[i + 1].x()) {
                    const double t = (in - pts[i].x()) /
                                     qMax(pts[i + 1].x() - pts[i].x(), 1e-6);
                    out = pts[i].y() + t * (pts[i + 1].y() - pts[i].y());
                    break;
                }
            }
        }
        const int v = qBound(0, qRound(out * 255.0), 255);
        img.setPixel(x, 0, qRgb(v, v, v));
    }
    return img;
}

// --- Conversión del Clip v2 (Project.h) al look del grafo ---
// El clip guarda su propio Lumetri/chroma/máscara (escalas v2 de Color.h);
// el shader trabaja con escalas normalizadas, así que se convierten aquí.
// Lo NO cubierto por color_grade.frag en v1 (queda para v2 del shader):
// vibrance, fadedFilm, ruedas de color, HSL secundario, LUTs (.cube) y
// curvas por canal (solo la curva master). El resto de la etapa Basic sí.
namespace {
LumetriParams lumetriFromClip(const keakon::Lumetri& l) {
    LumetriParams p;
    p.exposure = static_cast<float>(l.exposure);            // EV, directo
    p.temperature = static_cast<float>(l.temperature / 100.0);
    p.tint = static_cast<float>(l.tint / 100.0);
    p.brightness = 0.0f;  // sin equivalente en el Lumetri v2
    p.contrast = static_cast<float>(1.0 + l.contrast / 100.0);
    p.saturation = static_cast<float>(1.0 + l.saturation / 100.0);
    p.highlights = static_cast<float>(l.highlights / 100.0);
    p.shadows = static_cast<float>(l.shadows / 100.0);
    p.whites = static_cast<float>(l.whites / 100.0);
    p.blacks = static_cast<float>(l.blacks / 100.0);
    p.vignette = static_cast<float>(l.vignette.amount / 100.0);
    if (!l.curves.master.empty()) {
        p.useCurve = true;
        for (const keakon::CurvePoint& cp : l.curves.master) {
            p.curve.append(QPointF(cp.x, cp.y));
        }
    }
    return p;
}

ChromaParams chromaFromClip(const ChromaKey& k) {
    ChromaParams p;
    p.enabled = k.enabled;
    p.keyColor = QColor(k.color);
    p.tolerance = static_cast<float>(k.tolerance / 100.0);
    p.smooth = static_cast<float>(k.smoothness / 100.0);
    p.spill = 0.5f;
    return p;
}

MaskParams maskFromClip(const Mask& m) {
    MaskParams p;
    p.enabled = m.shape != "none";
    p.shape = m.shape == "circle" ? 1 : (m.shape == "ellipse" ? 2 : 0);
    p.feather = static_cast<float>(m.feather / 100.0);
    p.invert = m.invert;
    return p;
}

// Look efectivo: el ClipLook del panel manda cuando está activo; si no,
// mandan los ajustes guardados en el propio clip (v2).
ClipLook effectiveLook(const Clip& clip, const ClipLook& look) {
    ClipLook eff = look;
    if (look.lumetri.isIdentity() && !clip.lumetri.isIdentity()) {
        eff.lumetri = lumetriFromClip(clip.lumetri);
    }
    if (!look.chroma.enabled && clip.chromaKey.enabled) {
        eff.chroma = chromaFromClip(clip.chromaKey);
    }
    if (!look.mask.enabled && clip.mask.shape != "none") {
        eff.mask = maskFromClip(clip.mask);
    }
    return eff;
}
}  // namespace

QImage RenderGraph::sourceFrame(const Clip& clip, qint64 timeUs, const QSize& size) {
    // La ruta del medio se resuelve con el SourceResolver (el Clip v2 solo
    // guarda materialId; el archivo vive en el pool del Project).
    const QString path = m_sourceResolver ? m_sourceResolver(clip) : QString();
    if (path.isEmpty()) return QImage();
    // Tiempo de origen dentro del material: punto de entrada + tiempo
    // local remapeado por la velocidad; freeze congela en inUs y reverse
    // recorre hacia atrás desde el punto de salida.
    const qint64 localUs = qMax<qint64>(0, timeUs - clip.startUs);
    qint64 srcUs = clip.inUs;
    if (!clip.freeze) {
        const double speed = clip.speed > 0.0 ? clip.speed : 1.0;
        const qint64 elapsed = static_cast<qint64>(localUs / speed);
        if (clip.reverse) {
            const qint64 endUs = clip.outUs > 0 ? clip.outUs : clip.inUs + clip.durationUs;
            srcUs = endUs - elapsed;
        } else {
            srcUs = clip.inUs + elapsed;
        }
    }
    srcUs = qMax<qint64>(0, srcUs);
    // Fotograma en bruto: el filtro lo aplica el shader, no FFmpeg, para que
    // la cadena GPU sea la única fuente de verdad del color.
    return Cache::thumbFor(path, srcUs, size, clip.filterId, false);
}

QImage RenderGraph::renderFrame(const Clip& clip, qint64 timeUs,
                                const QSize& targetSize, const ClipLook& look) {
    QImage empty;
    if (!m_initialized || !targetSize.isValid() || targetSize.isEmpty()) return empty;

    const ClipLook effLook = effectiveLook(clip, look);
    const QString key = frameKey(clip, timeUs, targetSize, effLook);
    if (m_cache.contains(key)) return m_cache.get(key);

    QImage srcImage = sourceFrame(clip, timeUs, targetSize);
    if (srcImage.isNull()) return empty;

    // --- Construir la lista de pasadas (orden fijo, ver .h) ---
    struct PassSpec {
        QString shader;
        QVariantMap values;
    };
    QVector<PassSpec> passes;

    const Filter* filter = nullptr;
    for (const Filter& f : filters()) {
        if (QString::fromStdString(f.id) == clip.filterId) { filter = &f; break; }
    }
    if (filter && filter->id != "original") {
        passes.append({"color_grade",
                       {{"u_exposure", 0.0f}, {"u_temperature", 0.0f},
                        {"u_brightness", static_cast<float>(filter->brightness)},
                        {"u_contrast", static_cast<float>(filter->contrast)},
                        {"u_saturation", static_cast<float>(filter->saturation)},
                        {"u_useCurve", 0.0f}}});
    }

    // --- Paso 2: efecto del catálogo (resuelto desde el registro) ---
    // Cada efecto = shader GLSL + parámetros + keyframes (ver
    // EffectRegistry.h). Añadir un efecto nuevo no exige tocar este código:
    // basta con registrarlo. Los efectos "ffmpeg" y "overlay" no están en
    // el registro y se saltan aquí (los aplica FFmpeg / la UI).
    const QString effectId = clip.effectId;
    const float tSec = static_cast<float>(timeUs / 1000000.0);
    const float amount = effLook.effectAmount;
    if (const EffectDef* def = EffectRegistry::find(effectId)) {
        QVariantMap overrides;
        // Convención del motor: u_time y u_amount se rellenan siempre.
        overrides.insert(QStringLiteral("u_time"), tSec);
        overrides.insert(QStringLiteral("u_amount"), amount);
        // El chroma key toma sus parámetros del panel del usuario.
        if (effectId == "chroma" && effLook.chroma.enabled) {
            const ChromaParams& ch = effLook.chroma;
            overrides.insert(QStringLiteral("u_keyColor"),
                             QVector3D(ch.keyColor.redF(), ch.keyColor.greenF(),
                                       ch.keyColor.blueF()));
            overrides.insert(QStringLiteral("u_tolerance"), ch.tolerance);
            overrides.insert(QStringLiteral("u_smooth"), ch.smooth);
            overrides.insert(QStringLiteral("u_spill"), ch.spill);
        }
        QVariantMap values =
            EffectRegistry::evaluate(*def, effLook.effectKeyframes, timeUs, overrides);
        // Keyframes guardados en el clip ("effect.<param>", tiempos locales
        // al clip): se evalúan con el easing Bézier de KeyframeTrack y
        // mandan sobre los keyframes del ClipLook para ese parámetro.
        const qint64 localUs = qMax<qint64>(0, timeUs - clip.startUs);
        for (auto it = clip.keyframes.constBegin(); it != clip.keyframes.constEnd(); ++it) {
            if (!it.key().startsWith(QStringLiteral("effect."))) continue;
            const QString param = it.key().mid(7);
            if (values.contains(param)) {
                values.insert(param, it.value().interpolate(localUs));
            }
        }
        passes.append({def->shaderFile, values});
    }

    const LumetriParams& lum = effLook.lumetri;
    const bool lumetriActive = !lum.isIdentity();
    if (lumetriActive) {
        passes.append({"color_grade",
                       {{"u_exposure", lum.exposure},
                        {"u_temperature", lum.temperature},
                        {"u_tint", lum.tint},
                        {"u_brightness", lum.brightness},
                        {"u_contrast", lum.contrast},
                        {"u_saturation", lum.saturation},
                        {"u_highlights", lum.highlights},
                        {"u_shadows", lum.shadows},
                        {"u_whites", lum.whites},
                        {"u_blacks", lum.blacks},
                        {"u_vignette", lum.vignette},
                        {"u_useCurve", lum.useCurve ? 1.0f : 0.0f}}});
    }

    if (effLook.mask.enabled && effectId != "mask-circle" && effectId != "mask-rect") {
        const MaskParams& m = effLook.mask;
        passes.append({"mask",
                       {{"u_shape", m.shape},
                        {"u_center", QVector2D(static_cast<float>(m.center.x()),
                                               static_cast<float>(m.center.y()))},
                        {"u_size", QVector2D(static_cast<float>(m.size.width()),
                                             static_cast<float>(m.size.height()))},
                        {"u_feather", m.feather},
                        {"u_invert", m.invert ? 1.0f : 0.0f}}});
    }

    // Sin pasadas: el fotograma de origen ya es el resultado.
    if (passes.isEmpty()) {
        m_cache.put(key, srcImage);
        return srcImage;
    }

    // --- Un solo fotograma offscreen con todas las pasadas ---
    ensureRenderTargets(targetSize);
    QRhiCommandBuffer* cb = nullptr;
    if (m_rhi->beginOffscreenFrame(&cb) != QRhi::FrameOpSuccess) return empty;

    QRhiResourceUpdateBatch* uploadRub = m_rhi->nextResourceUpdateBatch();
    QRhiTexture* srcTex = uploadTexture(srcImage, uploadRub);
    // Textura de curva 1D: color_grade declara u_curve en el binding 3,
    // así que SIEMPRE hay que enlazar una textura ahí (identidad si no
    // hay curva); sin ella el layout del pipeline no cubre el binding y
    // Vulkan rechaza el pipeline.
    QRhiTexture* curveTex = uploadTexture(buildCurveImage(lum.curve), uploadRub);
    cb->resourceUpdate(uploadRub);

    QRhiTexture* current = srcTex;
    QRhiTextureRenderTarget* pingRt = m_rtA;
    QRhiTexture* pingTex = m_rtTexA;
    QRhiTextureRenderTarget* pongRt = m_rtB;
    QRhiTexture* pongTex = m_rtTexB;
    for (const PassSpec& p : passes) {
        QRhiTexture* second =
            p.shader == QStringLiteral("color_grade") ? curveTex : nullptr;
        runPass(cb, p.shader, current, second, pingRt, p.values);
        current = pingTex;
        std::swap(pingRt, pongRt);
        std::swap(pingTex, pongTex);
    }

    // Readback del último render target escrito (== textura `current`).
    QRhiReadbackResult readback;
    QRhiResourceUpdateBatch* rbRub = m_rhi->nextResourceUpdateBatch();
    rbRub->readBackTexture(QRhiReadbackDescription(current), &readback);
    cb->resourceUpdate(rbRub);
    m_rhi->endOffscreenFrame();

    // Recursos transitorios: la GPU ya terminó (el readback está completo).
    qDeleteAll(m_frameTrash);
    m_frameTrash.clear();

    if (readback.data.isEmpty()) return empty;
    QImage result(reinterpret_cast<const uchar*>(readback.data.constData()),
                  readback.pixelSize.width(), readback.pixelSize.height(),
                  QImage::Format_RGBA8888);
    // El readback viene en orden de framebuffer: si el backend es Y-up
    // (OpenGL), hay que voltearlo para obtener un QImage correcto.
    result = m_rhi->isYUpInFramebuffer() ? result.mirrored() : result.copy();
    m_cache.put(key, result);
    return result;
}

QImage RenderGraph::renderTransition(const Clip& clipA, const Clip& clipB,
                                     qint64 timeUs, float progress, int mode,
                                     const QSize& targetSize) {
    QImage empty;
    if (!m_initialized || !targetSize.isValid() || targetSize.isEmpty()) return empty;

    QImage imgA = sourceFrame(clipA, timeUs, targetSize);
    QImage imgB = sourceFrame(clipB, timeUs, targetSize);
    if (imgA.isNull() || imgB.isNull()) return empty;

    ensureRenderTargets(targetSize);
    QRhiCommandBuffer* cb = nullptr;
    if (m_rhi->beginOffscreenFrame(&cb) != QRhi::FrameOpSuccess) return empty;

    QRhiResourceUpdateBatch* uploadRub = m_rhi->nextResourceUpdateBatch();
    QRhiTexture* texA = uploadTexture(imgA, uploadRub);
    QRhiTexture* texB = uploadTexture(imgB, uploadRub);
    cb->resourceUpdate(uploadRub);

    runPass(cb, QStringLiteral("transition_mix"), texA, texB, m_rtA,
            {{"u_progress", progress},
             {"u_mode", mode},
             {"u_direction", QVector2D(1.0f, 0.0f)},
             {"u_feather", 0.05f}});

    QRhiReadbackResult readback;
    QRhiResourceUpdateBatch* rbRub = m_rhi->nextResourceUpdateBatch();
    rbRub->readBackTexture(QRhiReadbackDescription(m_rtTexA), &readback);
    cb->resourceUpdate(rbRub);
    m_rhi->endOffscreenFrame();

    qDeleteAll(m_frameTrash);
    m_frameTrash.clear();

    if (readback.data.isEmpty()) return empty;
    QImage result(reinterpret_cast<const uchar*>(readback.data.constData()),
                  readback.pixelSize.width(), readback.pixelSize.height(),
                  QImage::Format_RGBA8888);
    return m_rhi->isYUpInFramebuffer() ? result.mirrored() : result.copy();
}

}  // namespace keakon
