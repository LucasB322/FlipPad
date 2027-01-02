cmake_minimum_required(VERSION 3.21)
# FlipPad — versão PAPERCRAFT (dez/2026).
#
# Um projeto SEPARADO, que não muda nada do atual: as telas, as peças de papelão e os movimentos ficam nesta pasta; o
# motor (desenho, animação, timeline, camadas, pincéis, áudio, projetos, exportação) é o do repositório, usado como está.
#
#   cmake -S PaperCraft -B build-papercraft -DCMAKE_BUILD_TYPE=Release
#   cmake --build build-papercraft
#
# O aplicativo de sempre continua sendo compilado pela pasta raiz (cmake -S . -B build), com os mesmos comandos.
project(FlipPadPaperCraft VERSION 4.2.0
        DESCRIPTION "FlipPad - versão PaperCraft"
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

option(PAPERCRAFT_BUILD_TESTS "Compila os testes da versão PaperCraft (Qt Test)" ON)
option(PAPERCRAFT_BUILD_TOOLS "Compila a ferramenta de captura (imagens e vídeo da montagem)" ON)

# As mesmas dependências do projeto atual (Qt 6.2 ou mais novo; Multimedia é opcional, como lá).
find_package(Qt6 6.2 REQUIRED COMPONENTS Core Gui Qml Quick)
option(FLIPPAD_WITH_MULTIMEDIA "Áudio: tocar, gravar e decodificar MP3/FLAC/AAC/M4A (Qt Multimedia)" ON)
if(FLIPPAD_WITH_MULTIMEDIA)
    find_package(Qt6 6.2 QUIET COMPONENTS Multimedia)
endif()
if(PAPERCRAFT_BUILD_TESTS OR PAPERCRAFT_BUILD_TOOLS)
    find_package(Qt6 6.2 REQUIRED COMPONENTS Test)
endif()
if(COMMAND qt_standard_project_setup)  # Qt >= 6.3
    qt_standard_project_setup()
else()
    set(CMAKE_AUTOMOC ON)
    set(CMAKE_AUTORCC ON)
endif()

# ---------------------------------------------------------------- o FlipPad atual, como biblioteca
# EXCLUDE_FROM_ALL: só o que a PaperCraft usa é compilado (o motor). O executável antigo não entra nesta compilação.
get_filename_component(FLIPPAD_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
if(NOT EXISTS "${FLIPPAD_ROOT}/src/app/EditorController.h")
    message(FATAL_ERROR "PaperCraft: falta o resto do FlipPad ao lado desta pasta (não achei ${FLIPPAD_ROOT}/src). "
        "Aqui ficam só as telas e as peças; o motor é o do projeto. O CMakeLists.txt da raiz e as pastas src, qml, tests, "
        "third_party, branding, docs, tools, android e ios precisam estar ao lado da PaperCraft, no computador e no GitHub.")
endif()
set(FLIPPAD_BUILD_TESTS OFF)
set(FLIPPAD_BUILD_TOOLS OFF)
add_subdirectory("${FLIPPAD_ROOT}" base EXCLUDE_FROM_ALL)

# ---------------------------------------------------------------- as telas
# PaperCraft/qml/** (temas, componentes, animações, telas) + as telas do projeto atual que não mudam, todas numa pasta só
# (a QML acha os componentes pelo nome na mesma pasta). Em caso de nome igual, vale o arquivo da PaperCraft.
include(cmake/MergeQml.cmake)
papercraft_merge_qml(PAPERCRAFT_QML
    OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/qml"
    OWN "${CMAKE_CURRENT_SOURCE_DIR}/qml"
    BASE "${FLIPPAD_ROOT}/qml"
    EXCLUDE Theme.qml Prototipo3D.qml CraftBox.qml CraftButton.qml CraftLift.qml) # (o Theme é em C++: src/Theme.h)

# ---------------------------------------------------------------- os arquivos do pacote: idiomas, letras, sons e figuras
# Os .qm são gerados dos .ts por scripts/traducoes.py e ficam no repositório: compilar não exige as ferramentas de idioma.
add_library(papercraft_assets STATIC src/Assets.h src/Assets.cpp)
flippad_set_warnings(papercraft_assets)
target_include_directories(papercraft_assets PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(papercraft_assets PUBLIC Qt6::Core)
foreach(_folder i18n fontes sons arte)
    file(GLOB _files CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/${_folder}/*.qm" "${CMAKE_CURRENT_SOURCE_DIR}/${_folder}/*.otf"
         "${CMAKE_CURRENT_SOURCE_DIR}/${_folder}/*.wav" "${CMAKE_CURRENT_SOURCE_DIR}/${_folder}/*.mp3"
         "${CMAKE_CURRENT_SOURCE_DIR}/${_folder}/*.svg")
    if(_files)
        qt_add_resources(papercraft_assets "papercraft_${_folder}"
            PREFIX "/${_folder}"
            BASE "${CMAKE_CURRENT_SOURCE_DIR}/${_folder}"
            FILES ${_files})
    endif()
endforeach()

# ---------------------------------------------------------------- as peças em C++ (moldes, montagem, movimento)
# OBJECT: o registro automático dos tipos (Q_COREAPP_STARTUP_FUNCTION) precisa entrar em quem liga, sem o ligador
# descartar o arquivo por "ninguém usar". No iOS, uma biblioteca comum, como as do motor (o Xcode separa os objetos por
# arquitetura): lá só existe o aplicativo, e o main.cpp chama registerTypes(), o que já traz o arquivo do registro.
set(_core_kind OBJECT)
if(IOS)
    set(_core_kind STATIC)
endif()
set(PAPERCRAFT_CORE_KIND ${_core_kind} CACHE STRING "Tipo da biblioteca das peças: OBJECT ou STATIC")
mark_as_advanced(PAPERCRAFT_CORE_KIND)
add_library(papercraft_core ${PAPERCRAFT_CORE_KIND}
    src/CraftSkins.h src/CraftSkins.cpp
    src/CraftSurface.h src/CraftSurface.cpp
    src/PanelMotion.h src/PanelMotion.cpp
    src/AssemblyClock.h src/AssemblyClock.cpp
    src/SplitMotion.h src/SplitMotion.cpp
    src/SolidPiece.h src/SolidPiece.cpp
    src/Diorama.h src/Diorama.cpp
    src/DioramaArt.h src/DioramaArt.cpp
    src/DioramaStudio.h src/DioramaStudio.cpp
    src/DioramaItem.h src/DioramaItem.cpp
    src/PaperCraftPrefs.h src/PaperCraftPrefs.cpp
    src/LanguageService.h src/LanguageService.cpp
    src/LegibleLook.h src/LegibleLook.cpp
    src/Theme.h src/Theme.cpp
    src/AccessService.h src/AccessService.cpp
    src/Announcer.h src/Announcer.cpp
    src/FocusGuide.h src/FocusGuide.cpp
    src/SpeechService.h src/SpeechService.cpp
    src/AtelierSounds.h src/AtelierSounds.cpp
    src/SceneReader.h src/SceneReader.cpp
    src/TutorialService.h src/TutorialService.cpp
    src/Microphone.h src/Microphone.cpp
    src/PaperCraftTypes.h src/PaperCraftTypes.cpp)
flippad_set_warnings(papercraft_core)
target_include_directories(papercraft_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(papercraft_core PUBLIC flippad_appcore papercraft_assets)
# A voz do aplicativo (ler o tutorial em voz alta) é opcional: sem o módulo Qt TextToSpeech, as telas não a oferecem.
option(PAPERCRAFT_WITH_SPEECH "Leitura em voz alta com a voz do sistema (Qt TextToSpeech)" ON)
if(PAPERCRAFT_WITH_SPEECH)
    find_package(Qt6 6.4 QUIET COMPONENTS TextToSpeech)
endif()
if(TARGET Qt6::TextToSpeech)
    target_link_libraries(papercraft_core PRIVATE Qt6::TextToSpeech)
    target_compile_definitions(papercraft_core PRIVATE PAPERCRAFT_HAS_SPEECH)
    message(STATUS "PaperCraft: leitura em voz alta com Qt TextToSpeech")
else()
    message(STATUS "PaperCraft: sem Qt TextToSpeech; o tutorial fica sem leitura em voz alta")
endif()
# Os avisos ao leitor de tela (src/Announcer.cpp): no Linux saem pelo D-Bus de acessibilidade (o módulo já vem com o Qt de lá);
# no Windows, por textos do COM.
if(UNIX AND NOT ANDROID AND NOT APPLE)
    find_package(Qt6 6.2 QUIET COMPONENTS DBus)
    if(TARGET Qt6::DBus)
        target_link_libraries(papercraft_core PRIVATE Qt6::DBus)
        target_compile_definitions(papercraft_core PRIVATE PAPERCRAFT_HAS_DBUS)
    endif()
elseif(WIN32)
    target_link_libraries(papercraft_core PUBLIC oleaut32 ole32 uuid)
endif()

# ---------------------------------------------------------------- o aplicativo
qt_add_executable(flippad_papercraft src/main.cpp)
flippad_set_warnings(flippad_papercraft)
target_link_libraries(flippad_papercraft PRIVATE papercraft_core)
target_compile_definitions(flippad_papercraft PRIVATE FLIPPAD_APP_VERSION="${PROJECT_VERSION}")
set_target_properties(flippad_papercraft PROPERTIES WIN32_EXECUTABLE TRUE MACOSX_BUNDLE TRUE)
qt_add_resources(flippad_papercraft "papercraft_qml"
    PREFIX "/qml"
    BASE "${CMAKE_CURRENT_BINARY_DIR}/qml"
    FILES ${PAPERCRAFT_QML})
include(cmake/Platforms.cmake)

if(PAPERCRAFT_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
if(PAPERCRAFT_BUILD_TOOLS)
    add_subdirectory(tools)
endif()
