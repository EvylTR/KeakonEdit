// KeakonEdit — servidor MCP (Model Context Protocol).
#include "McpServer.h"

#include <QCoreApplication>
#include <QHostAddress>
#include <QJsonDocument>
#include <QUuid>

#include <cstdio>
#include <iostream>
#include <string>

#include "Catalog.h"
#include "ClipUtils.h"
#include "Exporter.h"
#include "MainWindow.h"

namespace {

// Ayudas para construir los esquemas de las herramientas.
QJsonObject schema(const QStringList& required,
                   const QJsonObject& properties) {
    QJsonObject s;
    s["type"] = "object";
    s["properties"] = properties;
    QJsonArray req;
    for (const QString& r : required) req.append(r);
    s["required"] = req;
    return s;
}
QJsonObject strProp(const QString& desc) {
    return {{"type", "string"}, {"description", desc}};
}
QJsonObject numProp(const QString& desc) {
    return {{"type", "number"}, {"description", desc}};
}
QJsonObject boolProp(const QString& desc) {
    return {{"type", "boolean"}, {"description", desc}};
}
QJsonObject toolDef(const QString& name, const QString& desc,
                    const QJsonObject& inputSchema) {
    return {{"name", name},
            {"description", desc},
            {"inputSchema", inputSchema}};
}
QJsonObject jsonParse(const QString& text, bool* ok) {
    const QJsonDocument doc = QJsonDocument::fromJson(text.toUtf8());
    if (ok) *ok = doc.isObject();
    return doc.object();
}
QString jsonString(const QJsonObject& obj) {
    return QString::fromUtf8(
        QJsonDocument(obj).toJson(QJsonDocument::Compact));
}
QString jsonString(const QJsonArray& arr) {
    return QString::fromUtf8(
        QJsonDocument(arr).toJson(QJsonDocument::Compact));
}

}  // namespace

McpServer::McpServer(MainWindow* window, QObject* parent)
    : QObject(parent), m_window(window) {}

McpServer::~McpServer() {
    stop();
}

bool McpServer::startStdio() {
    if (m_stdioActive) return true;
    m_stopStdio = false;
    m_stdioActive = true;
    // Hilo lector: bloquea en std::getline (válido en consola Windows y
    // en pipes Unix) y entrega cada línea al hilo principal por cola.
    m_stdioThread = std::thread([this] {
        std::string line;
        while (!m_stopStdio.load()) {
            if (!std::getline(std::cin, line)) break;  // EOF: el padre cerró
            const QString text = QString::fromStdString(line);
            QMetaObject::invokeMethod(
                this,
                [this, text] { processStdioLine(text); },
                Qt::QueuedConnection);
        }
    });
    m_stdioThread.detach();
    return true;
}

void McpServer::processStdioLine(const QString& line) {
    const QString trimmed = line.trimmed();
    if (trimmed.isEmpty()) return;
    bool ok = false;
    const QJsonObject request = jsonParse(trimmed, &ok);
    if (!ok) return;  // línea no JSON: se ignora
    const QJsonObject response = handleMessage(request);
    if (response.isEmpty()) return;  // notificación: sin respuesta
    std::fputs(jsonString(response).toUtf8().constData(), stdout);
    std::fputc('\n', stdout);
    std::fflush(stdout);
}

bool McpServer::startHttp(quint16 port) {
    if (m_httpServer) return true;
    m_httpServer = new QTcpServer(this);
    connect(m_httpServer, &QTcpServer::newConnection, this,
            &McpServer::onNewHttpConnection);
    // SOLO localhost: nunca 0.0.0.0 (ver advertencia en McpServer.h).
    if (!m_httpServer->listen(QHostAddress::LocalHost, port)) {
        m_httpServer->deleteLater();
        m_httpServer = nullptr;
        return false;
    }
    m_port = m_httpServer->serverPort();
    return true;
}

void McpServer::stop() {
    m_stopStdio = true;
    if (m_httpServer) {
        m_httpServer->close();
        m_httpServer->deleteLater();
        m_httpServer = nullptr;
    }
    m_sseClients.clear();
}

