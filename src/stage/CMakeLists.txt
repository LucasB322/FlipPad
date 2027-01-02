# Stage e Backstage: a vista (zoom/pan), os limites configuráveis da área de trabalho e o timecode. Sem QML e sem
# conhecer o motor de desenho: só matemática, testável sozinha.
add_library(flippad_stage STATIC
    StageView.h StageView.cpp
    StageViewport.h StageViewport.cpp
    CanvasGestures.h CanvasGestures.cpp
    WorkspaceLimits.h WorkspaceLimits.cpp
    Timecode.h Timecode.cpp)
flippad_set_warnings(flippad_stage)
target_include_directories(flippad_stage PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(flippad_stage PUBLIC flippad_domain)
