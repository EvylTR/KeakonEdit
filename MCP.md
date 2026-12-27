# KeakonEdit — Servidor MCP

**MCP (Model Context Protocol) integrado en KeakonEdit.** Una capa MUY ABIERTA encima del motor: una IA (por ejemplo Muse) conoce y controla **todos** los controles del editor. Es una capa más: no reemplaza nada de la arquitectura (C++20, Qt 6, FFmpeg, Vulkan/DX12 vía RHI, SQLite, OpenFX, ONNX, CMake).

## ⚠️ Advertencia de seguridad

El servidor MCP puede importar, mover, borrar y exportar archivos en el PC. Por eso:

- **HTTP/SSE escucha SOLO en `127.0.0.1`** (localhost). Nunca se expone a la red local ni a internet. No cambies el host a `0.0.0.0`.
- **stdio no abre ningún puerto:** es el modo recomendado (el padre lanza KeakonEdit como subproceso y habla por sus pipes).
- No ejecutes KeakonEdit con `--mcp-http` en un equipo compartido o con el puerto reenviado.

## Cómo se arranca

```bat
:: Modo stdio (recomendado: sin puerto, ventana oculta)
KeakonEdit.exe --mcp-stdio

:: Modo HTTP/SSE local (ventana visible, la IA controla mientras se ve)
KeakonEdit.exe --mcp-http
KeakonEdit.exe --mcp-http --mcp-port 8931
```

El puerto por defecto es **8931**. Sin flags, KeakonEdit arranca como editor normal (sin servidor MCP).

## Transporte stdio (por defecto)

JSON-RPC 2.0 por líneas: cada línea de `stdin` es un mensaje JSON, cada respuesta es una línea de `stdout`. Es el modo para que Muse lance KeakonEdit como subproceso.

Ejemplo de configuración para un cliente MCP (Muse / Claude Desktop, `mcpServers`):

```json
{
  "mcpServers": {
    "keakonedit": {
      "command": "C:\\ruta\\a\\KeakonEdit.exe",
      "args": ["--mcp-stdio"]
    }
  }
}
```

Ejemplo de sesión (cada línea es un mensaje):

```json
{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2024-11-05","capabilities":{},"clientInfo":{"name":"muse","version":"1.0"}}}
```

```json
{"jsonrpc":"2.0","id":1,"result":{"protocolVersion":"2024-11-05","capabilities":{"tools":{},"resources":{"subscribe":false},"prompts":{}},"serverInfo":{"name":"keakonedit-mcp","version":"0.1.0"}}}
```

```json
{"jsonrpc":"2.0","method":"notifications/initialized"}
{"jsonrpc":"2.0","id":2,"method":"tools/list"}
```

## Transporte HTTP/SSE local

- `GET /` — página informativa.
- `POST /mcp` — JSON-RPC directo: se envía el mensaje y la respuesta vuelve en el cuerpo (200, `application/json`).
- `GET /sse` — abre el flujo SSE. El servidor responde con `event: endpoint` y la URL de mensajes (`/messages?session_id=...`). El cliente envía sus mensajes con `POST /messages?session_id=...` y recibe las respuestas por el flujo SSE como `event: message`.

Ejemplo con `curl` (JSON-RPC directo):

```bash
curl -X POST http://127.0.0.1:8931/mcp \
  -H "Content-Type: application/json" \
  -d '{"jsonrpc":"2.0","id":1,"method":"tools/list"}'
```

Ejemplo SSE:

```bash
# 1) Abrir el flujo (deja la conexión abierta; el servidor envía el endpoint)
curl -N http://127.0.0.1:8931/sse

# 2) Enviar un mensaje (la respuesta llega por el flujo SSE)
curl -X POST "http://127.0.0.1:8931/messages?session_id=<id>" \
  -H "Content-Type: application/json" \
  -d '{"jsonrpc":"2.0","id":1,"method":"ping"}'
```

## Métodos del protocolo

| Método | Descripción |
|---|---|
| `initialize` | Negocia la versión (`2024-11-05`) y devuelve `serverInfo`. |
| `ping` | Responde vacío; comprueba que el servidor vive. |
| `tools/list` | Lista las herramientas (ver abajo). |
| `tools/call` | Llama a una herramienta: `{"name": ..., "arguments": {...}}`. |
| `resources/list` | Lista los recursos `keakon://...`. |
| `resources/read` | Lee un recurso: `{"uri": ...}`. |
| `prompts/list` | Lista los prompts (`resumir-proyecto`). |
| `prompts/get` | Devuelve el prompt con el estado actual del proyecto. |
| `notifications/*` | Notificaciones del cliente (sin respuesta). |