// --- Protocolo JSON-RPC ---
QJsonObject McpServer::handleMessage(const QJsonObject& request) {
    const QString method = request.value("method").toString();
    const QJsonValue id = request.value("id");
    const bool hasId = !id.isUndefined() && !id.isNull();
    QJsonObject response;
    response["jsonrpc"] = "2.0";
    if (hasId) response["id"] = id;

    auto error = [&](int code, const QString& message) {
        response["error"] = QJsonObject{
            {"code", code}, {"message", message}};
        return response;
    };

    if (method == "initialize") {
        QJsonObject result;
        result["protocolVersion"] = "2024-11-05";
        result["capabilities"] = QJsonObject{
            {"tools", QJsonObject{}},
            {"resources", QJsonObject{{"subscribe", false}}},
            {"prompts", QJsonObject{}}};
        result["serverInfo"] = QJsonObject{
            {"name", "keakonedit-mcp"}, {"version", "0.1.0"}};
        response["result"] = result;
        return response;
    }
    if (method == "ping") {
        response["result"] = QJsonObject{};
        return response;
    }
    if (method == "tools/list") {
        response["result"] = QJsonObject{{"tools", toolsList()}};
        return response;
    }
    if (method == "tools/call") {
        const QJsonObject params = request.value("params").toObject();
        const QString name = params.value("name").toString();
        const QJsonObject args = params.value("arguments").toObject();
        if (name.isEmpty()) return error(-32602, "Falta el nombre de la herramienta.");
        response["result"] = callTool(name, args);
        return response;
    }
    if (method == "resources/list") {
        response["result"] = QJsonObject{{"resources", resourcesList()}};
        return response;
    }
    if (method == "resources/read") {
        const QJsonObject params = request.value("params").toObject();
        const QString uri = params.value("uri").toString();
        response["result"] = readResource(uri);
        return response;
    }
    if (method == "prompts/list") {
        response["result"] = QJsonObject{{"prompts", promptsList()}};
        return response;
    }
    if (method == "prompts/get") {
        const QJsonObject params = request.value("params").toObject();
        const QString name = params.value("name").toString();
        if (name == "resumir-proyecto") {
            QJsonObject result;
            result["description"] = "Resume el proyecto abierto en KeakonEdit.";
            result["messages"] = QJsonArray{QJsonObject{
                {"role", "user"},
                {"content", QJsonObject{{"type", "text"},
                                        {"text", m_window
                                                     ? m_window->projectStateJson()
                                                     : "{}"}}}}};
            response["result"] = result;
            return response;
        }
        return error(-32602, "Prompt desconocido: " + name);
    }
    if (method.startsWith("notifications/")) {
        return QJsonObject{};  // notificación: sin respuesta
    }
    return error(-32601, "Método no implementado: " + method);
}

