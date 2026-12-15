cmake_minimum_required(VERSION 3.21)
# Mega Update (V.4): versão 4.0.0 — candidata. Só vira lançamento depois dos testes nas plataformas, das assinaturas
# e da licença (docs/v4/NOTAS-DE-LANCAMENTO.md).
project(FlipPad VERSION 4.0.0
        DESCRIPTION "FlipPad 3D - animação flipbook"
        LANGUAGES CXX)

if(WIN32)
    enable_language(RC)  # ícone do .exe
endif()
if(MSVC)
    add_compile_options(/utf-8)  # os textos em português estão em UTF-8
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(FLIPPAD_BUILD_TESTS "Compila os testes automatizados (Qt Test)" ON)
option(FLIPPAD_BUILD_TOOLS "Compila ferramentas de desenvolvimento (captura de tela)" ON)

# Qt 6.2 é o mínimo declarado (Ubuntu 22.04); os testes automatizados rodam com 6.4.2.
find_package(Qt6 6.2 REQUIRED COMPONENTS Core Gui Qml Quick)
option(FLIPPAD_WITH_MULTIMEDIA "Áudio: tocar, gravar e decodificar MP3/FLAC/AAC/M4A (Qt Multimedia)" ON)
if(FLIPPAD_WITH_MULTIMEDIA)
    find_package(Qt6 6.2 QUIET COMPONENTS Multimedia)
    if(TARGET Qt6::Multimedia)
        message(STATUS "FlipPad: Qt Multimedia encontrado (áudio completo)")
    else()
        message(STATUS "FlipPad: Qt Multimedia ausente: áudio só WAV/AIFF, sem tocar nem gravar")
    endif()
endif()
if(FLIPPAD_BUILD_TESTS)
    find_package(Qt6 6.2 REQUIRED COMPONENTS Test)
endif()
if(COMMAND qt_standard_project_setup)  # Qt >= 6.3
    qt_standard_project_setup()
else()
    set(CMAKE_AUTOMOC ON)
    set(CMAKE_AUTOUIC ON)
    set(CMAKE_AUTORCC ON)
endif()

function(flippad_set_warnings target)
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    elseif(MSVC)
        target_compile_options(${target} PRIVATE /W4)
    endif()
endfunction()

add_subdirectory(src)

if(FLIPPAD_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

if(FLIPPAD_BUILD_TOOLS)
    add_subdirectory(tools)
endif()
