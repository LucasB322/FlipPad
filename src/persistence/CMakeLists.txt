add_library(flippad_persistence STATIC
    ProjectSerializer.h ProjectSerializer.cpp
    ProjectContainer.h ProjectContainer.cpp
    ProjectFiles.h ProjectFiles.cpp)
flippad_set_warnings(flippad_persistence)
target_include_directories(flippad_persistence PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
# Só conhece o domínio (e QtCore/JSON): não depende de desenho, interface ou QML.
target_link_libraries(flippad_persistence PUBLIC flippad_domain)