// --- Herramientas ---
QJsonArray McpServer::toolsList() const {
    QJsonArray tools;
    tools << toolDef("import_media",
                     "Importa un archivo de video, foto o audio al proyecto "
                     "(con probe de duración). Devuelve el id del clip.",
                     schema({"path"}, {{"path", strProp("Ruta del archivo")}}));
    tools << toolDef("create_project",
                     "Crea un proyecto nuevo y vacío.",
                     schema({}, {{"name", strProp("Nombre del proyecto")},
                                 {"format", strProp("9:16, 16:9, 1:1 o 4:5")}}));
    tools << toolDef("open_project", "Abre un proyecto .keakon.",
                     schema({"path"}, {{"path", strProp("Ruta del .keakon")}}));
    tools << toolDef("save_project", "Guarda el proyecto (ruta opcional).",
                     schema({}, {{"path", strProp("Ruta del .keakon")}}));
    tools << toolDef("list_project_state",
                     "Devuelve el estado completo del proyecto en JSON.",
                     schema({}, {}));
    tools << toolDef("list_clips",
                     "Lista todos los clips con pista, id, tipo, inicio y duración.",
                     schema({}, {}));
    tools << toolDef("add_clip",
                     "Añade un medio al proyecto (alias de import_media con "
                     "inicio opcional).",
                     schema({"path"}, {{"path", strProp("Ruta del archivo")},
                                       {"start", numProp("Inicio en segundos")}}));
    tools << toolDef("move_clip", "Mueve un clip a otro inicio.",
                     schema({"clipId", "start"},
                            {{"clipId", strProp("Id del clip")},
                             {"start", numProp("Nuevo inicio en segundos")}}));
    tools << toolDef("trim_clip", "Recorta un clip (inicio y duración).",
                     schema({"clipId", "start", "duration"},
                            {{"clipId", strProp("Id del clip")},
                             {"start", numProp("Nuevo inicio en segundos")},
                             {"duration", numProp("Nueva duración en segundos")}}));
    tools << toolDef("split_clip",
                     "Divide el clip en el instante dado (tecla S).",
                     schema({"at"}, {{"clipId", strProp("Id del clip (opcional: usa el seleccionado)")},
                                     {"at", numProp("Instante del corte en segundos")}}));
    tools << toolDef("duplicate_clip", "Duplica un clip (Ctrl+D).",
                     schema({"clipId"}, {{"clipId", strProp("Id del clip")}}));
    tools << toolDef("delete_clip", "Borra un clip (Supr).",
                     schema({"clipId"}, {{"clipId", strProp("Id del clip")}}));
    tools << toolDef("set_format", "Cambia el formato del proyecto.",
                     schema({"format"}, {{"format", strProp("9:16, 16:9, 1:1 o 4:5")}}));
    tools << toolDef("set_duration", "Cambia la duración de un clip.",
                     schema({"clipId", "duration"},
                            {{"clipId", strProp("Id del clip")},
                             {"duration", numProp("Duración en segundos")}}));
    tools << toolDef("apply_filter",
                     "Aplica uno de los 20 filtros a un clip.",
                     schema({"clipId", "filterId"},
                            {{"clipId", strProp("Id del clip")},
                             {"filterId", strProp("Id del filtro (original, cine, vintage, frio, calido, byn, neon, retro, vhs, amanecer, noche, dramatico, vivido, suave, documental, comida, viaje, retrato, faded, moody)")}}));
    tools << toolDef("apply_effect",
                     "Aplica uno de los 18 efectos a un clip.",
                     schema({"clipId", "effectId"},
                            {{"clipId", strProp("Id del clip")},
                             {"effectId", strProp("Id del efecto (none, glitch, blur, pixel, mirror, shake, zoom, wave, vhsfx, flash, zoom3d, spin, chroma, mask-circle, mask-rect, invert, edge, slowzoom)")}}));
    tools << toolDef("apply_transition",
                     "Aplica una de las 15 transiciones a un clip.",
                     schema({"clipId", "transitionId"},
                            {{"clipId", strProp("Id del clip")},
                             {"transitionId", strProp("Id de la transición (none, fade, slide, zoom, spin, glitch, wipe, black, white, curtain, blur, flash, dissolve, push, iris)")}}));
    tools << toolDef("add_text",
                     "Añade un clip de texto con uno de los 10 estilos.",
                     schema({"text"}, {{"text", strProp("Texto")},
                                       {"styleId", strProp("Id del estilo (plain, neon, tiktok, typewriter, bounce, slide, subtitle, title, outline, shadow)")},
                                       {"start", numProp("Inicio en segundos")},
                                       {"duration", numProp("Duración en segundos")}}));
    tools << toolDef("set_speed", "Cambia la velocidad de un clip (0.25–4).",
                     schema({"clipId", "speed"},
                            {{"clipId", strProp("Id del clip")},
                             {"speed", numProp("Velocidad, 1.0 = normal")}}));
    tools << toolDef("set_volume", "Cambia el volumen de una pista (0–2).",
                     schema({"track", "volume"},
                            {{"track", numProp("Índice de pista: 0 Texto, 1 Overlay, 2 Video, 3 Voz/Audio, 4 Música")},
                             {"volume", numProp("Volumen, 1.0 = original")}}));
    tools << toolDef("set_lumetri",
                     "Ajusta color de un clip: brillo, contraste, saturación, temperatura.",
                     schema({"clipId"},
                            {{"clipId", strProp("Id del clip")},
                             {"brightness", numProp("Brillo -1..1")},
                             {"contrast", numProp("Contraste 0..2")},
                             {"saturation", numProp("Saturación 0..2")},
                             {"temperature", numProp("Temperatura -1..1")}}));
    tools << toolDef("set_chroma_key",
                     "Activa el chroma key en un clip (color y tolerancia).",
                     schema({"clipId", "color"},
                            {{"clipId", strProp("Id del clip")},
                             {"color", strProp("Color hex, p. ej. #00FF00")},
                             {"tolerance", numProp("Tolerancia 0..1")}}));
    tools << toolDef("set_mask", "Aplica una máscara a un clip.",
                     schema({"clipId", "maskId"},
                            {{"clipId", strProp("Id del clip")},
                             {"maskId", strProp("mask-circle o mask-rect")}}));
    tools << toolDef("play", "Reproduce desde el cabezal.", schema({}, {}));
    tools << toolDef("pause", "Pausa la reproducción.", schema({}, {}));
    tools << toolDef("seek", "Mueve el cabezal a un instante.",
                     schema({"seconds"}, {{"seconds", numProp("Segundos")}}));
    tools << toolDef("export_mp4",
                     "Exporta el proyecto a MP4 en segundo plano (cola). "
                     "Devuelve el id del trabajo; el progreso llega por el "
                     "diálogo de exportación.",
                     schema({"outputPath"},
                            {{"outputPath", strProp("Ruta del MP4 de salida")},
                             {"resolution", strProp("720p o 1080p")},
                             {"format", strProp("9:16, 16:9, 1:1 o 4:5 (opcional)")}}));
    return tools;
}

