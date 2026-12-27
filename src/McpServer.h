// KeakonEdit — servidor MCP (Model Context Protocol).
//
// Capa MUY ABIERTA encima del motor: una IA (por ejemplo Muse) puede
// conocer y controlar TODOS los controles del editor a través de MCP.
// Es una capa más: NO reemplaza nada de la arquitectura fijada (C++20,
// Qt 6, FFmpeg, Vulkan/DX12 vía RHI, SQLite, OpenFX, ONNX, CMake).
//
// Transportes (sin dependencias externas pesadas, solo Qt):
//  - stdio (por defecto): JSON-RPC 2.0 por líneas en stdin/stdout. Es el
//    modo para que Muse lance KeakonEdit como subproceso.
//  - HTTP/SSE local: QTcpServer en 127.0.0.1:puerto (por defecto 8931).
//    POST /mcp para JSON-RPC directo; GET /sse + POST /messages para el
//    transporte SSE clásico de MCP.
//
// SEGURIDAD: el servidor HTTP escucha SOLO en localhost (127.0.0.1). Nunca
// se expone a la red local ni a internet: quien lo alcanza puede importar,
// borrar y exportar archivos en el PC. No cambiar el host a 0.0.0.0.
//
// Métodos JSON-RPC implementados: initialize, tools/list, tools/call,
// resources/list, resources/read, prompts/list, prompts/get, ping.
// Las herramientas llaman a la API pública de MainWindow (Project,
// Catalog, Exporter, Timeline); si una acción no existe en MainWindow,
// la herramienta devuelve un error claro en vez de inventar nada.
#pragma once

#include <QMap>
#include <QObject>
#include <QTcpServer>
#include <QTcpSocket>
#include <QJsonArray>
#include <QJsonObject>

#include <atomic>
#include <thread>

class MainWindow;

class McpServer : public QObject {
    Q_OBJECT

public:
    static constexpr quint16 kDefaultPort = 8931;

    explicit McpServer(MainWindow* window, QObject* parent = nullptr);
    ~McpServer() override;

    // stdio: lee JSON-RPC línea a línea de stdin, responde por stdout.
    bool startStdio();
    // HTTP/SSE local, solo 127.0.0.1. Devuelve false si el puerto está ocupado.
    bool startHttp(quint16 port = kDefaultPort);
    void stop();
    bool isRunning() const { return m_stdioActive || m_httpServer != nullptr; }
    quint16 httpPort() const { return m_port; }

    // Punto central: procesa un mensaje JSON-RPC y devuelve la respuesta
    // (objeto vacío si es una notificación sin id).
    QJsonObject handleMessage(const QJsonObject& request);

    // Listas del protocolo (también usadas por los tests).
    QJsonArray toolsList() const;
    QJsonArray resourcesList() const;
    QJsonArray promptsList() const;

private slots:
    void onNewHttpConnection();
    void onHttpReadyRead();
    void onHttpDisconnected();

private:
    void processStdioLine(const QString& line);
    QJsonObject callTool(const QString& name, const QJsonObject& args);
    QJsonObject readResource(const QString& uri);
    QJsonObject toolResult(const QString& text, bool isError = false);
    QJsonObject toolError(const QString& message);

    // Transporte HTTP.
    void handleHttpRequest(QTcpSocket* socket, const QByteArray& rawRequest);
    void sendSse(QTcpSocket* socket, const QJsonObject& message);
    void sendHttp(QTcpSocket* socket, int status, const QByteArray& body,
                  const QByteArray& contentType = "application/json");

    MainWindow* m_window = nullptr;

    // stdio (hilo lector bloqueante: en Windows stdin no es un socket y
    // QSocketNotifier no sirve; std::getline sí funciona en consola).
    std::thread m_stdioThread;
    std::atomic<bool> m_stopStdio{false};
    bool m_stdioActive = false;

    // HTTP/SSE
    QTcpServer* m_httpServer = nullptr;
    quint16 m_port = kDefaultPort;
    QMap<QTcpSocket*, QByteArray> m_httpBuffers;
    QMap<QString, QTcpSocket*> m_sseClients;  // session_id -> socket SSE
};