Las respuestas de error usan el formato JSON-RPC: `{"jsonrpc":"2.0","id":...,"error":{"code":-32601,"message":"..."}}`. Las herramientas que fallan devuelven `result` con `isError: true` y el motivo en texto (no rompen la sesión).

## Herramientas (tools)

Todas llaman a la API pública de MainWindow (Project, Catalog, Exporter, Timeline). Si una acción no se puede hacer (clip no encontrado, filtro no aplicable a texto/audio, proyecto sin video), la herramienta devuelve un error claro en vez de inventar nada.

| Herramienta | Parámetros | Qué hace |
|---|---|---|
| `import_media` | `path` | Importa video/foto/audio (con probe). Devuelve `{"clipId": ...}`. |
| `create_project` | `name?`, `format?` | Proyecto nuevo y vacío (`9:16`, `16:9`, `1:1`, `4:5`). |
| `open_project` | `path` | Abre un `.keakon`. |
| `save_project` | `path?` | Guarda el proyecto (ruta opcional). |
| `list_project_state` | — | Estado completo del proyecto en JSON. |
| `list_clips` | — | Clips: pista, id, tipo, inicio y duración (segundos). |
| `add_clip` | `path`, `start?` | Añade un medio (alias de `import_media` con inicio opcional). |
| `move_clip` | `clipId`, `start` | Mueve un clip a otro inicio. |
| `trim_clip` | `clipId`, `start`, `duration` | Recorta un clip. |
| `split_clip` | `at`, `clipId?` | Divide el clip en el instante dado (tecla S). |
| `duplicate_clip` | `clipId` | Duplica un clip (Ctrl+D). |
| `delete_clip` | `clipId` | Borra un clip (Supr). |
| `set_format` | `format` | Cambia el formato del proyecto. |
| `set_duration` | `clipId`, `duration` | Cambia la duración de un clip. |
| `apply_filter` | `clipId`, `filterId` | Uno de los 20 filtros. |
| `apply_effect` | `clipId`, `effectId` | Uno de los 18 efectos. |
| `apply_transition` | `clipId`, `transitionId` | Una de las 15 transiciones. |
| `add_text` | `text`, `styleId?`, `start?`, `duration?` | Texto con uno de los 10 estilos. |
| `set_speed` | `clipId`, `speed` | Velocidad 0.25–4. |
| `set_volume` | `track`, `volume` | Volumen de pista 0–2 (0 Texto, 1 Overlay, 2 Video, 3 Voz/Audio, 4 Música). |
| `set_lumetri` | `clipId`, `brightness?`, `contrast?`, `saturation?`, `temperature?` | Brillo -1..1, contraste 0..2, saturación 0..2, temperatura -1..1. |
| `set_chroma_key` | `clipId`, `color`, `tolerance?` | Chroma key (`#00FF00`, tolerancia 0..1). |
| `set_mask` | `clipId`, `maskId` | `mask-circle` o `mask-rect`. |
| `play` | — | Reproduce desde el cabezal. |
| `pause` | — | Pausa. |
| `seek` | `seconds` | Mueve el cabezal. |
| `export_mp4` | `outputPath`, `resolution?`, `format?` | Exporta a MP4 en segundo plano; devuelve `{"jobId": ...}`. |

IDs del catálogo:

- **Filtros (20):** `original`, `cine`, `vintage`, `frio`, `calido`, `byn`, `neon`, `retro`, `vhs`, `amanecer`, `noche`, `dramatico`, `vivido`, `suave`, `documental`, `comida`, `viaje`, `retrato`, `faded`, `moody`.
- **Efectos (18):** `none`, `glitch`, `blur`, `pixel`, `mirror`, `shake`, `zoom`, `wave`, `vhsfx`, `flash`, `zoom3d`, `spin`, `chroma`, `mask-circle`, `mask-rect`, `invert`, `edge`, `slowzoom`.
- **Transiciones (15):** `none`, `fade`, `slide`, `zoom`, `spin`, `glitch`, `wipe`, `black`, `white`, `curtain`, `blur`, `flash`, `dissolve`, `push`, `iris`.
- **Estilos de texto (10):** `plain`, `neon`, `tiktok`, `typewriter`, `bounce`, `slide`, `subtitle`, `title`, `outline`, `shadow`.

