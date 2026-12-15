# Edição de desenho (V.3 fase 5): seleção, transformação e filtros dentro da seleção. Não conhece Qt Quick.
add_library(flippad_editing STATIC
    SelectionMask.h SelectionMask.cpp
    TransformState.h TransformState.cpp
    FloatingContent.h FloatingContent.cpp
    CelEdit.h CelEdit.cpp)
flippad_set_warnings(flippad_editing)
target_include_directories(flippad_editing PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(flippad_editing PUBLIC flippad_drawing)
