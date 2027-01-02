# Cada teste é um executável Qt Test independente, registrado no CTest.
# Os testes rodam sem tela: plataforma "offscreen" e Qt Quick em modo software.
function(flippad_add_test name)
    add_executable(${name} ${name}.cpp)
    flippad_set_warnings(${name})
    target_link_libraries(${name} PRIVATE Qt6::Test ${ARGN})
    add_test(NAME ${name} COMMAND ${name})
    set_tests_properties(${name} PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")
endfunction()

flippad_add_test(tst_document flippad_domain)
flippad_add_test(tst_layers flippad_domain)
flippad_add_test(tst_cache flippad_drawing)
flippad_add_test(tst_drawing flippad_drawing)
flippad_add_test(tst_history flippad_history)
flippad_add_test(tst_timeline flippad_timeline)
flippad_add_test(tst_playback flippad_animation)
flippad_add_test(tst_persistence flippad_persistence flippad_drawing)
flippad_add_test(tst_rendering flippad_rendering)
flippad_add_test(tst_exportpipeline flippad_export flippad_editing)
# V.3 fase 8: arquivos reais com o adaptador FFmpeg, conferidos por ferramentas independentes (ffprobe/ffmpeg, mediainfo,
# Pillow). Só existe quando o FFmpeg foi encontrado; cada caso pula se a ferramenta que ele usa faltar.
if(TARGET flippad_ffmpeg)
    flippad_add_test(tst_exportfiles flippad_ffmpeg)
    target_compile_definitions(tst_exportfiles PRIVATE FLIPPAD_TEST_TOOLS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tools")
    set_tests_properties(tst_exportfiles PROPERTIES TIMEOUT 600)
endif()
flippad_add_test(tst_canvas flippad_rendering)
flippad_add_test(tst_editor flippad_appcore)
flippad_add_test(tst_brushlibrary flippad_brushes)
flippad_add_test(tst_brushcontroller flippad_appcore)
flippad_add_test(tst_flipbook flippad_appcore)
flippad_add_test(tst_exportwindow flippad_appcore)
flippad_add_test(tst_library flippad_library)
flippad_add_test(tst_brand flippad_brand)
target_compile_definitions(tst_brand PRIVATE FLIPPAD_SOURCE_DIR="${PROJECT_SOURCE_DIR}") # confere android/
# V.3.1: áudio no app. O segundo registro simula o pacote em que o plugin de áudio do Qt não carrega.
flippad_add_test(tst_audio flippad_appcore)
target_compile_definitions(tst_audio PRIVATE FLIPPAD_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")
add_test(NAME tst_audio_sem_sistema COMMAND tst_audio)
set_tests_properties(tst_audio_sem_sistema PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;QT_MEDIA_BACKEND=naoexiste")
# Mega Update: Área de Áudio (faixas, clipes, edição, mistura) com o áudio falso
flippad_add_test(tst_medialayers flippad_appcore)
target_compile_definitions(tst_medialayers PRIVATE FLIPPAD_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")
flippad_add_test(tst_video flippad_appcore)
flippad_add_test(tst_brushengine flippad_appcore)
flippad_add_test(tst_materials flippad_appcore)  # coleção Papercraft (dez/2026): os pincéis de papel no motor
target_compile_definitions(tst_video PRIVATE FLIPPAD_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")
flippad_add_test(tst_audioarea flippad_appcore)
target_compile_definitions(tst_audioarea PRIVATE FLIPPAD_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")
flippad_add_test(tst_ui flippad_appcore)
target_compile_definitions(tst_ui PRIVATE FLIPPAD_QML_DIR="${PROJECT_SOURCE_DIR}/qml" FLIPPAD_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")
# ~3 min em Debug e ~5,5 min com ASan+UBSan (medido): o workflow Sanitizers roda o ctest com --timeout 250, que vale
# só para quem não tem TIMEOUT próprio. Com o tempo explícito aqui, o tst_ui não é cortado no meio.
set_tests_properties(tst_ui PROPERTIES TIMEOUT 1200)
# Correção do Android (dez/2026): a abertura de verdade (o executável, com --startup-check) e o IncubationDriver
flippad_add_test(tst_startup flippad_appcore)
add_dependencies(tst_startup flippad)
target_compile_definitions(tst_startup PRIVATE FLIPPAD_APP_PATH="$<TARGET_FILE:flippad>")
set_tests_properties(tst_startup PROPERTIES TIMEOUT 600)
# QWindowSystemInterface (cabeçalho privado do Qt): injeta caneta pelo caminho da plataforma, como um driver de tablet.
# Opcional: sem os cabeçalhos privados (no Ubuntu, pacote qt6-base-private-dev) só os 2 casos de caneta são pulados.
option(FLIPPAD_TEST_PLATFORM_PEN "Testa a caneta pelo caminho da plataforma (precisa dos cabeçalhos privados do Qt)" ON)
set(FLIPPAD_QPA_HEADER "")
if(FLIPPAD_TEST_PLATFORM_PEN AND TARGET Qt6::GuiPrivate)
    get_target_property(_gui_private_dirs Qt6::GuiPrivate INTERFACE_INCLUDE_DIRECTORIES)
    foreach(_dir IN LISTS _gui_private_dirs)
        if(NOT _dir MATCHES "\\$<" AND EXISTS "${_dir}/qpa/qwindowsysteminterface.h")
            set(FLIPPAD_QPA_HEADER "${_dir}/qpa/qwindowsysteminterface.h")
        endif()
    endforeach()
endif()
if(FLIPPAD_QPA_HEADER)
    target_link_libraries(tst_ui PRIVATE Qt6::GuiPrivate)
    target_compile_definitions(tst_ui PRIVATE FLIPPAD_TEST_QPA=1)
else()
    message(STATUS "FlipPad: cabeçalhos privados do Qt ausentes; os testes de caneta pela plataforma serão pulados")
endif()

# Medições de desempenho (não é um teste do CTest; rode em Release): ./tests/bench_core
add_executable(bench_core bench_core.cpp)
target_link_libraries(bench_core PRIVATE flippad_rendering flippad_persistence)

# Medições de estresse (não é teste do CTest; rode em Release): ./tests/bench_stress --frames 500
add_executable(bench_stress bench_stress.cpp)
target_link_libraries(bench_stress PRIVATE flippad_appcore flippad_stage)
target_compile_definitions(bench_stress PRIVATE FLIPPAD_BUILD_TYPE="$<CONFIG>" FLIPPAD_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
flippad_add_test(tst_content flippad_drawing)
flippad_add_test(tst_prefetch flippad_rendering)
flippad_add_test(tst_stress flippad_appcore)

# Medições com a interface completa (QML): latência caneta -> imagem e FPS de reprodução. Rode em Release.
add_executable(bench_ui bench_ui.cpp)
target_link_libraries(bench_ui PRIVATE flippad_appcore)
target_compile_definitions(bench_ui PRIVATE FLIPPAD_QML_DIR="${PROJECT_SOURCE_DIR}/qml")

# Compatibilidade do formato v1: fixtures congeladas em tests/data/v1 (veja o comentário no topo de tst_compat.cpp)
# Mega Update: formato v6 (recipiente binário, mídia, áudio em faixas, migração do v5)
flippad_add_test(tst_container flippad_persistence flippad_media)
target_compile_definitions(tst_container PRIVATE FLIPPAD_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")
flippad_add_test(tst_compat flippad_rendering flippad_persistence)
target_link_libraries(tst_compat PRIVATE flippad_drawing flippad_media flippad_export)
target_compile_definitions(tst_compat PRIVATE FLIPPAD_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")

# Regras de arquitetura (dependências entre módulos, motor x interface): veja o comentário no topo de tst_architecture.cpp
flippad_add_test(tst_architecture)
target_compile_definitions(tst_architecture PRIVATE FLIPPAD_SOURCE_DIR="${PROJECT_SOURCE_DIR}")

# ---------------------------------------------------------------- V.3 fase 2: Stage e Backstage
flippad_add_test(tst_stage flippad_stage)
flippad_add_test(tst_backstage flippad_rendering flippad_history flippad_persistence flippad_stage)
flippad_add_test(tst_export flippad_export flippad_rendering flippad_persistence flippad_stage)
flippad_add_test(tst_stagecontroller flippad_appcore)
flippad_add_test(tst_workspace flippad_appcore) # ateliê de papel: janelas, abas, modos e a timeline recolhida

# ---------------------------------------------------------------- V.3 fase 3: motor de pintura
flippad_add_test(tst_paint flippad_rendering flippad_history)

# ---------------------------------------------------------------- V.3 fase 5: seleção, transformação e filtros
flippad_add_test(tst_editing flippad_editing)
flippad_add_test(tst_selection flippad_appcore)
flippad_add_test(tst_vfx flippad_appcore)
# Mega Update, Parte 3: teste de produção (projeto realista: desfazer/refazer, reabrir, exportar)
flippad_add_test(tst_production flippad_appcore)
target_compile_definitions(tst_production PRIVATE FLIPPAD_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")
set_tests_properties(tst_production PROPERTIES TIMEOUT 900)

# ---------------------------------------------------------------- V.3 fase 6: gestos e modo Flipbook
flippad_add_test(tst_gestures flippad_stage)
flippad_add_test(tst_input flippad_appcore)

# ---------------------------------------------------------------- V.3 fase 7: importação, texto e áudio
flippad_add_test(tst_media flippad_media)
target_compile_definitions(tst_media PRIVATE FLIPPAD_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")
flippad_add_test(tst_import flippad_appcore)
# V.3 fase 9: integridade (só o alvo muda; desfazer exato; salvamento automático; .flipad; gravação interrompida)
flippad_add_test(tst_integrity flippad_appcore)
target_compile_definitions(tst_integrity PRIVATE FLIPPAD_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")
target_compile_definitions(tst_import PRIVATE FLIPPAD_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")