### Ejemplos de llamadas JSON-RPC

Importar un video y aplicarle el filtro Cine:

```json
{"jsonrpc":"2.0","id":10,"method":"tools/call","params":{"name":"import_media","arguments":{"path":"C:/Videos/clip1.mp4"}}}
{"jsonrpc":"2.0","id":10,"result":{"content":[{"type":"text","text":"{\"clipId\":\"clip-a1b2c3d4\",\"path\":\"C:/Videos/clip1.mp4\"}"}]}}
{"jsonrpc":"2.0","id":11,"method":"tools/call","params":{"name":"apply_filter","arguments":{"clipId":"clip-a1b2c3d4","filterId":"cine"}}}
{"jsonrpc":"2.0","id":11,"result":{"content":[{"type":"text","text":"Filtro aplicado: cine"}]}}
```

Añadir un texto con estilo TikTok y exportar en 1080p vertical:

```json
{"jsonrpc":"2.0","id":12,"method":"tools/call","params":{"name":"add_text","arguments":{"text":"¡Mira esto!","styleId":"tiktok","start":1.0,"duration":3.0}}}
{"jsonrpc":"2.0","id":13,"method":"tools/call","params":{"name":"export_mp4","arguments":{"outputPath":"C:/Videos/mi-video.mp4","resolution":"1080p","format":"9:16"}}}
{"jsonrpc":"2.0","id":13,"result":{"content":[{"type":"text","text":"{\"jobId\":1,\"outputPath\":\"C:/Videos/mi-video.mp4\",\"note\":\"Exportación en segundo plano (cola Media Encoder).\"}"}]}}
```

Error (clip de texto con filtro: los filtros no aplican a texto):

```json
{"jsonrpc":"2.0","id":14,"method":"tools/call","params":{"name":"apply_filter","arguments":{"clipId":"cap-1","filterId":"cine"}}}
{"jsonrpc":"2.0","id":14,"result":{"content":[{"type":"text","text":"Error: No se pudo aplicar el filtro (¿clip de texto/audio? Los filtros no aplican ahí)."}],"isError":true}}
```

## Recursos (resources)

| URI | Contenido |
|---|---|
| `keakon://project/state` | Proyecto completo en JSON (nombre, formato, pistas, clips, materiales). |
| `keakon://project/clips` | Lista de clips (igual que `list_clips`). |
| `keakon://catalog/filters` | Los 20 filtros con su `eq` de FFmpeg. |
| `keakon://catalog/effects` | Los 18 efectos con su filtro FFmpeg y su shader. |
| `keakon://catalog/transitions` | Las 15 transiciones con su nombre `xfade`. |
| `keakon://export/presets` | Resoluciones, formatos, bitrates y codificadores. |

Ejemplo:

```json
{"jsonrpc":"2.0","id":20,"method":"resources/read","params":{"uri":"keakon://catalog/transitions"}}
{"jsonrpc":"2.0","id":20,"result":{"contents":[{"uri":"keakon://catalog/transitions","mimeType":"application/json","text":"[{\"id\":\"fade\",\"name\":\"Fundido\",\"xfade\":\"fade\",\"shaderMode\":\"xfade\"}, ...]"}]}}
```

## Cómo se conecta una IA (ejemplo: Muse)

**Por stdio (recomendado):** Muse lanza `KeakonEdit.exe --mcp-stdio` como subproceso y habla JSON-RPC por sus pipes. La ventana queda oculta; todo el control pasa por las herramientas. Es el modo para automatizar ediciones completas (importar, cortar, poner texto, exportar) sin tocar la pantalla.

**Por HTTP/SSE:** Muse se conecta a `http://127.0.0.1:8931` mientras el usuario ve el editor: la IA edita y el usuario ve los cambios en vivo en la línea de tiempo. Útil para sesiones guiadas ("ponle el filtro Cine al primer clip y expórtalo").

En ambos casos la IA empieza con `initialize`, luego `tools/list` (o `resources/list`) para conocer los controles, y después llama a las herramientas. El estado del proyecto siempre se puede leer con `list_project_state` o `keakon://project/state`.
