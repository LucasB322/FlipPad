# Materiais (dez/2026): as superfícies de papel, papelão e cartolina que os pincéis da coleção Papercraft usam. Um registro
# aberto: materiais novos entram com uma ficha (Material), sem mexer no motor de desenho. Só QtCore/QtGui.
add_library(flippad_materials STATIC
    MaterialTile.h MaterialTile.cpp
    Material.h Material.cpp
    PaperMaterials.cpp
    MaterialPainter.h MaterialPainter.cpp)
flippad_set_warnings(flippad_materials)
target_include_directories(flippad_materials PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(flippad_materials PUBLIC flippad_domain Qt6::Gui)
# Ao vivo a peça é pintada aos pedaços; ao refazer, inteira. Para os dois darem os mesmos pixels também nos processadores
# ARM (Android, iOS, Apple Silicon), o compilador não pode juntar "a*b + c" numa conta só num pedaço e não no outro.
if(NOT MSVC)
    target_compile_options(flippad_materials PRIVATE -ffp-contract=off -fno-math-errno) # (a raiz quadrada em blocos)
endif()
