// KeakonEdit — motor de IA (ONNX Runtime, PREPARADO, desactivado en v1).
#include "AiEngine.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>

bool AiEngine::detectOnnxRuntime() {
    return !onnxRuntimeLibraryPath().isEmpty();
}

QString AiEngine::onnxRuntimeLibraryPath() {
#ifdef Q_OS_WIN
    const QString libName = QStringLiteral("onnxruntime.dll");
#else
    const QString libName = QStringLiteral("libonnxruntime.so");
#endif
    // 1) Junto al ejecutable (distribución portable).
    const QString local =
        QCoreApplication::applicationDirPath() + "/" + libName;
    if (QFileInfo::exists(local)) return local;
    // 2) En el PATH del sistema.
    const QString inPath = QStandardPaths::findExecutable(libName);
    if (!inPath.isEmpty()) return inPath;
    // 3) Variable de entorno para desarrollo.
    const QString env = qEnvironmentVariable("KEAKON_ONNX_RUNTIME");
    if (!env.isEmpty() && QFileInfo::exists(env)) return env;
    return QString();
}

QString AiEngine::modelsDir() const {
    if (!m_modelsDir.isEmpty()) return m_modelsDir;
    const QString env = qEnvironmentVariable("KEAKON_MODELS_DIR");
    if (!env.isEmpty()) return env;
    return QCoreApplication::applicationDirPath() + "/models";
}

QVector<AiModelInfo> AiEngine::discoverModels() const {
    QVector<AiModelInfo> found;
    const QDir dir(modelsDir());
    if (!dir.exists()) return found;
    const bool runtime = detectOnnxRuntime();
    for (const QFileInfo& fi :
         dir.entryInfoList({"*.onnx"}, QDir::Files, QDir::Name)) {
        AiModelInfo info;
        info.modelPath = fi.filePath();
        info.id = fi.baseName();
        // Clasificación por nombre de archivo (convención de KeakonEdit).
        const QString lower = fi.baseName().toLower();
        if (lower.contains("rmbg") || lower.contains("background") ||
            lower.contains("fondo") || lower.contains("modnet"))
            info.kind = QStringLiteral("background-removal");
        else if (lower.contains("whisper") || lower.contains("stt") ||
                 lower.contains("transcri"))
            info.kind = QStringLiteral("speech-to-text");
        else
            info.kind = QStringLiteral("other");
        info.status = runtime ? QStringLiteral("disponible")
                              : QStringLiteral("sin-runtime");
        found.append(info);
    }
    return found;
}

void AiEngine::rescan() {
    m_discovered = discoverModels();
}

bool AiEngine::runModel(const QString& modelId, const QString& inputPath,
                        const QString& outputPath, QString* error) {
    Q_UNUSED(inputPath);
    Q_UNUSED(outputPath);
    // PREPARADO en v1: la inferencia real (Ort::Session) es fase 2.
    // No se bloquea nada: se devuelve false con el motivo exacto.
    if (error) {
        if (!m_enabled) {
            *error = QStringLiteral(
                         "La IA está desactivada (por defecto en v1). "
                         "Actívala en la configuración cuando haya modelos "
                         "disponibles.");
        } else if (!detectOnnxRuntime()) {
            *error = QStringLiteral(
                         "ONNX Runtime no está instalado. Descarga el "
                         "paquete de https://onnxruntime.ai y coloca "
                         "onnxruntime.dll junto a KeakonEdit.exe.");
        } else {
            const AiModelInfo* model = nullptr;
            for (const auto& m : m_discovered)
                if (m.id == modelId) model = &m;
            if (!model) {
                *error = QStringLiteral("Modelo '%1' no encontrado en %2.")
                             .arg(modelId, modelsDir());
            } else {
                *error = QStringLiteral(
                             "Inferencia ONNX para '%1': PREPARADA en v1, "
                             "implementación en fase 2.").arg(modelId);
            }
        }
    }
    return false;
}

bool AiEngine::removeBackground(const QString& imagePath,
                                const QString& outputPath, QString* error) {
    // Modelo de quitar fondo por convención: rmbg / modnet.
    QString modelId;
    for (const auto& m : m_discovered) {
        if (m.kind == "background-removal") {
            modelId = m.id;
            break;
        }
    }
    if (modelId.isEmpty()) modelId = QStringLiteral("rmbg");
    return runModel(modelId, imagePath, outputPath, error);
}

bool AiEngine::transcribeAudio(const QString& audioPath, const QString& srtPath,
                               QString* error) {
    QString modelId;
    for (const auto& m : m_discovered) {
        if (m.kind == "speech-to-text") {
            modelId = m.id;
            break;
        }
    }
    if (modelId.isEmpty()) modelId = QStringLiteral("whisper-base");
    return runModel(modelId, audioPath, srtPath, error);
}