QJsonObject McpServer::toolResult(const QString& text, bool isError) {
    QJsonObject result;
    result["content"] = QJsonArray{QJsonObject{
        {"type", "text"}, {"text", text}}};
    if (isError) result["isError"] = true;
    return result;
}

QJsonObject McpServer::toolError(const QString& message) {
    return toolResult("Error: " + message, true);
}

QJsonObject McpServer::callTool(const QString& name, const QJsonObject& args) {
    if (!m_window)
        return toolError("Sin ventana principal: el servidor MCP no está "
                         "conectado al editor.");
    auto needStr = [&](const QString& key, QString* out) {
        if (!args.contains(key)) return false;
        *out = args.value(key).toString();
        return !out->isEmpty();
    };
    auto num = [&](const QString& key, double fallback) {
        return args.contains(key) ? args.value(key).toDouble() : fallback;
    };

    if (name == "import_media" || name == "add_clip") {
        QString path;
        if (!needStr("path", &path)) return toolError("Falta 'path'.");
        const QString clipId = m_window->importMediaFile(path);
        if (clipId.isEmpty())
            return toolError("No se pudo importar: " + path);
        if (args.contains("start"))
            m_window->moveClip(clipId, num("start", 0.0));
        return toolResult(jsonString(QJsonObject{
            {"clipId", clipId}, {"path", path}}));
    }
    if (name == "create_project") {
        Project p = Project::empty();
        p.name = args.value("name").toString("Sin título");
        const QString format = args.value("format").toString("9:16");
        if (format == "9:16" || format == "16:9" || format == "1:1" ||
            format == "4:5")
            p.format = format;
        m_window->setProject(p);
        return toolResult(jsonString(
            QJsonObject{{"name", p.name}, {"format", p.format}}));
    }
    if (name == "open_project") {
        QString path;
        if (!needStr("path", &path)) return toolError("Falta 'path'.");
        bool ok = false;
        Project p = Project::load(path, &ok);
        if (!ok) return toolError("No se pudo abrir: " + path);
        m_window->setProject(p);
        return toolResult("Proyecto abierto: " + p.name);
    }
    if (name == "save_project") {
        if (args.contains("path")) {
            const QString path = args.value("path").toString();
            if (!m_window->project().save(path))
                return toolError("No se pudo guardar en: " + path);
            return toolResult("Proyecto guardado en: " + path);
        }
        if (!m_window->saveCurrentProject())
            return toolError("No se pudo guardar el proyecto.");
        return toolResult("Proyecto guardado.");
    }
    if (name == "list_project_state") {
        return toolResult(m_window->projectStateJson());
    }
    if (name == "list_clips") {
        QJsonArray clips;
        const Project& project = m_window->project();
        for (int ti = 0; ti < project.tracks.size(); ++ti) {
            for (int ci = 0; ci < project.tracks[ti].clips.size(); ++ci) {
                const Clip& c = project.tracks[ti].clips[ci];
                clips.append(QJsonObject{
                    {"track", ti},
                    {"trackKind", project.tracks[ti].kind},
                    {"index", ci},
                    {"id", c.id},
                    {"materialId", c.materialId},
                    {"name", c.name},
                    {"type", c.type},
                    {"source", keakon::clipSource(project, c)},
                    {"start", keakon::clipStartSec(c)},
                    {"duration", keakon::clipDurationSec(c)},
                    {"filterId", c.filterId},
                    {"effectId", c.effectId},
                    {"transitionId", c.transitionId},
                    {"speed", c.speed}});
            }
        }
        return toolResult(jsonString(clips));
    }
    if (name == "move_clip") {
        QString clipId;
        if (!needStr("clipId", &clipId)) return toolError("Falta 'clipId'.");
        if (!m_window->moveClip(clipId, num("start", 0.0)))
            return toolError("No se pudo mover el clip: " + clipId);
        return toolResult("Clip movido: " + clipId);
    }
    if (name == "trim_clip") {
        QString clipId;
        if (!needStr("clipId", &clipId)) return toolError("Falta 'clipId'.");
        if (!m_window->trimClip(clipId, num("start", 0.0),
                                num("duration", 1.0)))
            return toolError("No se pudo recortar el clip: " + clipId);
        return toolResult("Clip recortado: " + clipId);
    }
    if (name == "split_clip") {
        QString clipId = args.value("clipId").toString();
        if (!clipId.isEmpty() && !m_window->selectClip(clipId))
            return toolError("Clip no encontrado: " + clipId);
        m_window->seek(num("at", 0.0));
        m_window->splitSelected();
        return toolResult("Clip dividido en " +
                          QString::number(num("at", 0.0), 'f', 2) + " s.");
    }
    if (name == "duplicate_clip") {
        QString clipId;
        if (!needStr("clipId", &clipId)) return toolError("Falta 'clipId'.");
        if (!m_window->selectClip(clipId))
            return toolError("Clip no encontrado: " + clipId);
        m_window->duplicateSelected();
        return toolResult("Clip duplicado: " + clipId);
    }
    if (name == "delete_clip") {
        QString clipId;
        if (!needStr("clipId", &clipId)) return toolError("Falta 'clipId'.");
        if (!m_window->selectClip(clipId))
            return toolError("Clip no encontrado: " + clipId);
        m_window->deleteSelected();
        return toolResult("Clip borrado: " + clipId);
    }
    if (name == "set_format") {
        const QString format = args.value("format").toString();
        if (format != "9:16" && format != "16:9" && format != "1:1" &&
            format != "4:5")
            return toolError("Formato no válido: " + format);
        Project p = m_window->project();
        p.format = format;
        m_window->setProject(p);
        return toolResult("Formato: " + format);
    }
    if (name == "set_duration") {
        QString clipId;
        if (!needStr("clipId", &clipId)) return toolError("Falta 'clipId'.");
        if (!m_window->setClipDuration(clipId, num("duration", 0.0)))
            return toolError("No se pudo cambiar la duración: " + clipId);
        return toolResult("Duración actualizada: " + clipId);
    }
    if (name == "apply_filter") {
        QString clipId, filterId;
        if (!needStr("clipId", &clipId) || !needStr("filterId", &filterId))
            return toolError("Faltan 'clipId' o 'filterId'.");
        if (!keakon::findFilter(filterId.toStdString()))
            return toolError("Filtro desconocido: " + filterId);
        if (!m_window->applyFilterToClip(clipId, filterId))
            return toolError("No se pudo aplicar el filtro (¿clip de "
                             "texto/audio? Los filtros no aplican ahí).");
        return toolResult("Filtro aplicado: " + filterId);
    }
    if (name == "apply_effect") {
        QString clipId, effectId;
        if (!needStr("clipId", &clipId) || !needStr("effectId", &effectId))
            return toolError("Faltan 'clipId' o 'effectId'.");
        if (!keakon::findEffect(effectId.toStdString()))
            return toolError("Efecto desconocido: " + effectId);
        if (!m_window->applyEffectToClip(clipId, effectId))
            return toolError("No se pudo aplicar el efecto: " + clipId);
        return toolResult("Efecto aplicado: " + effectId);
    }
    if (name == "apply_transition") {
        QString clipId, transitionId;
        if (!needStr("clipId", &clipId) ||
            !needStr("transitionId", &transitionId))
            return toolError("Faltan 'clipId' o 'transitionId'.");
        if (!keakon::findTransition(transitionId.toStdString()))
            return toolError("Transición desconocida: " + transitionId);
        if (!m_window->applyTransitionToClip(clipId, transitionId))
            return toolError("No se pudo aplicar la transición: " + clipId);
        return toolResult("Transición aplicada: " + transitionId);
    }
    if (name == "add_text") {
        QString text;
        if (!needStr("text", &text)) return toolError("Falta 'text'.");
        const QString styleId = args.value("styleId").toString("plain");
        if (!keakon::findTextStyle(styleId.toStdString()))
            return toolError("Estilo de texto desconocido: " + styleId);
        const QString clipId = m_window->addTextClip(
            text, styleId, num("start", 0.0), num("duration", 3.0));
        if (clipId.isEmpty()) return toolError("No se pudo añadir el texto.");
        return toolResult(jsonString(
            QJsonObject{{"clipId", clipId}, {"styleId", styleId}}));
    }
    if (name == "set_speed") {
        QString clipId;
        if (!needStr("clipId", &clipId)) return toolError("Falta 'clipId'.");
        if (!m_window->setClipSpeed(clipId, num("speed", 1.0)))
            return toolError("Velocidad no válida (0.25–4) o clip no "
                             "encontrado: " + clipId);
        return toolResult("Velocidad actualizada: " + clipId);
    }
    if (name == "set_volume") {
        const int track = static_cast<int>(num("track", -1));
        if (track < 0 || track > 4)
            return toolError("Pista no válida (0–4).");
        m_window->setTrackVolume(track, num("volume", 1.0));
        return toolResult(QString("Volumen de la pista %1 actualizado.").arg(track));
    }
    if (name == "set_lumetri") {
        QString clipId;
        if (!needStr("clipId", &clipId)) return toolError("Falta 'clipId'.");
        if (!m_window->setClipLumetri(clipId, num("brightness", 0.0),
                                      num("contrast", 1.0),
                                      num("saturation", 1.0),
                                      num("temperature", 0.0)))
            return toolError("Clip no encontrado: " + clipId);
        return toolResult("Lumetri actualizado: " + clipId);
    }
    if (name == "set_chroma_key") {
        QString clipId, color;
        if (!needStr("clipId", &clipId) || !needStr("color", &color))
            return toolError("Faltan 'clipId' o 'color'.");
        if (!m_window->setClipChromaKey(clipId, color, num("tolerance", 0.3)))
            return toolError("No se pudo activar el chroma key: " + clipId);
        return toolResult("Chroma key activado: " + clipId);
    }
    if (name == "set_mask") {
        QString clipId, maskId;
        if (!needStr("clipId", &clipId) || !needStr("maskId", &maskId))
            return toolError("Faltan 'clipId' o 'maskId'.");
        if (!m_window->setClipMask(clipId, maskId))
            return toolError("Máscara desconocida o clip no encontrado: " +
                             maskId);
        return toolResult("Máscara aplicada: " + maskId);
    }
    if (name == "play") {
        m_window->play();
        return toolResult("Reproduciendo.");
    }
    if (name == "pause") {
        m_window->pause();
        return toolResult("Pausa.");
    }
    if (name == "seek") {
        m_window->seek(num("seconds", 0.0));
        return toolResult(QString("Cabezal en %1 s.").arg(num("seconds", 0.0)));
    }
    if (name == "export_mp4") {
        QString outputPath;
        if (!needStr("outputPath", &outputPath))
            return toolError("Falta 'outputPath'.");
        const QString resolution = args.value("resolution").toString("1080p");
        if (resolution != "720p" && resolution != "1080p")
            return toolError("Resolución no válida: " + resolution);
        if (args.contains("format")) {
            Project p = m_window->project();
            p.format = args.value("format").toString(p.format);
            m_window->setProject(p);
        }
        const int jobId = m_window->exportMp4(outputPath, resolution);
        if (jobId < 0)
            return toolError("No se pudo exportar: el proyecto no tiene "
                             "video, o la ruta no es válida.");
        return toolResult(jsonString(QJsonObject{
            {"jobId", jobId},
            {"outputPath", outputPath},
            {"note", "Exportación en segundo plano (cola Media Encoder)."}}));
    }
    return toolError("Herramienta desconocida: " + name);
}

