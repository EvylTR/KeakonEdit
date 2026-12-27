// KeakonEdit — motor de IA (ONNX Runtime, PREPARADO, desactivado en v1).
//
// La IA de KeakonEdit corre con ONNX Runtime (multiplataforma, CPU/GPU,
// sin dependencia de NVIDIA): quitar fondo, auto-subtítulos y otras
// funciones futuras son modelos .onnx que se cargan bajo demanda.
//
// Estado en v1: PREPARADO Y DESACTIVADO POR DEFECTO. Esta clase ya detecta
// si hay modelos .onnx en disco y si la librería ONNX Runtime está
// disponible, y expone runModel() con su interfaz. La inferencia real
// (Ort::Session, tensores de entrada/salida) es fase 2 y requiere el
// paquete de ONNX Runtime; NO bloquea v1: con la IA desactivada o sin
// modelos, runModel() devuelve false con un mensaje claro y el editor
// sigue funcionando. Nada de v1 depende de que la IA exista.
#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

// Un modelo .onnx encontrado en disco.
struct AiModelInfo {
    QString id;        // p. ej. "rmbg" (quitar fondo) o "whisper-base"
    QString kind;      // "background-removal" | "speech-to-text" | "other"
    QString modelPath; // ruta al .onnx
    QString status;    // "disponible" | "sin-runtime" (falta ONNX Runtime)
};

class AiEngine {
public:
    AiEngine() = default;

    // La IA está desactivada por defecto; se activa solo si el usuario
    // lo pide y hay modelos disponibles.
    bool isEnabled() const { return m_enabled; }
    void setEnabled(bool enabled) { m_enabled = enabled; }

    // ¿Está la librería ONNX Runtime disponible en el sistema?
    // Busca onnxruntime.dll / libonnxruntime.so en el PATH y en las rutas
    // habituales. Sin ella, los modelos no se pueden ejecutar.
    static bool detectOnnxRuntime();
    static QString onnxRuntimeLibraryPath();

    // Carpeta de modelos (.onnx). Por defecto `models` junto al .exe;
    // se puede cambiar con setModelsDir() o con la variable de entorno
    // KEAKON_MODELS_DIR.
    QString modelsDir() const;
    void setModelsDir(const QString& dir) { m_modelsDir = dir; }

    // Descubre modelos .onnx en la carpeta de modelos.
    QVector<AiModelInfo> discoverModels() const;
    QVector<AiModelInfo> availableModels() const { return m_discovered; }
    void rescan();

    // Ejecuta un modelo sobre una entrada (ruta de archivo) y escribe el
    // resultado en `outputPath`.
    // v1: PREPARADO — devuelve false con `error` explicando que la
    // inferencia es fase 2 (falta ONNX Runtime o el modelo no está
    // cargado). El llamador debe comprobar el valor de retorno.
    bool runModel(const QString& modelId, const QString& inputPath,
                  const QString& outputPath, QString* error = nullptr);

    // Atajos de las funciones futuras (usan runModel por debajo).
    bool removeBackground(const QString& imagePath, const QString& outputPath,
                          QString* error = nullptr);
    bool transcribeAudio(const QString& audioPath, const QString& srtPath,
                         QString* error = nullptr);

private:
    bool m_enabled = false;  // desactivado por defecto
    QString m_modelsDir;
    QVector<AiModelInfo> m_discovered;
};
