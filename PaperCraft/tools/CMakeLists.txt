# Ferramentas de desenvolvimento (não fazem parte do produto).
# papercraft_shot: a MESMA ferramenta de captura do projeto (tools/screenshot.cpp, sem mudança), com as telas da
# PaperCraft. Use com FLIPPAD_SEM_MONTAGEM=1 (captura a tela já montada).
add_executable(papercraft_shot "${FLIPPAD_ROOT}/tools/screenshot.cpp")
target_link_libraries(papercraft_shot PRIVATE papercraft_core)
target_compile_definitions(papercraft_shot PRIVATE
    FLIPPAD_QML_DIR="${PROJECT_BINARY_DIR}/qml"
    FLIPPAD_EXAMPLES_DIR="${FLIPPAD_ROOT}/examples")
# papercraft_filme: a montagem e o uso das janelas gravados quadro a quadro (60 por segundo), para revisar o movimento.
add_executable(papercraft_filme filme.cpp)
flippad_set_warnings(papercraft_filme)
target_link_libraries(papercraft_filme PRIVATE papercraft_core)
target_compile_definitions(papercraft_filme PRIVATE
    FLIPPAD_QML_DIR="${PROJECT_BINARY_DIR}/qml"
    FLIPPAD_EXAMPLES_DIR="${FLIPPAD_ROOT}/examples")
# papercraft_pinceis: a folha de amostras dos pincéis da coleção Papercraft (e quanto eles custam), com o motor de verdade.
add_executable(papercraft_pinceis pinceis.cpp)
flippad_set_warnings(papercraft_pinceis)
target_link_libraries(papercraft_pinceis PRIVATE papercraft_core)
# papercraft_telas: segue um roteiro de telas (idiomas, tamanhos, temas), fotografa e aponta textos cortados. Usa a janela dos testes.
find_package(Qt6 6.2 QUIET COMPONENTS Test)
if(TARGET Qt6::Test)
    add_executable(papercraft_telas telas.cpp)
    flippad_set_warnings(papercraft_telas)
    target_link_libraries(papercraft_telas PRIVATE papercraft_core Qt6::Test)
    target_compile_definitions(papercraft_telas PRIVATE
        FLIPPAD_QML_DIR="${PROJECT_BINARY_DIR}/qml"
        FLIPPAD_APP_VERSION="${PROJECT_VERSION}")
endif()
