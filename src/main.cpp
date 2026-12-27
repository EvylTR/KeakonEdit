// KeakonEdit — punto de entrada.
// Programa de escritorio nativo para Windows (Qt 6 + C++20).
// Autor: Deybi Diaz.
//
// Modos:
//  - Sin argumentos: editor con ventana (modo normal).
//  - --mcp-stdio: servidor MCP por stdio (JSON-RPC por líneas). Lo lanza
//    una IA (p. ej. Muse) como subproceso; la ventana queda oculta.
//  - --mcp-http [--mcp-port 8931]: servidor MCP por HTTP/SSE local
//    (solo 127.0.0.1) con la ventana visible: la IA controla el editor
//    mientras el usuario lo ve. Ver MCP.md.
#include <QApplication>
#include <QDebug>

#include "MainWindow.h"
#include "McpServer.h"

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    app.setApplicationName("KeakonEdit");
    app.setApplicationVersion("0.1.0");
    app.setOrganizationName("Deybi Diaz");

    const QStringList args = app.arguments();
    const bool mcpStdio = args.contains("--mcp-stdio");
    const bool mcpHttp = args.contains("--mcp-http");
    quint16 mcpPort = McpServer::kDefaultPort;
    const int portIndex = args.indexOf("--mcp-port");
    if (portIndex >= 0 && portIndex + 1 < args.size()) {
        const int parsed = args[portIndex + 1].toInt();
        if (parsed > 0 && parsed < 65536)
            mcpPort = static_cast<quint16>(parsed);
    }

    MainWindow window;
    if (mcpStdio || mcpHttp) {
        McpServer server(&window);
        if (mcpStdio) {
            server.startStdio();
        }
        if (mcpHttp) {
            if (!server.startHttp(mcpPort)) {
                qWarning("KeakonEdit: no se pudo abrir el puerto MCP %u "
                         "(¿ya hay otro servidor?).",
                         mcpPort);
                return 1;
            }
        }
        if (!mcpHttp) {
            // Modo stdio: ventana oculta, el editor se controla por MCP.
            return app.exec();
        }
        window.show();  // modo HTTP: ventana visible mientras la IA controla
        return app.exec();
    }

    window.show();
    return app.exec();
}
