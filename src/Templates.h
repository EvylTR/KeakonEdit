// KeakonEdit — plantillas de proyecto (TikTok 9:16, YouTube gaming 16:9).
//
// Autor: Deybi Diaz.
// Cada plantilla crea un proyecto listo para rellenar: pistas, intro de
// 2 s con texto/título, final de 3 s con llamada a suscribirse y una capa
// de ajuste con un look de color base. Los clips de vídeo/música son
// marcadores (Material con source vacío): la GUI pide importar el medio
// real al abrir la plantilla.
// Las secuencias anidadas (struct NestedSequence, definida en Project.h)
// permiten embeber un proyecto dentro de otro como material kind
// "sequence" (ver Project::addNestedSequence).
#pragma once

#include <QVector>

#include "Project.h"

struct TemplateInfo {
    QString id;           // "tiktok-9x16" | "youtube-gaming-16x9"
    QString name;         // nombre visible
    QString format;       // "9:16" | "16:9"
    QString description;  // qué trae la plantilla
};

// Plantillas disponibles.
const QVector<TemplateInfo>& templates();

// Construye el proyecto de la plantilla `id` (igual que
// Project::fromTemplate(id)). Si el id no existe, devuelve Project::empty().
Project buildTemplate(const QString& id);