// --- Recursos ---
QJsonArray McpServer::resourcesList() const {
    // Tipo de retorno explícito: con `auto` GCC rechaza usar la lambda
    // dentro de la lista de inicialización del retorno ("use of 'res'
    // before deduction of 'auto'").
    auto res = [](const QString& uri, const QString& name,
                  const QString& desc) -> QJsonObject {
        return QJsonObject{{"uri", uri},
                           {"name", name},
                           {"description", desc},
                           {"mimeType", "application/json"}};
    };
    QJsonArray list;
    list.append(res("keakon://project/state", "Estado del proyecto",
                    "Proyecto completo en JSON (nombre, formato, pistas y clips)."));
    list.append(res("keakon://project/clips", "Clips del proyecto",
                    "Lista de clips con pista, tipo, inicio y duración."));
    list.append(res("keakon://catalog/filters", "Catálogo de filtros",
                    "Los 20 filtros con su eq de FFmpeg."));
    list.append(res("keakon://catalog/effects", "Catálogo de efectos",
                    "Los 18 efectos con su filtro FFmpeg y su shader."));
    list.append(res("keakon://catalog/transitions", "Catálogo de transiciones",
                    "Las 15 transiciones con su nombre xfade de FFmpeg."));
    list.append(res("keakon://export/presets", "Presets de exportación",
                    "Resoluciones, formatos, bitrates y codificadores disponibles."));
    return list;
}

