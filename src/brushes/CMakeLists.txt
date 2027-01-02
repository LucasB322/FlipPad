# Biblioteca de pincéis (predefinições próprias, favoritos, importar/exportar .flipbrush) e cores (paletas, recentes,
# geometria do disco cromático). Sem QML e sem o motor de desenho: só dados, testáveis sozinhos.
add_library(flippad_brushes STATIC
    BrushPreset.h BrushPreset.cpp
    BrushLibrary.h BrushLibrary.cpp
    BrushCollections.h BrushCollections.cpp
    ColorLibrary.h ColorLibrary.cpp)
flippad_set_warnings(flippad_brushes)
target_include_directories(flippad_brushes PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(flippad_brushes PUBLIC flippad_domain PRIVATE flippad_materials)
