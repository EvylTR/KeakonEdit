# KeakonEdit

**KeakonEdit — Editor de video estilo CapCut para Windows, por Deybi Diaz. Programa de escritorio nativo.**

Editor de video completo estilo CapCut, como programa de verdad que se instala en la PC: ventana propia, `.exe`, archivos en tu disco y exportación real en MP4. Nada de navegador por dentro. Objetivo: **mejor que CapCut**, inspirado en CapCut + Premiere.

## Stack

- **C++20/23** — lenguaje principal del motor.
- **Qt 6 + C++** — interfaz nativa (Widgets) y multimedia. El mismo stack que CapCut Desktop, Shotcut y Kdenlive.
- **FFmpeg** — multimedia: sonda, exportación, audio y filtros. Se invoca como proceso externo (build LGPL), no se enlaza.
- **Vulkan / DirectX 12 vía Qt RHI** — el render GPU se abstrae con Qt 6 RHI: QRhi elige el backend nativo de cada sistema (D3D12 primero en Windows, Vulkan en Linux). Los shaders se escriben una vez en GLSL estilo Vulkan y QShaderBaker los traduce a SPIR-V, HLSL, MSL y GLSL.
- **SQLite** — proyectos, configuración y recientes (Qt Sql, driver QSQLITE).
- **OpenFX** — plugins de efectos estándar (preparado en v1, carga completa en fase 2).
- **ONNX Runtime** — IA futura (quitar fondo, auto-subtítulos), preparado y desactivado por defecto en v1.
- **CMake** — build. **No Electron, no envoltura web.** Python/PySide6 solo fue prototipo, no es el producto final.

## Arquitectura oficial

```
┌─────────────────────────────────────────────────────────────────┐
│  Interfaz Qt 6 (Widgets)                                        │
│  MainWindow · TimelineWidget · PreviewWidget · Inspector        │
│  ExportDialog · Catálogos (Filtros/Efectos/Transiciones/Texto) │
└───────────────┬─────────────────────────────────────────────────┘
                │  API pública (también la usa el servidor MCP)
┌───────────────▼─────────────────────────────────────────────────┐
│  Motor C++20                                                    │
│  ┌──────────┐ ┌──────────┐ ┌──────────┐ ┌───────┐ ┌──────────┐ │
│  │ Timeline │ │ Playback │ │Rendering │ │ Audio │ │ Effects  │ │
│  │ Project  │ │ (cabezal │ │ Render-  │ │ Audio │ │ Catalog  │ │
│  │ v2 (µs,  │ │  + timer)│ │ Graph    │ │ Mixer │ │ Color    │ │
│  │ material │ │          │ │ (Qt RHI) │ │       │ │ Lumetri  │ │
│  │ + SQLite)│ │          │ │          │ │       │ │ Keyframes│ │
│  └──────────┘ └──────────┘ └──────────┘ └───────┘ └──────────┘ │
│  Exporter (cola Media Encoder) · Multicam · Captions (SRT)     │
│  SoundLibrary (sonidos sintetizados) · OfxHost · AiEngine       │
└───────────────┬─────────────────────────────────────────────────┘
                │  procesos externos (no se enlaza su código)
┌───────────────▼─────────────────────────────────────────────────┐
│  FFmpeg (LGPL) · ffprobe · whisper.cpp (opcional) · ONNX (fase 2)│
└─────────────────────────────────────────────────────────────────┘
```

### ¿Por qué esta arquitectura?

- **Sin dependencia de NVIDIA:** el render pasa por Qt RHI (Vulkan/D3D12/OpenGL según el sistema), no por CUDA ni por OpenGL crudo. Funciona en AMD, Intel y NVIDIA.
- **Nativa:** programa de escritorio real, sin navegador ni Electron: arranca rápido, usa poco RAM y trabaja con los archivos del disco.
- **Control total:** motor propio en C++20, sin depender de un framework de edición ajeno: cada parte (línea de tiempo, audio, efectos, exportación) se puede mejorar por separado.
- **Crece sin reconstruir:** los efectos se registran en el catálogo (ver abajo), los plugins OpenFX se sueltan en una carpeta y los modelos ONNX se cargan como archivos. Añadir un efecto o una función de IA no exige recompilar el editor.

## Qué trae (v0.1.0)

### Línea de tiempo — v1

