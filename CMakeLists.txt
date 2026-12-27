cmake_minimum_required(VERSION 3.21)
project(KeakonEdit VERSION 0.1.0 LANGUAGES CXX)

# KeakonEdit — editor de video estilo CapCut para Windows, por Deybi Diaz.
# Programa de escritorio nativo: Qt 6 + C++20 (mismo stack que CapCut Desktop).
# NO Electron, NO envoltura web. Windows primero, luego Linux, luego Android.
#
# ARQUITECTURA OFICIAL (aprobada por el usuario): C++20/23 como lenguaje
# principal, Qt 6 interfaz, FFmpeg multimedia, Vulkan/DX12 vía Qt RHI,
# SQLite proyectos/config, OpenFX plugins, ONNX Runtime IA, CMake build.
# Ver README.md (sección Arquitectura) y MCP.md (control por IA).

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets OpenGLWidgets Multimedia Sql Network)

qt_add_executable(KeakonEdit
    src/main.cpp
    src/MainWindow.cpp
    src/PreviewWidget.cpp
    src/TimelineWidget.cpp
    src/Project.cpp
    src/Catalog.cpp
    src/ExportDialog.cpp
    src/Keyframes.cpp
    src/Color.cpp
    src/Templates.cpp
    src/Autosave.cpp
    src/Database.cpp
    # Exportación en segundo plano, audio, multicámara y subtítulos.
    src/Exporter.cpp
    src/AudioMixer.cpp
    src/Multicam.cpp
    src/Captions.cpp
    # Biblioteca de sonidos nativos sintetizados (sin archivos externos).
    src/SoundLibrary.cpp
    # Registro extensible de efectos (parámetros shader, lado render).
    src/EffectRegistry.cpp
    # OpenFX y ONNX Runtime (preparados, fase 2 la carga/inferencia real).
    src/OfxHost.cpp
    src/AiEngine.cpp
    # Servidor MCP: control del editor por IA (stdio y HTTP/SSE local).
    src/McpServer.cpp
    # Sonda de medios (ffprobe) y caché local (miniaturas, proxies).
    src/MediaProbe.cpp
    src/Cache.cpp
    # NOTA: src/RenderGraph.cpp (grafo GPU sobre Qt 6 RHI) no entra en el
    # ejecutable todavía: necesita los headers privados de QtGui (rhi/) y
    # Qt ShaderTools. Se enlaza cuando la vista previa migre a QRhi; el
    # resto del programa no depende de él.
)

qt_add_resources(KeakonEdit "shaders"
    PREFIX "/"
    FILES
        src/shaders/glitch.frag
        src/shaders/blur.frag
        src/shaders/pixel.frag
        src/shaders/mirror.frag
        src/shaders/invert.frag
        src/shaders/edge.frag
        src/shaders/chroma.frag
        src/shaders/wave.frag
        src/shaders/shake.frag
        src/shaders/zoom.frag
        src/shaders/vhs.frag
        src/shaders/spin.frag
        src/shaders/slowzoom.frag
        src/shaders/zoom3d.frag
        src/shaders/mask-circle.frag
        src/shaders/mask-rect.frag
        src/shaders/mask.frag
        src/shaders/color_grade.frag
        src/shaders/transition_mix.frag
        src/shaders/fullscreen.vert
)

target_link_libraries(KeakonEdit PRIVATE
    Qt6::Widgets
    Qt6::OpenGLWidgets
    Qt6::Multimedia
    Qt6::Sql
    Qt6::Network
)

# El catálogo, los keyframes y el color son C++ puro: se prueban sin Qt.
enable_testing()
add_executable(catalog_test tests/catalog_test.cpp src/Catalog.cpp)
target_include_directories(catalog_test PRIVATE src)
add_test(NAME catalog COMMAND catalog_test)

# Modelo de datos v2: Keyframes + Color puros, Project/Templates/Autosave/
# Database con QtCore/QtSql. La parte Qt del test se compila solo si hay Qt.
add_executable(model_test
    tests/model_test.cpp
    src/Keyframes.cpp
    src/Color.cpp
    src/Project.cpp
    src/Templates.cpp
    src/Autosave.cpp
    src/Database.cpp
)
target_include_directories(model_test PRIVATE src)
target_link_libraries(model_test PRIVATE Qt6::Core Qt6::Sql)
add_test(NAME model COMMAND model_test)

# Exportación: el filtergraph se construye sin ejecutar FFmpeg (no hace
# falta tener FFmpeg instalado para probar la construcción del grafo).
add_executable(export_test
    tests/export_test.cpp
    src/Exporter.cpp
    src/AudioMixer.cpp
    src/Catalog.cpp
    src/Project.cpp
    src/Color.cpp
    src/Keyframes.cpp
)
target_include_directories(export_test PRIVATE src)
target_link_libraries(export_test PRIVATE Qt6::Core)
add_test(NAME export COMMAND export_test)

# Audio: cadena de mezcla FFmpeg y detección de silencios (sin Qt salvo
# Core, que usan QProcess/QRegularExpression).
add_executable(audio_test
    tests/audio_test.cpp
    src/AudioMixer.cpp
    src/Project.cpp
    src/Color.cpp
    src/Keyframes.cpp
)
target_include_directories(audio_test PRIVATE src)
target_link_libraries(audio_test PRIVATE Qt6::Core)
add_test(NAME audio COMMAND audio_test)