QJsonObject McpServer::readResource(const QString& uri) {
    QJsonObject result;
    QJsonArray contents;
    auto add = [&](const QString& text) {
        contents.append(QJsonObject{{"uri", uri},
                                    {"mimeType", "application/json"},
                                    {"text", text}});
    };
    if (!m_window) {
        result["contents"] = contents;
        return result;
    }
    if (uri == "keakon://project/state") {
        add(m_window->projectStateJson());
    } else if (uri == "keakon://project/clips") {
        const QJsonObject r = callTool("list_clips", QJsonObject{});
        const QJsonArray content = r.value("content").toArray();
        add(content.isEmpty() ? QStringLiteral("[]")
                              : content.first().toObject().value("text").toString());
    } else if (uri == "keakon://catalog/filters") {
        QJsonArray arr;
        for (const auto& f : keakon::filters())
            arr.append(QJsonObject{
                {"id", QString::fromStdString(f.id)},
                {"name", QString::fromStdString(f.name)},
                {"ffmpeg", QString::fromStdString(f.ffmpeg)},
                {"brightness", f.brightness},
                {"contrast", f.contrast},
                {"saturation", f.saturation}});
        add(jsonString(arr));
    } else if (uri == "keakon://catalog/effects") {
        QJsonArray arr;
        for (const auto& e : keakon::effects())
            arr.append(QJsonObject{
                {"id", QString::fromStdString(e.id)},
                {"name", QString::fromStdString(e.name)},
                {"desc", QString::fromStdString(e.desc)},
                {"kind", QString::fromStdString(e.kind)},
                {"ffmpeg", QString::fromStdString(e.ffmpeg)},
                {"shader", QString::fromStdString(e.shader)}});
        add(jsonString(arr));
    } else if (uri == "keakon://catalog/transitions") {
        QJsonArray arr;
        for (const auto& t : keakon::transitions())
            arr.append(QJsonObject{
                {"id", QString::fromStdString(t.id)},
                {"name", QString::fromStdString(t.name)},
                {"xfade", QString::fromStdString(t.xfade)},
                {"shaderMode", QString::fromStdString(t.shaderMode)}});
        add(jsonString(arr));
    } else if (uri == "keakon://export/presets") {
        add(jsonString(QJsonObject{
            {"resolutions", QJsonArray{"720p", "1080p"}},
            {"formats", QJsonArray{"9:16", "16:9", "1:1", "4:5"}},
            {"bitrates", QJsonArray{"5M", "10M", "16M", "24M"}},
            {"encoders", QJsonArray{"h264_nvenc", "h264_qsv", "h264_amf",
                                    "libx264"}},
            {"note", "El codificador se autodetecta (hardware primero) si "
                     "no se elige uno."}}));
    }
    result["contents"] = contents;
    return result;
}