- 5 pistas: Texto, Overlay, Video, Voz/Audio, Música. Regla con paso adaptativo, cabezal con el tiempo siempre visible, zoom con Ctrl+rueda y slider, scroll horizontal propio.
- Clips reales del proyecto (modelo v2: microsegundos, pool de materiales, edición no destructiva). Arrastrar para mover, tiradores de recorte de 24 px, ajuste magnético a bordes y marcadores (8 px).
- Dividir en el cabezal (S), duplicar (Ctrl+D), borrar (Supr), copiar/pegar (Ctrl+C/V), deshacer/rehacer (Ctrl+Z/Y).
- Atajos estilo Premiere + CapCut: Espacio play/pausa, flechas mover el cabezal, I/O marcar entrada/salida.

### Catálogo — v1

- **20 filtros, 18 efectos, 15 transiciones, 10 estilos de texto** (los mismos del prototipo, portados a C++ y verificados con test). Cada efecto lleva su filtro FFmpeg equivalente y su shader `.frag`; cada transición, su nombre `xfade` de FFmpeg.
- Filtros deshabilitados en clips de texto/audio (no tienen píxeles que corregir).

### Color estilo Lumetri — v1

- Corrección por etapas (LUT, básicos, curvas, ruedas, HSL, viñeta) en `src/Color.*`, con cadena FFmpeg equivalente para la exportación y uniforms GLSL para la vista previa. Capas de ajuste que afectan a todo lo que hay debajo.

### Exportación en segundo plano — v1

- Cola estilo Media Encoder (`src/Exporter.*`): FFmpeg corre con QProcess sin bloquear el editor; progreso con porcentaje, fps y tiempo restante estimado; cancelación; codificador por hardware automático (nvenc → qsv → amf → libx264).
- MP4 720p/1080p, formatos 9:16, 16:9, 1:1, 4:5, bitrate configurable, marcas I/O, loudnorm (-16 LUFS) y ducking (la música baja con la voz).

### Audio — v1

- Mezclador por pista (`src/AudioMixer.*`): volumen por pista y por clip, keyframes de volumen, ducking por sidechaincompress, fundidos, normalización loudnorm y detección de silencios con `silencedetect`.

### Multicámara — v1 (seguimiento completo en fase 2)

- Sincronización de 2 ángulos por audio o por marca de tiempo, cambio de ángulo con un clic (`src/Multicam.*`).

### Subtítulos — v1

- SRT: parseo, generación e importación a la pista de texto (`src/Captions.*`). Whisper.cpp opcional para transcripción automática (si no está instalado, se explica y no bloquea). Edición basada en texto: seleccionar palabras recorta el clip.

### Proyectos — v1

- Modelo v2 (`.keakon` JSON + SQLite local): tiempos en microsegundos, pool de materiales, secuencias anidadas, plantillas. Auto-guardado cada 60 s (`.autosave.keakon`).

### Efectos propios extensibles — PREPARADO

Un efecto nuevo **no exige tocar el motor**. Se registra en el catálogo y el resto del programa lo usa solo:

```cpp
// 1. Shader GLSL en src/shaders/mi-efecto.frag (vista previa).
// 2. Filtro FFmpeg equivalente (o "" si no tiene).
// 3. Registrar al arrancar (p. ej. en main.cpp o en un plugin):
keakon::registerEffect({"mi-efecto", "Mi efecto", "Descripción",
                        "shader", "gblur=sigma=4", "mi-efecto.frag"});
// 4. Listo: aparece en Efectos, se guarda en el .keakon por id y se
//    exporta con su filtro FFmpeg. Sin tocar Exporter ni Timeline.
```

También existen `registerFilter()`, `registerTransition()` y `registerTextStyle()`. Los ids base (20 filtros, 18 efectos, 15 transiciones, 10 estilos) nunca cambian: los proyectos guardados siguen abriéndose.

Del lado del render GPU, los parámetros animables de cada efecto (sliders, keyframes) se registran en `src/EffectRegistry.*` (shader + parámetros en el mismo orden que el bloque `Params` del `.frag`): el catálogo dice *qué* efectos existen para la UI y la exportación, y el registro dice *cómo* se dibujan en el grafo RHI.

### Sonidos nativos sintetizados — PREPARADO (biblioteca en v1)

`src/SoundLibrary.*`: los sonidos se **generan en código** (senos, ruido y envolventes), sin archivos externos ni internet. Incluidos: **pop, whoosh, ding, bajo, aplauso, riser**. Se exportan como `.wav` a la caché local para importarlos como clips de audio. Añadir un sonido nuevo es registrar su generador (ver `SoundLibrary.h`); la hoja de ruta es una pestaña de sonidos en el editor que los genere bajo demanda.

