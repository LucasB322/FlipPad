# O Teatro (V.3): biblioteca de projetos do armazenamento real (pastas, favoritos, recentes, miniaturas do conteúdo) e a
# criação de projetos nos formatos do FlipPad. Não conhece Qt Quick: o QML só mostra o modelo.
add_library(flippad_library STATIC
    NewProject.h NewProject.cpp
    ProjectLibrary.h ProjectLibrary.cpp)
flippad_set_warnings(flippad_library)
target_include_directories(flippad_library PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(flippad_library PUBLIC flippad_domain flippad_persistence flippad_drawing flippad_export Qt6::Gui)