QJsonArray McpServer::promptsList() const {
    return {QJsonObject{
        {"name", "resumir-proyecto"},
        {"description", "Resume el proyecto abierto en KeakonEdit."},
        {"arguments", QJsonArray{}}}};
}

// --- Transporte HTTP/SSE ---
void McpServer::onNewHttpConnection() {
    while (m_httpServer && m_httpServer->hasPendingConnections()) {
        QTcpSocket* socket = m_httpServer->nextPendingConnection();
        connect(socket, &QTcpSocket::readyRead, this,
                &McpServer::onHttpReadyRead);
        connect(socket, &QTcpSocket::disconnected, this,
                &McpServer::onHttpDisconnected);
        m_httpBuffers[socket] = QByteArray();
    }
}

void McpServer::onHttpDisconnected() {
    auto* socket = qobject_cast<QTcpSocket*>(sender());
    if (!socket) return;
    m_httpBuffers.remove(socket);
    for (auto it = m_sseClients.begin(); it != m_sseClients.end();) {
        if (it.value() == socket) it = m_sseClients.erase(it);
        else ++it;
    }
    socket->deleteLater();
}

void McpServer::sendHttp(QTcpSocket* socket, int status, const QByteArray& body,
                         const QByteArray& contentType) {
    const QByteArray header =
        "HTTP/1.1 " + QByteArray::number(status) +
        " OK\r\nContent-Type: " + contentType +
        "\r\nContent-Length: " + QByteArray::number(body.size()) +
        "\r\nConnection: close\r\n\r\n";
    socket->write(header + body);
    socket->flush();
    socket->disconnectFromHost();
}

