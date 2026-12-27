// KeakonEdit — anfitrión OpenFX (PREPARADO, no completo en v1).
//
// OpenFX es el estándar abierto de plugins de efectos de video (el mismo
// que usan DaVinci Resolve, Natron o Vegas): un plugin .ofx es un bundle
// con el binario del efecto y sus parámetros, y cualquier programa con un
// anfitrión OpenFX puede cargarlo sin recompilar.
//
// Estado en v1: PREPARADO. Esta clase ya descubre bundles .ofx en disco,
// lista los plugins que encuentra y expone la interfaz para aplicar un
// plugin a un clip. La carga real del plugin (API C de OpenFX: OfxHost,
// suites de imagen/parámetros, ofxLoadPlugin) es fase 2 y requiere el SDK
// de OpenFX (openfx.sourceforge.net); NO bloquea v1: si no hay plugins o
// la carga no está implementada, applyPlugin() devuelve false con un
// mensaje claro y el editor sigue funcionando con sus efectos nativos.
//
// Por qué OpenFX: el editor crece sin reconstruir — un efecto nuevo es un
// .ofx que se suelta en la carpeta de plugins, sin tocar KeakonEdit.
#pragma once

#include <QMap>
#include <QString>
#include <QStringList>
#include <QVector>

// Información de un plugin OpenFX encontrado en disco.
struct OfxPluginInfo {
    QString id;          // identificador del plugin (p. ej. "net.sf.openfx.Glow")
    QString name;        // nombre legible
    QString version;     // versión del bundle, si se conoce
    QString bundlePath;  // ruta al bundle .ofx
    QString status;      // "disponible" | "preparado" (sin carga real en v1)
};

// Parámetros de un plugin para aplicar a un clip (nombre -> valor).
using OfxParams = QMap<QString, double>;

class OfxHost {
public:
    OfxHost() = default;

    // Carpetas donde se buscan bundles .ofx (por defecto, las estándar
    // de Windows: %ProgramFiles%\Common Files\OFX\Plugins y la carpeta
    // `ofx-plugins` junto al .exe). Se pueden añadir más con addPluginDir().
    QStringList pluginDirectories() const;
    void addPluginDir(const QString& dir);

    // Descubre bundles .ofx en las carpetas y devuelve los plugins
    // encontrados (sin cargarlos: solo nombre/id/ruta del bundle).
    QVector<OfxPluginInfo> discover() const;
    QVector<OfxPluginInfo> availablePlugins() const { return m_discovered; }
    void rescan();  // vuelve a descubrir y actualiza availablePlugins()

    // Aplica un plugin a un clip del proyecto.
    // v1: PREPARADO — registra la intención y devuelve false con `error`
    // explicando que la carga del plugin es fase 2. No rompe nada: el
    // llamador debe comprobar el valor de retorno.
    bool applyPlugin(const QString& clipId, const QString& pluginId,
                     const OfxParams& params, QString* error = nullptr);

    // ¿El plugin existe entre los descubiertos?
    bool hasPlugin(const QString& pluginId) const;

private:
    // Lee el id/nombre de un bundle .ofx desde su descriptor (si existe
    // un .ofx.bundle/*.xml o el nombre de la carpeta; si no, usa el nombre
    // de la carpeta como id).
    static OfxPluginInfo infoFromBundle(const QString& bundlePath);

    QStringList m_extraDirs;
    QVector<OfxPluginInfo> m_discovered;
};
