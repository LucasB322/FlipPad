add_library(flippad_rendering STATIC
    FrameRenderer.h FrameRenderer.cpp
    DrawingCanvasItem.h DrawingCanvasItem.cpp
    ThumbnailItem.h ThumbnailItem.cpp
    PaintDensity.h PaintDensity.cpp
    StagePalette.h)
flippad_set_warnings(flippad_rendering)
target_include_directories(flippad_rendering PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(flippad_rendering PUBLIC flippad_drawing flippad_stage flippad_brand Qt6::Quick)
