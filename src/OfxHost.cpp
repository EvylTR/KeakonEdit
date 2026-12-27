// KeakonEdit — anfitrión OpenFX (PREPARADO, fase 2 la carga real).
#include "OfxHost.h"

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>

QStringList OfxHost::pluginDirectories() const {
    QStringList dirs = m_extraDirs;
    // Estándar de Windows: plugins OFX compartidos.
    const QString commonFiles =
        qEnvironmentVariable("CommonProgramFiles", "C:/Program Files/Common Files");
    dirs << commonFiles + "/OFX/Plugins";
    // Carpeta junto al ejecutable (para plugins portables de KeakonEdit).
    dirs << QCoreApplication::applicationDirPath() + "/ofx-plugins";
    // Variable de entorno para desarrollo.
    const QString env = qEnvironmentVariable("KEAKON_OFX_PLUGINS");
    if (!env.isEmpty()) dirs << env.split(';', Qt::SkipEmptyParts);
    dirs.removeDuplicates();
    return dirs;
}

void OfxHost::addPluginDir(const QString& dir) {
    if (!dir.isEmpty() && !m_extraDirs.contains(dir)) m_extraDirs << dir;
}

OfxPluginInfo OfxHost::infoFromBundle(const QString& bundlePath) {
    OfxPluginInfo info;
    info.bundlePath = bundlePath;
    const QFileInfo fi(bundlePath);
    QString base = fi.fileName();
    // Nombres típicos: "MiPlugin.ofx.bundle" -> "MiPlugin".
    base.remove(".ofx.bundle", Qt::CaseInsensitive);
    base.remove(".ofx", Qt::CaseInsensitive);
    info.id = base;
    info.name = base;
    info.version = QStringLiteral("?");
    info.status = QStringLiteral("preparado");
    return info;
}

QVector<OfxPluginInfo> OfxHost::discover() const {
    QVector<OfxPluginInfo> found;
    for (const QString& dir : pluginDirectories()) {
        const QDir d(dir);
        if (!d.exists()) continue;
        // Un bundle .ofx es una carpeta *.ofx.bundle (o *.ofx) con el
        // binario dentro. Se busca en profundidad 1.
        const QStringList entries =
            d.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
        for (const QString& entry : entries) {
            if (entry.endsWith(".ofx.bundle", Qt::CaseInsensitive) ||
                entry.endsWith(".ofx", Qt::CaseInsensitive)) {
                found.append(infoFromBundle(d.filePath(entry)));
            }
        }
    }
    return found;
}

void OfxHost::rescan() {
    m_discovered = discover();
}

bool OfxHost::hasPlugin(const QString& pluginId) const {
    for (const auto& p : m_discovered)
        if (p.id == pluginId) return true;
    return false;
}

bool OfxHost::applyPlugin(const QString& clipId, const QString& pluginId,
                          const OfxParams& /*params*/, QString* error) {
    Q_UNUSED(clipId);
    // PREPARADO en v1: la carga real del plugin (ofxLoadPlugin + suites)
    // es fase 2. Se deja la intención registrada en el mensaje de error
    // para que el llamador (y el usuario) sepa por qué no se aplicó.
    if (error) {
        if (!hasPlugin(pluginId)) {
            *error = QStringLiteral(
                         "Plugin OpenFX '%1' no encontrado en las carpetas "
                         "de plugins.").arg(pluginId);
        } else {
            *error = QStringLiteral(
                         "Plugin OpenFX '%1' encontrado pero la carga de "
                         "plugins es fase 2 (PREPARADO en v1, no "
                         "implementada). El clip queda con sus efectos "
                         "nativos.").arg(pluginId);
        }
    }
    return false;
}