### OpenFX y ONNX Runtime — PREPARADO (fase 2)

- `src/OfxHost.*`: descubre bundles `.ofx` y lista plugins; la carga real del plugin (API C de OpenFX) es fase 2.
- `src/AiEngine.*`: detecta ONNX Runtime y modelos `.onnx` (quitar fondo, auto-subtítulos); desactivado por defecto, no bloquea v1.

### Control por IA (MCP) — v1

Servidor MCP integrado (`src/McpServer.*`, ver `MCP.md`): una IA conoce y controla **todos** los controles del editor por JSON-RPC 2.0, por **stdio** (por defecto, para que Muse lo lance como subproceso) o por **HTTP/SSE local** (puerto 8931, solo `127.0.0.1`).

```bat
KeakonEdit.exe --mcp-stdio
KeakonEdit.exe --mcp-http --mcp-port 8931
```

Herramientas: importar medios, crear/abrir/guardar proyecto, listar clips, mover/recortar/dividir/duplicar/borrar, filtros (20), efectos (18), transiciones (15), texto (10 estilos), velocidad, volumen, Lumetri, chroma key, máscaras, play/pausa/seek, exportar MP4. Recursos: `keakon://project/state`, `keakon://project/clips`, `keakon://catalog/*`, `keakon://export/presets`.

## Cómo compilar en Windows

1. Instala [Qt 6.7.2](https://www.qt.io/download) (componentes: Qt Widgets, Qt Multimedia) y [CMake](https://cmake.org/download/).
2. Instala [FFmpeg](https://ffmpeg.org/download.html) y déjalo en el PATH (para exportar): `choco install ffmpeg`.
3. Clona el repo y compila:

```bat
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release
```

El ejecutable queda en `build\Release\KeakonEdit.exe`. Cada push compila en GitHub Actions (Qt 6.7.2 + FFmpeg con choco + ctest) y sube el `.exe`.

## Funciones mejor que CapCut — estado

| Función | Estado |
|---|---|
| Línea de tiempo 5 pistas, snap, zoom, recorte | v1 |
| 20 filtros, 18 efectos, 15 transiciones, 10 estilos de texto | v1 |
| Lumetri completo + capas de ajuste | v1 |
| Exportación en segundo plano con cola (Media Encoder) | v1 |
| Mezclador de audio, ducking, loudnorm, silencios | v1 |
| Multicámara 2 ángulos | v1 (seguimiento fase 2) |
| Subtítulos SRT + edición por texto | v1 (Whisper opcional) |
| Proyectos v2 (µs, materiales, SQLite) + auto-guardado | v1 |
| Efectos propios registrables | Preparado |
| Sonidos nativos sintetizados | Biblioteca v1, pestaña fase 2 |
| OpenFX / ONNX Runtime | Preparado, fase 2 |
| Control por IA (MCP) | v1 |
| Proxies 4K, máscaras con seguimiento | Fase 2 |
| Vista previa real con FFmpeg + shaders (RenderGraph/RHI) | v1 (compila; en Qt < 6.6 usa headers privados, en Qt >= 6.6 los públicos) |

## Hoja de ruta

1. **Windows** — primero, hasta que esté bien perfecto: vista previa real con FFmpeg, recortar/dividir/duplicar, efectos con keyframes, exportación completa.
2. **Linux** — después de Windows.
3. **Android** — después de Linux.

## Autor

**Deybi Diaz** — cuenta de GitHub: [EvylTR](https://github.com/EvylTR).

## Licencia y notas

- Efectos, filtros y sonidos propios, hechos desde cero. No se copia código ni efectos de CapCut, Premiere ni MLT (GPL).
- FFmpeg: se usa un build **LGPL** del sistema (o instalado con `choco install ffmpeg`). KeakonEdit no enlaza código de FFmpeg: lo invoca como proceso externo. Para distribuir FFmpeg junto al `.exe` hay que incluir su aviso LGPL y ofrecer el código fuente del build usado. Con libx264 (GPL) **no** se puede distribuir el binario: por eso el codificador por defecto intenta primero hardware (nvenc/qsv/amf, sin GPL) y solo cae a libx264 si el usuario ya lo tiene instalado.
- OpenFX y ONNX Runtime son estándares abiertos; sus SDKs se añaden en fase 2.