void McpServer::sendSse(QTcpSocket* socket, const QJsonObject& message) {
    const QByteArray data =
        "event: message\ndata: " + jsonString(message).toUtf8() + "\n\n";
    socket->write(data);
    socket->flush();
}

void McpServer::onHttpReadyRead() {
    auto* socket = qobject_cast<QTcpSocket*>(sender());
    if (!socket) return;
    m_httpBuffers[socket] += socket->readAll();
    QByteArray& buffer = m_httpBuffers[socket];

    // Esperar a tener las cabeceras completas.
    const int headerEnd = buffer.indexOf("\r\n\r\n");
    if (headerEnd < 0) return;
    const QByteArray headerPart = buffer.left(headerEnd);
    const QList<QByteArray> headerLines = headerPart.split('\n');
    if (headerLines.isEmpty()) return;
    const QString requestLine =
        QString::fromUtf8(headerLines.first()).trimmed();
    const QStringList parts = requestLine.split(' ');
    if (parts.size() < 2) return;
    const QString method = parts[0];
    const QString target = parts[1];

    int contentLength = 0;
    for (const QByteArray& line : headerLines) {
        if (line.toLower().startsWith("content-length:")) {
            contentLength =
                line.mid(line.indexOf(':') + 1).trimmed().toInt();
        }
    }
    const int bodyStart = headerEnd + 4;
    if (buffer.size() < bodyStart + contentLength) return;  // esperar más
    const QByteArray body = buffer.mid(bodyStart, contentLength);
    buffer.clear();

    if (method == "GET" && target == "/") {
        sendHttp(socket, 200,
                 "<html><body><h1>KeakonEdit MCP</h1>"
                 "<p>Servidor MCP local (solo 127.0.0.1).</p>"
                 "<p>POST /mcp para JSON-RPC directo.</p>"
                 "<p>GET /sse para el transporte SSE.</p>"
                 "</body></html>",
                 "text/html");
        return;
    }
    if (method == "GET" && target == "/sse") {
        // Transporte SSE clásico: el cliente recibe aquí el endpoint.
        const QString sessionId =
            QUuid::createUuid().toString(QUuid::WithoutBraces);
        m_sseClients[sessionId] = socket;
        const QByteArray header =
            "HTTP/1.1 200 OK\r\nContent-Type: text/event-stream\r\n"
            "Cache-Control: no-cache\r\nConnection: keep-alive\r\n\r\n";
        socket->write(header);
        socket->write("event: endpoint\ndata: /messages?session_id=" +
                      sessionId.toUtf8() + "\n\n");
        socket->flush();
        return;  // conexión SSE queda abierta
    }
    if (method == "POST" && target.startsWith("/messages")) {
        // Respuesta por SSE a la sesión indicada.
        QString sessionId;
        const int pos = target.indexOf("session_id=");
        if (pos >= 0) sessionId = target.mid(pos + 11);
        bool ok = false;
        const QJsonObject request = jsonParse(QString::fromUtf8(body), &ok);
        if (!ok) {
            sendHttp(socket, 400, "JSON no válido", "text/plain");
            return;
        }
        const QJsonObject response = handleMessage(request);
        sendHttp(socket, 202, "Accepted", "text/plain");
        if (!response.isEmpty() && m_sseClients.contains(sessionId))
            sendSse(m_sseClients[sessionId], response);
        return;
    }
    if (method == "POST" && target == "/mcp") {
        bool ok = false;
        const QJsonObject request = jsonParse(QString::fromUtf8(body), &ok);
        if (!ok) {
            sendHttp(socket, 400,
                     jsonString(QJsonObject{
                         {"jsonrpc", "2.0"},
                         {"error", QJsonObject{{"code", -32700},
                                               {"message", "Parse error"}}}})
                         .toUtf8());
            return;
        }
        const QJsonObject response = handleMessage(request);
        sendHttp(socket, 200, jsonString(response).toUtf8());
        return;
    }
    sendHttp(socket, 404, "Not found", "text/plain");
}
